#include "platform/startup_manager.h"

#include <windows.h>

#include <array>

namespace autoclicker {

Result<void> set_start_with_windows(bool enabled) {
    wchar_t module_path[MAX_PATH]{};
    const auto length = GetModuleFileNameW(nullptr, module_path, MAX_PATH);
    if (length == 0 || length >= MAX_PATH) {
        return Result<void>::failure("unable to locate executable path");
    }

    HKEY key = nullptr;
    const auto open_result = RegOpenKeyExW(HKEY_CURRENT_USER,
                                           L"Software\\Microsoft\\Windows\\CurrentVersion\\Run",
                                           0, KEY_SET_VALUE, &key);
    if (open_result != ERROR_SUCCESS) {
        return Result<void>::failure("unable to open startup registry key");
    }

    constexpr wchar_t value_name[] = L"Autoclicker";
    LONG result = ERROR_SUCCESS;
    if (enabled) {
        result = RegSetValueExW(key, value_name, 0, REG_SZ,
                                reinterpret_cast<const BYTE*>(module_path),
                                static_cast<DWORD>((length + 1) * sizeof(wchar_t)));
    } else {
        result = RegDeleteValueW(key, value_name);
        if (result == ERROR_FILE_NOT_FOUND) {
            result = ERROR_SUCCESS;
        }
    }
    RegCloseKey(key);
    return result == ERROR_SUCCESS ? Result<void>::success()
                                   : Result<void>::failure("unable to update startup setting");
}

} // namespace autoclicker

