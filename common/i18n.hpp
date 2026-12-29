#pragma once
#include <cstddef>
#include <string_view>

namespace hgm::i18n {
enum class Language { English, SimplifiedChinese, TraditionalChinese };
constexpr Language languageFor(std::string_view code) {
    if (code == "zh-CN" || code == "zh-Hans") return Language::SimplifiedChinese;
    if (code == "zh-TW" || code == "zh-Hant") return Language::TraditionalChinese;
    return Language::English;
}

enum class Text {
    AppName,
    Summary,
    Hidden,
    Shown,
    NoGames,
    RestoreAll,
    RestorePrompt,
    Cancel,
    SavedReboot,
    SaveFailed,
    BackendOffline,
    BackendDisabled,
    UpdateBackend,
    CatalogFailed,
    Count
};

// English is the fallback for unsupported system languages.
inline constexpr const char *Translations[][3] = {
    {"GameHide", "游戏隐藏", "遊戲隱藏"}, // AppName
    {"Hidden: %zu / %zu", "已隐藏 %zu / %zu", "已隱藏 %zu / %zu"}, // Summary
    {"Hidden", "隐藏", "隱藏"}, // Hidden
    {"Shown", "显示", "顯示"}, // Shown
    {"No games found", "暂无游戏", "暫無遊戲"}, // NoGames
    {"Show all games", "恢复全部游戏", "顯示全部遊戲"}, // RestoreAll
    {"Show all %zu hidden games?", "恢复全部 %zu 款隐藏游戏？", "顯示全部 %zu 款隱藏遊戲？"}, // RestorePrompt
    {"Cancel", "取消", "取消"}, // Cancel
    {"Saved (reboot to apply)", "已保存，重启后生效", "已儲存，重啟後生效"}, // SavedReboot
    {"Save failed", "保存失败", "儲存失敗"}, // SaveFailed
    {"Sysmodule offline", "后台未运行", "背景模組未執行"}, // BackendOffline
    {"Sysmodule disabled", "后台未启用", "背景模組未啟用"}, // BackendDisabled
    {"Update sysmodule and reboot", "请更新后台并重启", "請更新背景模組並重啟"}, // UpdateBackend
    {"Failed to load games", "游戏列表读取失败", "遊戲清單讀取失敗"}, // CatalogFailed
};
static_assert(sizeof(Translations) / sizeof(Translations[0]) == static_cast<size_t>(Text::Count));

constexpr const char *text(Text id, Language language) {
    return Translations[static_cast<size_t>(id)][static_cast<size_t>(language)];
}
}
