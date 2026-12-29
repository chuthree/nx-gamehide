#include <stratosphere.hpp>
#include <switch.h>
#include <atomic>
#include "protocol.hpp"
#include "filter.hpp"

namespace nh {
using namespace ams;
alignas(16) uint64_t hidden[hgm::MaxHidden];
size_t hiddenCount;
hgm::Status status{.protocol = hgm::Protocol};
bool sdMounted;
bool logOpen;
s64 logOffset;
bool interceptHome;

// FS IPC reuses TLS. Preserve it when called between forwarding and reply.
void log(const char *event, u32 command = 0, u32 result = 0) {
    if (!logOpen) return;
    alignas(16) u8 saved[sf::hipc::TlsMessageBufferSize];
    void *tls = sf::hipc::GetMessageBufferOnTls();
    std::memcpy(saved, tls, sizeof(saved));
    ON_SCOPE_EXIT { std::memcpy(tls, saved, sizeof(saved)); };
    char line[128];
    int bytes = std::snprintf(line, sizeof(line), "%s flags=%X hos=%X cmd=%u result=%08X\n",
        event, status.flags, status.hos_version, command, result);
    bytes = std::clamp(bytes, 0, static_cast<int>(sizeof(line) - 1));
    svcOutputDebugString(line, bytes);
    if (logOffset + bytes > 128 * 1024) return;
    fs::FileHandle file;
    auto rc = fs::OpenFile(&file, hgm::LogPath, fs::OpenMode_Write | fs::OpenMode_AllowAppend);
    if (R_SUCCEEDED(rc)) {
        rc = fs::WriteFile(file, logOffset, line, bytes, fs::WriteOption::Flush);
        fs::CloseFile(file);
    }
    if (R_SUCCEEDED(rc)) logOffset += bytes;
    else logOpen = false;
}

// Opt-in file logging only when debug.flag is present.
void initLog() {
    if (!sdMounted) return;
    bool debug = false;
    if (R_FAILED(fs::HasFile(&debug, hgm::DebugFlagPath)) || !debug) return;
    if (R_FAILED(fs::EnsureDirectory(hgm::Directory))) return;
    R_DISCARD(fs::DeleteFile(hgm::LogPath));
    logOpen = R_SUCCEEDED(fs::CreateFile(hgm::LogPath, 0));
    log(hgm::Version);
}

bool isHidden(uint64_t id) {
    return std::binary_search(hidden, hidden + hiddenCount, id);
}

void loadPolicy() {
    status.hos_version = static_cast<u32>(hos::GetVersion());
    if (!sdMounted) return;
    bool disabled = false;
    auto disableRc = fs::HasFile(&disabled, hgm::DisablePath);
    if (R_FAILED(disableRc) || disabled) {
        status.flags |= hgm::EmergencyDisabled;
        return;
    }
    fs::FileHandle file;
    auto rc = fs::OpenFile(&file, hgm::PolicyPath, fs::OpenMode_Read);
    if (R_FAILED(rc)) return;
    ON_SCOPE_EXIT { fs::CloseFile(file); };
    s64 bytes = 0;
    static char text[hgm::MaxPolicyBytes];
    if (R_SUCCEEDED(fs::GetFileSize(&bytes, file)) && bytes > 0) {
        const size_t toRead = std::min(static_cast<size_t>(bytes), sizeof(text));
        if (R_SUCCEEDED(fs::ReadFile(file, 0, text, toRead))) {
            hiddenCount = hgm::parsePolicy(text, toRead, hidden, hgm::MaxHidden);
            std::sort(hidden, hidden + hiddenCount);
            status.hidden_count = hiddenCount;
        }
    }
}

// The server loop serializes policy reloads and list queries. The relay thread
// only touches immutable event handles and an atomic error value, never policy.
Handle recordSource = INVALID_HANDLE, recordWriter = INVALID_HANDLE, recordReader = INVALID_HANDLE;
::Thread recordRelayThread;
alignas(0x1000) u8 recordRelayStack[0x4000];
std::atomic<u32> recordRelayError{0};
bool recordEventReady;
bool recordEventFailed;
bool reloadedOnce;

void relayRecordEvents(void *) {
    while (true) {
        auto rc = svcWaitSynchronizationSingle(recordSource, UINT64_MAX);
        if (svc::ResultCancelled::Includes(rc)) continue;
        if (R_SUCCEEDED(rc)) rc = svcResetSignal(recordSource);
        if (svc::ResultInvalidState::Includes(rc)) continue;
        if (R_SUCCEEDED(rc)) rc = svcSignalEvent(recordWriter);
        if (R_FAILED(rc)) {
            recordRelayError.store(rc);
            R_DISCARD(svcSignalEvent(recordWriter));
            return;
        }
    }
}

ams::Result prepareRecordEvent(Service *forward) {
    if (recordEventReady) {
        const u32 error = recordRelayError.load();
        if (error) R_RETURN(ams::Result(error));
        R_SUCCEED();
    }
    R_UNLESS(!recordEventFailed, sf::cmif::ResultInvalidOutRawSize());
    R_TRY(serviceDispatch(forward, 2,
        .out_handle_attrs = {SfOutHandleAttr_HipcCopy}, .out_handles = &recordSource));
    auto rc = svcCreateEvent(&recordWriter, &recordReader);
    constexpr int KernelPriority = 40;
    static_assert(KernelPriority >= 24 && KernelPriority <= 63);
    bool threadCreated = false;
    if (R_SUCCEEDED(rc)) {
        rc = ::threadCreate(&recordRelayThread, relayRecordEvents, nullptr,
            recordRelayStack, sizeof(recordRelayStack), KernelPriority, 3);
        threadCreated = R_SUCCEEDED(rc);
    }
    if (R_SUCCEEDED(rc)) rc = ::threadStart(&recordRelayThread);
    if (R_FAILED(rc)) {
        recordEventFailed = true;
        if (threadCreated) R_DISCARD(::threadClose(&recordRelayThread));
        log("HOME.event.fallback", 2, rc);
        svcCloseHandle(recordSource); recordSource = INVALID_HANDLE;
        if (recordWriter != INVALID_HANDLE) svcCloseHandle(recordWriter);
        if (recordReader != INVALID_HANDLE) svcCloseHandle(recordReader);
        recordWriter = recordReader = INVALID_HANDLE;
        R_RETURN(rc);
    }
    recordEventReady = true;
    if (reloadedOnce) R_DISCARD(svcSignalEvent(recordWriter));
    log("HOME.event.attached", 2);
    R_SUCCEED();
}

ams::Result reloadPolicy(u32 *notified) {
    *notified = 0;
    R_UNLESS(sdMounted && interceptHome, sf::cmif::ResultInvalidOutRawSize());
    bool disabled = false;
    R_TRY(fs::HasFile(&disabled, hgm::DisablePath));
    R_UNLESS(!disabled, sf::cmif::ResultInvalidOutRawSize());
    static char text[hgm::MaxPolicyBytes];
    static u64 pending[hgm::MaxHidden];
    size_t count = 0;
    fs::FileHandle file;
    auto rc = fs::OpenFile(&file, hgm::PolicyPath, fs::OpenMode_Read);
    if (!fs::ResultPathNotFound::Includes(rc)) {
        R_TRY(rc);
        ON_SCOPE_EXIT { fs::CloseFile(file); };
        s64 size = 0;
        R_TRY(fs::GetFileSize(&size, file));
        if (size > 0) {
            const size_t toRead = std::min(static_cast<size_t>(size), sizeof(text));
            R_TRY(fs::ReadFile(file, 0, text, toRead));
            count = hgm::parsePolicy(text, toRead, pending, hgm::MaxHidden);
        }
    }
    std::sort(pending, pending + count);
    std::memcpy(hidden, pending, count * sizeof(u64));
    hiddenCount = count;
    status.hidden_count = count;
    reloadedOnce = true;
    if (recordEventReady && !recordRelayError.load()) {
        *notified = R_SUCCEEDED(svcSignalEvent(recordWriter));
    }
    log(*notified ? "policy.reload: notified" : "policy.reload: no event", 2);
    R_SUCCEED();
}

static_assert(sizeof(NsApplicationRecord) == 0x18);
ams::Result scan(Service *srv, s32 offset, NsApplicationRecord *out, size_t capacity, u64 *total, s32 *written, u32 listCommand = 0) {
    ams::Result fetchResult = ams::ResultSuccess();
    u64 visible = 0, removed = 0;
    s32 used = 0;
    const auto result = hgm::scanVisible(offset, out, capacity, visible, used, removed,
        [&](s32 rawOffset, NsApplicationRecord *page, size_t count, s32 &got) {
            fetchResult = serviceDispatchInOut(srv, listCommand, rawOffset, got,
                .buffer_attrs = {SfBufferAttr_HipcMapAlias | SfBufferAttr_Out},
                .buffers = {{page, count * sizeof(*page)}});
            return R_SUCCEEDED(fetchResult);
        }, isHidden);
    R_TRY(fetchResult);
    R_UNLESS(result == hgm::ScanResult::Complete, sf::cmif::ResultInvalidOutRawSize());
    if (total) *total = visible;
    if (written) *written = used;
    R_SUCCEED();
}

#define MANAGER_INFO(C,H) \
    AMS_SF_METHOD_INFO(C,H,0,ams::Result,List,(sf::Out<s32> count, s32 offset, const sf::OutMapAliasArray<NsApplicationRecord> &records),(count,offset,records)) \
    AMS_SF_METHOD_INFO(C,H,1,ams::Result,Count,(sf::Out<u64> count),(count)) \
    AMS_SF_METHOD_INFO(C,H,2,ams::Result,GetUpdateEvent,(sf::OutCopyHandle event),(event))
}
AMS_SF_DEFINE_MITM_INTERFACE(nh, IManager, MANAGER_INFO, 0x48474D01)
namespace nh {
class Manager : public sf::MitmServiceImplBase {
public:
    using MitmServiceImplBase::MitmServiceImplBase;
    ams::Result List(sf::Out<s32> count, s32 offset, const sf::OutMapAliasArray<NsApplicationRecord> &records) {
        if (!hiddenCount || offset < 0 || !records.GetSize()) return sm::mitm::ResultShouldForwardToSession();
        auto rc = scan(m_forward_service.get(), offset, records.GetPointer(), records.GetSize(), nullptr, count.GetPointer());
        if (R_FAILED(rc)) return sm::mitm::ResultShouldForwardToSession();
        R_SUCCEED();
    }
    ams::Result GetUpdateEvent(sf::OutCopyHandle event) {
        auto rc = prepareRecordEvent(m_forward_service.get());
        if (R_FAILED(rc)) return sm::mitm::ResultShouldForwardToSession();
        event.SetValue(recordReader, false);
        R_SUCCEED();
    }
    ams::Result Count(sf::Out<u64> count) {
        if (!hiddenCount) return sm::mitm::ResultShouldForwardToSession();
        auto rc = scan(m_forward_service.get(), 0, nullptr, 0, count.GetPointer(), nullptr);
        if (R_FAILED(rc)) return sm::mitm::ResultShouldForwardToSession();
        R_SUCCEED();
    }
};
static_assert(IsIManager<Manager>);

#define READONLY_INFO(C,H) \
    AMS_SF_METHOD_INFO(C,H,3,ams::Result,List,(sf::Out<s32> count, s32 offset, const sf::OutMapAliasArray<NsApplicationRecord> &records),(count,offset,records),ams::hos::Version_20_0_0)
}
AMS_SF_DEFINE_MITM_INTERFACE(nh, IReadOnlyRecord, READONLY_INFO, 0x48474D04)
namespace nh {
class ReadOnlyRecord : public sf::MitmServiceImplBase {
public:
    using MitmServiceImplBase::MitmServiceImplBase;
    ams::Result List(sf::Out<s32> count, s32 offset, const sf::OutMapAliasArray<NsApplicationRecord> &records) {
        if (!hiddenCount || offset < 0 || !records.GetSize()) return sm::mitm::ResultShouldForwardToSession();
        auto rc = scan(m_forward_service.get(), offset, records.GetPointer(), records.GetSize(), nullptr, count.GetPointer(), 3);
        if (R_FAILED(rc)) return sm::mitm::ResultShouldForwardToSession();
        R_SUCCEED();
    }
};
static_assert(IsIReadOnlyRecord<ReadOnlyRecord>);

#define GETTER_INFO(C,H) \
    AMS_SF_METHOD_INFO(C,H,7991,ams::Result,GetReadOnlyRecord,(sf::Out<sf::SharedPointer<nh::IReadOnlyRecord>> out),(out),ams::hos::Version_20_0_0) \
    AMS_SF_METHOD_INFO(C,H,7996,ams::Result,GetManager,(sf::Out<sf::SharedPointer<nh::IManager>> out),(out))
}
AMS_SF_DEFINE_MITM_INTERFACE(nh, IGetter, GETTER_INFO, 0x48474D02)
namespace nh {

// A returned non-domain object needs its own MITM session to forward unknown
// commands. Domain objects use the generated serializer and keep their ID.
struct GetterDispatch : sf::cmif::impl::ServiceDispatchTableBase {
    ams::Result ProcessMessageForMitm(sf::cmif::ServiceDispatchContext &, const sf::cmif::PointerAndSize &) const;
    ams::Result ProcessMessage(sf::cmif::ServiceDispatchContext &ctx, const sf::cmif::PointerAndSize &data) const {
        return ProcessMessageForMitm(ctx, data);
    }
};
class Getter : public IGetter {
    std::atomic<int> refs{1};
public:
    std::shared_ptr<Service> forward;
    sm::MitmProcessInfo client;
    Getter(std::shared_ptr<Service> f, const sm::MitmProcessInfo &c) : forward(std::move(f)), client(c) {}
    void AddReference() override { ++refs; }
    void Release() override { if (--refs == 0) delete this; }
    template<typename> static constexpr GetterDispatch s_CmifServiceDispatchTable{};
    static bool ShouldMitm(const sm::MitmProcessInfo &c) {
        return interceptHome && c.program_id == ncm::SystemAppletId::Qlaunch;
    }
    ams::Result _ams_sf_sync_GetManager(sf::Out<sf::SharedPointer<nh::IManager>> out) override {
        auto child = sf::hipc::ServerSession::CreateForwardService();
        R_TRY(serviceDispatch(forward.get(), 7996, .out_num_objects = 1, .out_objects = child.get()));
        out.SetValue(sf::CreateSharedObjectEmplaced<IManager, Manager>(std::shared_ptr<Service>(child), client),
                     sf::cmif::DomainObjectId{serviceGetObjectId(child.get())});
        R_SUCCEED();
    }
    ams::Result _ams_sf_sync_GetReadOnlyRecord(sf::Out<sf::SharedPointer<nh::IReadOnlyRecord>> out) override {
        auto child = sf::hipc::ServerSession::CreateForwardService();
        R_TRY(serviceDispatch(forward.get(), 7991, .out_num_objects = 1, .out_objects = child.get()));
        out.SetValue(sf::CreateSharedObjectEmplaced<IReadOnlyRecord, ReadOnlyRecord>(std::shared_ptr<Service>(child), client),
                     sf::cmif::DomainObjectId{serviceGetObjectId(child.get())});
        R_SUCCEED();
    }
};

ams::Result GetterDispatch::ProcessMessageForMitm(sf::cmif::ServiceDispatchContext &ctx, const sf::cmif::PointerAndSize &data) const {
    auto *self = static_cast<Getter *>(ctx.srv_obj);
    if (data.GetSize() < sizeof(CmifInHeader)) return ctx.session->ForwardRequest(ctx);
    const auto *header = static_cast<const CmifInHeader *>(data.GetPointer());
    if (header->magic != CMIF_IN_HEADER_MAGIC) return ctx.session->ForwardRequest(ctx);
    const u32 command = header->command_id;
    const bool wrapReadOnly = command == 7991 && hos::GetVersion() >= hos::Version_20_0_0;
    if (!interceptHome || (command != 7996 && !wrapReadOnly)) return ctx.session->ForwardRequest(ctx);
    if ((ctx.processor != nullptr) != static_cast<bool>(serviceIsDomain(self->forward.get()))) {
        return ctx.session->ForwardRequest(ctx);
    }
    if (serviceIsDomain(self->forward.get()))
        return IGetter::s_CmifServiceDispatchTable<IGetter>.ProcessMessageForMitm(ctx, data);

    R_TRY(ctx.session->ForwardRequest(ctx));
    void *buffer = ctx.out_message_buffer.GetPointer();
    const auto reply = hipcParseResponse(buffer);
    CmifResponse cmif{};
    if (R_FAILED(cmifParseResponse(&cmif, buffer, false, 0)) || reply.num_move_handles != 1) R_SUCCEED();
    auto child = sf::hipc::ServerSession::CreateForwardService();
    serviceCreateNonDomainSubservice(child.get(), self->forward.get(), reply.move_handles[0]);
    Handle server, client;
    auto rc = sf::hipc::CreateSession(&server, &client);
    if (R_FAILED(rc)) { child->own_handle = false; R_SUCCEED(); }
    if (wrapReadOnly) {
        auto object = sf::CreateSharedObjectEmplaced<IReadOnlyRecord, ReadOnlyRecord>(std::shared_ptr<Service>(child), self->client);
        rc = ctx.manager->RegisterMitmSession(server, sf::cmif::ServiceObjectHolder(std::move(object)), std::shared_ptr<Service>(child));
    } else {
        auto object = sf::CreateSharedObjectEmplaced<IManager, Manager>(std::shared_ptr<Service>(child), self->client);
        rc = ctx.manager->RegisterMitmSession(server, sf::cmif::ServiceObjectHolder(std::move(object)), std::shared_ptr<Service>(child));
    }
    if (R_FAILED(rc)) {
        svcCloseHandle(server); svcCloseHandle(client);
        child->own_handle = false;
        R_SUCCEED();
    }
    const_cast<Handle *>(reply.move_handles)[0] = client;
    R_SUCCEED();
}

#define CONTROL_INFO(C,H) \
    AMS_SF_METHOD_INFO(C,H,0,ams::Result,GetStatus,(sf::Out<hgm::Status> out),(out)) \
    AMS_SF_METHOD_INFO(C,H,1,ams::Result,GetActive,(const sf::OutMapAliasArray<u64> &out),(out)) \
    AMS_SF_METHOD_INFO(C,H,2,ams::Result,Reload,(sf::Out<u32> notified),(notified))
}
AMS_SF_DEFINE_INTERFACE(nh, IControl, CONTROL_INFO, 0x48474D03)
namespace nh {
class Control {
public:
    ams::Result Reload(sf::Out<u32> notified) {
        u32 sent = 0;
        auto rc = reloadPolicy(&sent);
        notified.SetValue(sent);
        if (R_FAILED(rc)) log("policy.reload.failed", 2, rc.GetValue());
        R_RETURN(rc);
    }
    ams::Result GetStatus(sf::Out<hgm::Status> out) {
        out.SetValue(status);
        R_SUCCEED();
    }
    ams::Result GetActive(const sf::OutMapAliasArray<u64> &out) {
        R_UNLESS(out.GetSize() >= hiddenCount, sf::cmif::ResultInvalidOutRawSize());
        if (out.GetSize()) std::memset(out.GetPointer(), 0, out.GetSize() * sizeof(u64));
        if (hiddenCount) std::memcpy(out.GetPointer(), hidden, hiddenCount * sizeof(u64));
        R_SUCCEED();
    }
};
struct Options : sf::hipc::DefaultServerManagerOptions {
    static constexpr bool CanManageMitmServers = true;
    static constexpr size_t PointerBufferSize = 0x1000;
    static constexpr size_t MaxDomains = 8;
    static constexpr size_t MaxDomainObjects = 128;
};
class ManagerServer : public sf::hipc::ServerManager<2, Options, 32> {
    ams::Result OnNeedsToAccept(int port, Server *server) override {
        AMS_UNUSED(port);
        std::shared_ptr<Service> f;
        sm::MitmProcessInfo c;
        server->AcknowledgeMitmSession(&f, &c);
        sf::SharedPointer<Getter> object(new Getter(f, c), false);
        return this->AcceptMitmImpl(server, std::move(object), f);
    }
public:
    void Run() {
        auto rc = this->RegisterObjectForServer(sf::CreateSharedObjectEmplaced<IControl, Control>(), sm::ServiceName::Encode(hgm::ServiceName), 4);
        R_ABORT_UNLESS(rc);
        if (interceptHome) {
            bool available = false;
            bool alreadyMitm = false;
            rc = sm::HasService(&available, sm::ServiceName::Encode("ns:am2"));
            if (R_SUCCEEDED(rc)) rc = sm::mitm::HasMitm(&alreadyMitm, sm::ServiceName::Encode("ns:am2"));
            if (R_FAILED(rc) || !available || alreadyMitm) {
                status.flags |= hgm::MitmUnavailable;
                log("MITM.skipped: missing/conflicting service", 0, rc.GetValue());
            } else {
                rc = this->RegisterMitmServer<Getter>(0, sm::ServiceName::Encode("ns:am2"));
                log("MITM.register", 0, rc.GetValue());
                if (R_FAILED(rc)) {
                    status.flags |= hgm::MitmUnavailable;
                    R_DISCARD(sm::mitm::ClearFutureMitm(sm::ServiceName::Encode("ns:am2")));
                }
            }
        }
        log("server.ready");
        this->LoopProcess();
    }
};
}

namespace {
alignas(0x1000) constinit u8 heap[0x100000];
void *allocate(size_t size, size_t align = 16) {
    return ams::init::GetAllocator()->Allocate(size ? size : 1, align);
}
void deallocate(void *p, size_t = 0) { if (p) ams::init::GetAllocator()->Free(p); }
}
namespace ams {
namespace init {
void InitializeSystemModuleBeforeConstructors() {
    InitializeAllocator(heap, sizeof(heap));
}
void InitializeSystemModule() {
    R_ABORT_UNLESS(sm::Initialize());
    fs::SetAllocator([](size_t n) { return allocate(n); }, deallocate);
    fs::SetEnabledAutoAbort(false);
    fs::InitializeForSystem();
    auto rc = fs::MountSdCard("sdmc");
    nh::sdMounted = R_SUCCEEDED(rc);
    if (R_FAILED(rc)) nh::status.flags |= hgm::SdUnavailable;
    nh::initLog();
}
void FinalizeSystemModule() {}
void Startup() {}
}
ncm::ProgramId CurrentProgramId = {0x00FF48474D000001ul};
namespace result { bool CallFatalOnResultAssertion = true; }
void Main() {
    nh::loadPolicy();
    nh::interceptHome = nh::sdMounted && !(nh::status.flags & hgm::EmergencyDisabled);
    nh::log("config.loaded", nh::status.hidden_count);
    static nh::ManagerServer server;
    server.Run();
}
}
extern "C" void *__libnx_alloc(size_t size) { return allocate(size); }
extern "C" void *__libnx_aligned_alloc(size_t align, size_t size) { return allocate(size, align); }
extern "C" void __libnx_free(void *p) { deallocate(p); }
void *operator new(size_t n) { auto *p = allocate(n); AMS_ABORT_UNLESS(p); return p; }
void *operator new[](size_t n) { return ::operator new(n); }
void *operator new(size_t n, const std::nothrow_t &) { return allocate(n); }
void *operator new[](size_t n, const std::nothrow_t &) { return allocate(n); }
void *operator new(size_t n, std::align_val_t a) { auto *p = allocate(n, static_cast<size_t>(a)); AMS_ABORT_UNLESS(p); return p; }
void operator delete(void *p) { deallocate(p); }
void operator delete[](void *p) { deallocate(p); }
void operator delete(void *p, size_t n) { deallocate(p, n); }
void operator delete[](void *p, size_t n) { deallocate(p, n); }
void operator delete(void *p, std::align_val_t) { deallocate(p); }
void *operator new[](size_t n, std::align_val_t a) { return ::operator new(n, a); }
void operator delete[](void *p, std::align_val_t) { deallocate(p); }
void operator delete(void *p, size_t n, std::align_val_t) { deallocate(p, n); }
void operator delete[](void *p, size_t n, std::align_val_t) { deallocate(p, n); }
