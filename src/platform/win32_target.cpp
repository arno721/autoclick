#include "platform/win32_target.h"

#include <algorithm>
#include <cwctype>
#include <filesystem>
#include <iterator>
#include <string>

namespace autoclicker::v2 {
namespace {

std::wstring wide(const std::string& value) {
    if (value.empty()) return {};
    const auto length = MultiByteToWideChar(CP_UTF8, 0, value.data(), static_cast<int>(value.size()), nullptr, 0);
    if (length <= 0) return {};
    std::wstring result(static_cast<std::size_t>(length), L'\0');
    MultiByteToWideChar(CP_UTF8, 0, value.data(), static_cast<int>(value.size()), result.data(), length);
    return result;
}

std::string utf8(const std::wstring& value) {
    if (value.empty()) return {};
    const auto length = WideCharToMultiByte(CP_UTF8, 0, value.data(), static_cast<int>(value.size()),
                                           nullptr, 0, nullptr, nullptr);
    if (length <= 0) return {};
    std::string result(static_cast<std::size_t>(length), '\0');
    WideCharToMultiByte(CP_UTF8, 0, value.data(), static_cast<int>(value.size()), result.data(), length,
                        nullptr, nullptr);
    return result;
}

bool pattern_match(const std::wstring& text, const std::wstring& pattern) {
    if (pattern.empty()) return true;
    const auto lower = [](std::wstring value) {
        std::transform(value.begin(), value.end(), value.begin(), [](wchar_t character) {
            return static_cast<wchar_t>(std::towlower(character));
        });
        return value;
    };
    const auto value = lower(text);
    const auto wanted = lower(pattern);
    if (wanted.find(L'*') == std::wstring::npos) return value.find(wanted) != std::wstring::npos;
    std::size_t position = 0;
    std::size_t part_start = 0;
    while (part_start <= wanted.size()) {
        const auto star = wanted.find(L'*', part_start);
        const auto part = wanted.substr(part_start, star == std::wstring::npos ? star : star - part_start);
        if (!part.empty()) {
            const auto found = value.find(part, position);
            if (found == std::wstring::npos) return false;
            position = found + part.size();
        }
        if (star == std::wstring::npos) break;
        part_start = star + 1;
    }
    return wanted.front() == L'*' || position == value.size() ||
           (wanted.back() == L'*' && position <= value.size());
}

std::string process_name(DWORD process_id) {
    const auto process = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, process_id);
    if (!process) return {};
    wchar_t path[MAX_PATH]{};
    DWORD length = MAX_PATH;
    const auto ok = QueryFullProcessImageNameW(process, 0, path, &length);
    CloseHandle(process);
    if (!ok) return {};
    return std::filesystem::path(std::wstring(path, length)).filename().string();
}

struct SearchContext {
    const TargetSelector* selector;
    HWND result{nullptr};
};

BOOL CALLBACK find_window(HWND window, LPARAM parameter) {
    auto& context = *reinterpret_cast<SearchContext*>(parameter);
    if (!IsWindowVisible(window) && context.selector->mode != TargetMode::Attached) return TRUE;
    wchar_t title[512]{}, class_name[256]{};
    GetWindowTextW(window, title, static_cast<int>(std::size(title)));
    GetClassNameW(window, class_name, static_cast<int>(std::size(class_name)));
    DWORD process_id = 0;
    GetWindowThreadProcessId(window, &process_id);
    if (!pattern_match(title, wide(context.selector->title_pattern)) ||
        !pattern_match(class_name, wide(context.selector->class_pattern)) ||
        !pattern_match(wide(process_name(process_id)), wide(context.selector->process_pattern))) {
        return TRUE;
    }
    context.result = window;
    return FALSE;
}

} // namespace

HWND Win32TargetResolver::hwnd(const WindowInfo& window) noexcept {
    return reinterpret_cast<HWND>(window.handle);
}

WindowInfo Win32TargetResolver::describe(HWND window) {
    WindowInfo result;
    result.handle = reinterpret_cast<std::uintptr_t>(window);
    wchar_t title[512]{}, class_name[256]{};
    GetWindowTextW(window, title, static_cast<int>(std::size(title)));
    GetClassNameW(window, class_name, static_cast<int>(std::size(class_name)));
    result.title = utf8(title);
    result.class_name = utf8(class_name);
    DWORD process_id = 0;
    GetWindowThreadProcessId(window, &process_id);
    result.process_id = process_id;
    result.process_name = process_name(result.process_id);
    RECT rectangle{};
    GetWindowRect(window, &rectangle);
    result.window_rect = {rectangle.left, rectangle.top, rectangle.right, rectangle.bottom};
    RECT client{};
    GetClientRect(window, &client);
    POINT origin{client.left, client.top};
    ClientToScreen(window, &origin);
    result.client_rect = {origin.x, origin.y, origin.x + client.right - client.left,
                          origin.y + client.bottom - client.top};
    result.visible = IsWindowVisible(window) != FALSE;
    result.minimized = IsIconic(window) != FALSE;
    result.maximized = IsZoomed(window) != FALSE;
    result.foreground = GetForegroundWindow() == window;
    return result;
}

Result<WindowInfo> Win32TargetResolver::resolve(const TargetSelector& selector) {
    HWND window = selector.window_handle != 0 ? reinterpret_cast<HWND>(selector.window_handle) : nullptr;
    if (window == nullptr && selector.mode == TargetMode::Foreground) window = GetForegroundWindow();
    if (window == nullptr && selector.mode == TargetMode::ActiveDesktop) window = GetForegroundWindow();
    if (window == nullptr) {
        SearchContext context{&selector};
        EnumWindows(find_window, reinterpret_cast<LPARAM>(&context));
        window = context.result;
    }
    if (!window || !IsWindow(window)) return Result<WindowInfo>::failure("target window not found");
    const auto result = describe(window);
    if (!pattern_match(wide(result.title), wide(selector.title_pattern)) ||
        !pattern_match(wide(result.class_name), wide(selector.class_pattern)) ||
        !pattern_match(wide(result.process_name), wide(selector.process_pattern))) {
        return Result<WindowInfo>::failure("target window does not match selector");
    }
    return Result<WindowInfo>::success(result);
}

Result<void> Win32TargetResolver::activate(const WindowInfo& window) {
    const auto target = hwnd(window);
    if (!target || !IsWindow(target)) return Result<void>::failure("invalid target window");
    if (IsIconic(target)) ShowWindow(target, SW_RESTORE);
    if (!SetForegroundWindow(target)) return Result<void>::failure("unable to activate target window");
    return Result<void>::success();
}

Result<void> Win32TargetResolver::set_operation(const WindowInfo& window, WindowOperation operation,
                                                std::int32_t first, std::int32_t second) {
    const auto target = hwnd(window);
    if (!target || !IsWindow(target)) return Result<void>::failure("invalid target window");
    switch (operation) {
    case WindowOperation::Activate: return activate(window);
    case WindowOperation::Restore: ShowWindow(target, SW_RESTORE); break;
    case WindowOperation::Minimize: ShowWindow(target, SW_MINIMIZE); break;
    case WindowOperation::Maximize: ShowWindow(target, SW_MAXIMIZE); break;
    case WindowOperation::Move:
    case WindowOperation::Resize: {
        RECT rectangle{};
        GetWindowRect(target, &rectangle);
        const auto width = operation == WindowOperation::Resize ? first : rectangle.right - rectangle.left;
        const auto height = operation == WindowOperation::Resize ? second : rectangle.bottom - rectangle.top;
        const auto x = operation == WindowOperation::Move ? first : rectangle.left;
        const auto y = operation == WindowOperation::Move ? second : rectangle.top;
        if (!MoveWindow(target, x, y, (std::max)(1L, static_cast<LONG>(width)),
                        (std::max)(1L, static_cast<LONG>(height)), TRUE)) {
            return Result<void>::failure("unable to move or resize target window");
        }
        break;
    }
    case WindowOperation::AlwaysOnTop:
        SetWindowPos(target, first != 0 ? HWND_TOPMOST : HWND_NOTOPMOST, 0, 0, 0, 0,
                     SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
        break;
    }
    return Result<void>::success();
}

Result<ScreenPoint> Win32TargetResolver::client_to_screen(const WindowInfo& window, ScreenPoint point) {
    POINT value{point.x, point.y};
    if (!ClientToScreen(hwnd(window), &value)) return Result<ScreenPoint>::failure("ClientToScreen failed");
    return Result<ScreenPoint>::success({value.x, value.y});
}

Result<ScreenPoint> Win32TargetResolver::screen_to_client(const WindowInfo& window, ScreenPoint point) {
    POINT value{point.x, point.y};
    if (!ScreenToClient(hwnd(window), &value)) return Result<ScreenPoint>::failure("ScreenToClient failed");
    return Result<ScreenPoint>::success({value.x, value.y});
}

} // namespace autoclicker::v2
