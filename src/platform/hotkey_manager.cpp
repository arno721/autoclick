#include "platform/hotkey_manager.h"

namespace autoclicker {

UINT HotkeyManager::modifiers_to_native(std::uint32_t modifiers) {
    UINT result = MOD_NOREPEAT;
    if ((modifiers & HotkeyCtrl) != 0) result |= MOD_CONTROL;
    if ((modifiers & HotkeyAlt) != 0) result |= MOD_ALT;
    if ((modifiers & HotkeyShift) != 0) result |= MOD_SHIFT;
    if ((modifiers & HotkeyWin) != 0) result |= MOD_WIN;
    return result;
}

Result<void> HotkeyManager::register_all(HWND window, const GlobalHotkeys& hotkeys) {
    unregister_all(window_);
    const Hotkey values[] = {hotkeys.start_stop, hotkeys.pause_resume, hotkeys.panic_stop};
    for (int index = 0; index < 3; ++index) {
        if (!RegisterHotKey(window, index + 1, modifiers_to_native(values[index].modifiers),
                            values[index].virtual_key)) {
            unregister_all(window);
            return Result<void>::failure("global hotkey registration failed: " +
                                         std::to_string(GetLastError()));
        }
    }
    registered_ = true;
    window_ = window;
    return Result<void>::success();
}

Result<void> HotkeyManager::register_profile_hotkeys(HWND window,
                                                     const std::vector<v2::ProfileV2>& profiles) {
    if (!window) return Result<void>::failure("profile hotkeys require a window");
    int id = 100;
    for (const auto& profile : profiles) {
        for (const auto& trigger : profile.triggers) {
            if (!trigger.enabled || trigger.type != v2::TriggerType::Hotkey) continue;
            if (id > 1999) return Result<void>::failure("too many profile hotkeys");
            if (!RegisterHotKey(window, id, modifiers_to_native(trigger.hotkey.modifiers),
                                trigger.hotkey.virtual_key)) {
                return Result<void>::failure("profile hotkey registration failed: " +
                                             std::to_string(GetLastError()));
            }
            auto stored = trigger;
            if (stored.profile_id.empty()) stored.profile_id = profile.id;
            profile_hotkeys_[id++] = std::move(stored);
        }
    }
    return Result<void>::success();
}

void HotkeyManager::unregister_all(HWND window) noexcept {
    if (!window) {
        return;
    }
    for (int id = 1; id <= 3; ++id) {
        UnregisterHotKey(window, id);
    }
    for (const auto& [id, trigger] : profile_hotkeys_) {
        (void)trigger;
        UnregisterHotKey(window, id);
    }
    profile_hotkeys_.clear();
    registered_ = false;
    if (window_ == window) {
        window_ = nullptr;
    }
}

const v2::TriggerSpec* HotkeyManager::profile_trigger(int id) const noexcept {
    const auto found = profile_hotkeys_.find(id);
    return found == profile_hotkeys_.end() ? nullptr : &found->second;
}

} // namespace autoclicker
