#pragma once

#include "core/model.h"
#include "core/result.h"
#include "core/v2_model.h"

#include <windows.h>
#include <map>
#include <vector>

namespace autoclicker {

class HotkeyManager {
public:
    static constexpr int StartStopId = 1;
    static constexpr int PauseResumeId = 2;
    static constexpr int PanicStopId = 3;

    Result<void> register_all(HWND window, const GlobalHotkeys& hotkeys);
    Result<void> register_profile_hotkeys(HWND window, const std::vector<v2::ProfileV2>& profiles);
    void unregister_all(HWND window) noexcept;
    static int action_for_id(int id) noexcept { return id; }
    const v2::TriggerSpec* profile_trigger(int id) const noexcept;

private:
    static UINT modifiers_to_native(std::uint32_t modifiers);
    bool registered_{false};
    HWND window_{nullptr};
    std::map<int, v2::TriggerSpec> profile_hotkeys_;
};

} // namespace autoclicker
