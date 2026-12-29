#define TESLA_INIT_IMPL
#include <tesla.hpp>
#include "protocol.hpp"
#include "i18n.hpp"
#include "file_store.hpp"
#include <cerrno>
#include <cinttypes>
#include <cstdio>
#include <cstring>
#include <set>
#include <sys/stat.h>
#include <vector>
#include <zlib.h>

namespace {
using hgm::i18n::Text;
hgm::i18n::Language language = hgm::i18n::Language::English;
const char *tr(Text id) { return hgm::i18n::text(id, language); }

std::set<u64> policy, active;
std::vector<u64> catalog;
hgm::Status backend{};
bool backendOnline = false;
bool backendVersionMismatch = false;
Result nsResult = 0, smResult = 0, sdResult = 0;
int preferredNacpSlot = 0;
std::string notice;

int nacpSlotFor(SetLanguage lang) {
    switch (lang) {
    case SetLanguage_ENUS: return 0;
    case SetLanguage_ENGB: return 1;
    case SetLanguage_JA: return 2;
    case SetLanguage_FR: return 3;
    case SetLanguage_DE: return 4;
    case SetLanguage_ES419: return 5;
    case SetLanguage_ES: return 6;
    case SetLanguage_IT: return 7;
    case SetLanguage_NL: return 8;
    case SetLanguage_FRCA: return 9;
    case SetLanguage_PT: return 10;
    case SetLanguage_RU: return 11;
    case SetLanguage_KO: return 12;
    case SetLanguage_ZHTW:
    case SetLanguage_ZHHANT: return 13;
    case SetLanguage_ZHCN:
    case SetLanguage_ZHHANS: return 14;
    case SetLanguage_PTBR: return 15;
    default: return 0;
    }
}

std::string hexId(u64 id) {
    char text[17];
    std::snprintf(text, sizeof(text), "%016" PRIX64, id);
    return text;
}

void refreshBackend() {
    backendOnline = false;
    backendVersionMismatch = false;
    active.clear();
    backend = {};
    if (R_FAILED(smResult)) return;
    const SmServiceName name = smEncodeName(hgm::ServiceName);
    u8 exists = 0;
    if (R_FAILED(tipcDispatchInOut(smGetServiceSessionTipc(), 65100, name, exists)) || !exists) return;
    Service srv{};
    if (R_FAILED(smGetService(&srv, hgm::ServiceName))) return;
    Result rc = serviceDispatchOut(&srv, 0, backend);
    backendVersionMismatch = R_SUCCEEDED(rc) && backend.protocol != hgm::Protocol;
    if (R_SUCCEEDED(rc) && backend.protocol == hgm::Protocol && backend.hidden_count <= hgm::MaxHidden) {
        std::vector<u64> ids(hgm::MaxHidden);
        rc = serviceDispatch(&srv, 1,
            .buffer_attrs = {SfBufferAttr_HipcMapAlias | SfBufferAttr_Out},
            .buffers = {{ids.data(), ids.size() * sizeof(u64)}});
        if (R_SUCCEEDED(rc)) {
            active.insert(ids.begin(), ids.begin() + backend.hidden_count);
            backendOnline = true;
        }
    }
    serviceClose(&srv);
}

bool saveAndApply(const std::set<u64> &next) {
    if (R_FAILED(sdResult)) { notice = tr(Text::SaveFailed); return false; }
    if ((mkdir("sdmc:/config", 0777) && errno != EEXIST) ||
        (mkdir(hgm::Directory, 0777) && errno != EEXIST) ||
        !hgm::savePolicyFile(hgm::PolicyPath, next)) {
        notice = tr(Text::SaveFailed);
        return false;
    }
    policy = next;
    refreshBackend();
    if (!backendOnline) { notice = tr(Text::SavedReboot); return true; }
    Service srv{};
    u32 notified = 0;
    Result rc = smGetService(&srv, hgm::ServiceName);
    if (R_SUCCEEDED(rc)) {
        rc = serviceDispatchOut(&srv, 2, notified);
        serviceClose(&srv);
    }
    if (R_FAILED(rc)) { notice = tr(Text::SavedReboot); return true; }
    refreshBackend();
    if (!backendOnline || active != policy ||
        (backend.flags & (hgm::EmergencyDisabled | hgm::MitmUnavailable))) {
        notice = tr(Text::BackendDisabled);
        return true;
    }
    notice = notified ? "" : tr(Text::SavedReboot);
    return true;
}

void refreshCatalog() {
    catalog.clear();
    if (R_FAILED(nsResult)) return;
    NsApplicationRecord page[128];
    for (s32 offset = 0; offset < 32768;) {
        s32 got = 0;
        Result rc = nsListApplicationRecord(page, 128, offset, &got);
        if (R_FAILED(rc) || got <= 0 || got > 128) return;
        for (s32 i = 0; i < got; ++i) {
            if (page[i].application_id) catalog.push_back(page[i].application_id);
        }
        offset += got;
    }
}

std::string cleanName(const char *raw, size_t cap) {
    const size_t len = strnlen(raw, cap);
    std::string out;
    for (size_t i = 0; i < len; ++i) {
        unsigned char c = raw[i];
        if (c < 0x20 || c == 0x7F) c = ' ';
        if (c == ' ' && (out.empty() || out.back() == ' ')) continue;
        out.push_back(static_cast<char>(c));
    }
    while (!out.empty() && out.back() == ' ') out.pop_back();
    return out;
}

std::string gameName(u64 id) {
    if (R_FAILED(nsResult)) return hexId(id);
    static NsApplicationControlData data;
    u64 size = 0;
    Result rc = nsGetApplicationControlData(NsApplicationControlSource_Storage, id, &data, sizeof(data), &size);
    if (R_FAILED(rc) || size < sizeof(NacpStruct)) {
        size = 0;
        rc = nsGetApplicationControlData(NsApplicationControlSource_CacheOnly, id, &data, sizeof(data), &size);
    }
    if (R_FAILED(rc) || size < sizeof(NacpStruct)) return hexId(id);
    static NacpLanguageEntry decompressed[32];
    const NacpLanguageEntry *entries = data.nacp.lang_data.lang;
    int entryCount = 16;
    if (data.nacp.titles_data_format == 1) {
        const auto &cd = data.nacp.lang_data.compressed_data;
        if (!cd.buffer_size || cd.buffer_size > sizeof(cd.buffer)) return hexId(id);
        std::memset(decompressed, 0, sizeof(decompressed));
        z_stream zs{};
        zs.next_in = const_cast<Bytef *>(cd.buffer);
        zs.avail_in = cd.buffer_size;
        zs.next_out = reinterpret_cast<Bytef *>(decompressed);
        zs.avail_out = sizeof(decompressed);
        if (inflateInit2(&zs, -MAX_WBITS) != Z_OK) return hexId(id);
        const int zrc = inflate(&zs, Z_FINISH);
        inflateEnd(&zs);
        if (zrc != Z_STREAM_END && zrc != Z_OK) return hexId(id);
        entries = decompressed;
        entryCount = 32;
    }
    const int preferred[] = {
        preferredNacpSlot,
        preferredNacpSlot == 14 ? 13 : (preferredNacpSlot == 13 ? 14 : 0),
        0, 1, 2
    };
    for (int slot : preferred) {
        if (slot < 0 || slot >= entryCount) continue;
        std::string name = cleanName(entries[slot].name, sizeof(entries[slot].name));
        if (!name.empty()) return name;
    }
    for (int slot = 0; slot < entryCount; ++slot) {
        std::string name = cleanName(entries[slot].name, sizeof(entries[slot].name));
        if (!name.empty()) return name;
    }
    return hexId(id);
}

void addAction(tsl::elm::List *list, const std::string &text, std::function<void()> fn) {
    auto *item = new tsl::elm::ListItem(text);
    item->setClickListener([fn](u64 keys) {
        if (!(keys & HidNpadButton_A)) return false;
        fn();
        return true;
    });
    list->addItem(item);
}

class RestoreAll : public tsl::Gui {
    bool leave = false;
public:
    tsl::elm::Element *createUI() override {
        auto *list = new tsl::elm::List;
        char prompt[128];
        std::snprintf(prompt, sizeof(prompt), tr(Text::RestorePrompt), policy.size());
        list->addItem(new tsl::elm::CategoryHeader(prompt));
        addAction(list, tr(Text::RestoreAll), [this] {
            if (saveAndApply({})) leave = true;
        });
        addAction(list, tr(Text::Cancel), [this] { leave = true; });
        auto *frame = new tsl::elm::OverlayFrame(tr(Text::RestoreAll), std::string("v") + hgm::Version);
        frame->setContent(list);
        return frame;
    }
    void update() override {
        if (leave) tsl::goBack();
    }
};

class Games : public tsl::Gui {
    tsl::elm::CategoryHeader *summary{};
    tsl::elm::OverlayFrame *screen{};
    std::vector<u64> ids;
    std::vector<std::pair<u64, tsl::elm::ToggleListItem *>> rows;
public:
    Games() {
        std::set<u64> seen;
        for (u64 id : catalog)
            if (seen.insert(id).second) ids.push_back(id);
        for (u64 id : policy)
            if (seen.insert(id).second) ids.push_back(id);
    }
    tsl::elm::Element *createUI() override {
        auto *list = new tsl::elm::List;
        summary = new tsl::elm::CategoryHeader("");
        list->addItem(summary);
        if (ids.empty()) {
            list->addItem(new tsl::elm::CategoryHeader(R_FAILED(nsResult) ? tr(Text::CatalogFailed) : tr(Text::NoGames)));
        } else {
            for (u64 id : ids) {
                auto *item = new tsl::elm::ToggleListItem(gameName(id), policy.count(id), tr(Text::Hidden), tr(Text::Shown));
                item->setStateChangedListener([id, item](bool hide) {
                    auto next = policy;
                    if (hide) next.insert(id); else next.erase(id);
                    saveAndApply(next);
                    item->setState(policy.count(id));
                });
                item->setClickListener([](u64 keys) { return (keys & HidNpadButton_A) != 0; });
                list->addItem(item);
                rows.emplace_back(id, item);
            }
            addAction(list, tr(Text::RestoreAll), [] {
                if (!policy.empty()) tsl::changeTo<RestoreAll>();
            });
        }
        screen = new tsl::elm::OverlayFrame(tr(Text::AppName), std::string("v") + hgm::Version);
        screen->setContent(list);
        return screen;
    }
    void update() override {
        for (const auto &[id, item] : rows) {
            const bool hidden = policy.count(id);
            if (item->getState() != hidden) item->setState(hidden);
        }
        char counts[128];
        std::snprintf(counts, sizeof(counts), tr(Text::Summary), policy.size(), ids.size());
        summary->setText(counts);

        std::string sub = notice;
        if (sub.empty()) {
            if (backendVersionMismatch) sub = tr(Text::UpdateBackend);
            else if (!backendOnline) sub = tr(Text::BackendOffline);
            else if (backend.flags & (hgm::EmergencyDisabled | hgm::MitmUnavailable)) sub = tr(Text::BackendDisabled);
            else if (policy != active) sub = tr(Text::SavedReboot);
            else sub = std::string("v") + hgm::Version;
        }
        screen->setSubtitle(sub);
    }
};

class Overlay : public tsl::Overlay {
    Result setResult = 0;
public:
    void initServices() override {
        smResult = smInitialize();
        sdResult = fsdevMountSdmc();
        nsResult = nsInitialize();
        setResult = setInitialize();
        u64 languageCode = 0;
        if (R_SUCCEEDED(setResult) && R_SUCCEEDED(setGetSystemLanguage(&languageCode))) {
            char code[sizeof(languageCode) + 1]{};
            std::memcpy(code, &languageCode, sizeof(languageCode));
            language = hgm::i18n::languageFor(code);
            SetLanguage setLang = SetLanguage_ENUS;
            if (R_SUCCEEDED(setMakeLanguage(languageCode, &setLang)))
                preferredNacpSlot = nacpSlotFor(setLang);
        }
    }
    void exitServices() override {
        if (R_SUCCEEDED(sdResult)) fsdevUnmountDevice("sdmc");
        if (R_SUCCEEDED(setResult)) setExit();
        if (R_SUCCEEDED(nsResult)) nsExit();
        if (R_SUCCEEDED(smResult)) smExit();
    }
    std::unique_ptr<tsl::Gui> loadInitialGui() override {
        notice.clear();
        if (R_SUCCEEDED(sdResult)) hgm::loadPolicyFile(hgm::PolicyPath, policy);
        refreshBackend();
        refreshCatalog();
        return initially<Games>();
    }
};
}

int main(int argc, char **argv) { return tsl::loop<Overlay>(argc, argv); }
