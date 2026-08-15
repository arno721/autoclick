#pragma once

#include "core/target_services.h"

#include <windows.h>

namespace autoclicker::v2 {

class Win32TargetResolver final : public TargetResolver {
public:
    Result<WindowInfo> resolve(const TargetSelector& selector) override;
    Result<WindowInfo> reacquire(const TargetSelector& selector) override { return resolve(selector); }
    Result<void> activate(const WindowInfo& window) override;
    Result<void> set_operation(const WindowInfo& window, WindowOperation operation,
                               std::int32_t first, std::int32_t second) override;
    Result<ScreenPoint> client_to_screen(const WindowInfo& window, ScreenPoint point) override;
    Result<ScreenPoint> screen_to_client(const WindowInfo& window, ScreenPoint point) override;

private:
    static HWND hwnd(const WindowInfo& window) noexcept;
    static WindowInfo describe(HWND window);
};

} // namespace autoclicker::v2
