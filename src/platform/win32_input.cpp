#include "platform/win32_input.h"

#include <algorithm>
#include <string>
#include <vector>
#include <windowsx.h>

namespace autoclicker {
namespace {

std::wstring utf8_to_wide(std::string_view text) {
    if (text.empty()) {
        return {};
    }
    const int length = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, text.data(),
                                          static_cast<int>(text.size()), nullptr, 0);
    if (length <= 0) {
        return {};
    }
    std::wstring result(static_cast<std::size_t>(length), L'\0');
    MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, text.data(), static_cast<int>(text.size()),
                        result.data(), length);
    return result;
}

} // namespace

Result<void> Win32InputSink::send(INPUT* inputs, std::size_t count) {
    const auto sent = SendInput(static_cast<UINT>(count), inputs, sizeof(INPUT));
    if (sent != count) {
        return Result<void>::failure("SendInput failed: " + std::to_string(GetLastError()));
    }
    return Result<void>::success();
}

Result<void> Win32InputSink::send_key(WORD virtual_key, DWORD flags) {
    INPUT input{};
    input.type = INPUT_KEYBOARD;
    input.ki.wVk = virtual_key;
    input.ki.dwFlags = flags;
    return send(&input, 1);
}

Result<void> Win32InputSink::send_mouse(DWORD flags, DWORD data, LONG dx, LONG dy) {
    INPUT input{};
    input.type = INPUT_MOUSE;
    input.mi.dwFlags = flags;
    input.mi.mouseData = data;
    input.mi.dx = dx;
    input.mi.dy = dy;
    return send(&input, 1);
}

DWORD Win32InputSink::mouse_button_flags(MouseButton button, bool down) {
    switch (button) {
    case MouseButton::Left: return down ? MOUSEEVENTF_LEFTDOWN : MOUSEEVENTF_LEFTUP;
    case MouseButton::Middle: return down ? MOUSEEVENTF_MIDDLEDOWN : MOUSEEVENTF_MIDDLEUP;
    case MouseButton::Right: return down ? MOUSEEVENTF_RIGHTDOWN : MOUSEEVENTF_RIGHTUP;
    case MouseButton::X1:
    case MouseButton::X2: return down ? MOUSEEVENTF_XDOWN : MOUSEEVENTF_XUP;
    }
    return 0;
}

DWORD Win32InputSink::mouse_button_data(MouseButton button) {
    return button == MouseButton::X2 ? XBUTTON2 : XBUTTON1;
}

LONG Win32InputSink::absolute_x(LONG x) {
    const auto left = GetSystemMetrics(SM_XVIRTUALSCREEN);
    const auto width = std::max(1, GetSystemMetrics(SM_CXVIRTUALSCREEN) - 1);
    return static_cast<LONG>((static_cast<long long>(x - left) * 65535LL) / width);
}

LONG Win32InputSink::absolute_y(LONG y) {
    const auto top = GetSystemMetrics(SM_YVIRTUALSCREEN);
    const auto height = std::max(1, GetSystemMetrics(SM_CYVIRTUALSCREEN) - 1);
    return static_cast<LONG>((static_cast<long long>(y - top) * 65535LL) / height);
}

Result<void> Win32InputSink::mouse_move(const MouseMovePayload& payload) {
    std::lock_guard lock(mutex_);
    if (payload.coordinate == CoordinateMode::Relative) {
        return send_mouse(MOUSEEVENTF_MOVE, 0, payload.x, payload.y);
    }
    return send_mouse(MOUSEEVENTF_MOVE | MOUSEEVENTF_ABSOLUTE | MOUSEEVENTF_VIRTUALDESK, 0,
                      absolute_x(payload.x), absolute_y(payload.y));
}

Result<void> Win32InputSink::mouse_button(const MouseButtonPayload& payload) {
    std::lock_guard lock(mutex_);
    const bool down = payload.action == MouseButtonAction::Down;
    const auto result = send_mouse(mouse_button_flags(payload.button, down),
                                   payload.button == MouseButton::X1 || payload.button == MouseButton::X2
                                       ? mouse_button_data(payload.button)
                                       : 0);
    if (!result) {
        return result;
    }
    if (down) {
        held_buttons_.insert(payload.button);
    } else {
        held_buttons_.erase(payload.button);
    }
    return Result<void>::success();
}

Result<void> Win32InputSink::mouse_wheel(const MouseWheelPayload& payload) {
    std::lock_guard lock(mutex_);
    return send_mouse(MOUSEEVENTF_WHEEL, static_cast<DWORD>(payload.delta));
}

Result<void> Win32InputSink::key_event(const KeyPayload& payload) {
    std::lock_guard lock(mutex_);
    const auto base_flags = (payload.scan_code ? KEYEVENTF_SCANCODE : 0) |
                            (payload.extended ? KEYEVENTF_EXTENDEDKEY : 0);
    const auto send_payload = [this, &payload, base_flags](WORD key, DWORD extra) {
        INPUT input{};
        input.type = INPUT_KEYBOARD;
        if (payload.scan_code) input.ki.wScan = key;
        else input.ki.wVk = key;
        input.ki.dwFlags = base_flags | extra;
        return send(&input, 1);
    };
    const auto send_down = [&](WORD key) { return send_payload(key, 0); };
    const auto send_up = [&](WORD key) { return send_payload(key, KEYEVENTF_KEYUP); };

    if (payload.action == KeyActionKind::Down) {
        for (const auto modifier : payload.modifiers) {
            if (const auto result = send_down(modifier); !result) return result;
            held_keys_.insert(modifier);
        }
        if (const auto result = send_down(payload.virtual_key); !result) return result;
        held_keys_.insert(payload.virtual_key);
        return Result<void>::success();
    }
    if (payload.action == KeyActionKind::Up) {
        if (const auto result = send_up(payload.virtual_key); !result) return result;
        held_keys_.erase(payload.virtual_key);
        for (auto it = payload.modifiers.rbegin(); it != payload.modifiers.rend(); ++it) {
            if (const auto result = send_up(*it); !result) return result;
            held_keys_.erase(*it);
        }
        return Result<void>::success();
    }

    for (const auto modifier : payload.modifiers) {
        if (const auto result = send_down(modifier); !result) return result;
    }
    if (const auto result = send_down(payload.virtual_key); !result) return result;
    if (const auto result = send_up(payload.virtual_key); !result) return result;
    for (auto it = payload.modifiers.rbegin(); it != payload.modifiers.rend(); ++it) {
        if (const auto result = send_up(*it); !result) return result;
    }
    return Result<void>::success();
}

Result<void> Win32InputSink::clipboard_paste(std::string_view utf8) {
    const auto wide = utf8_to_wide(utf8);
    if (wide.empty() && !utf8.empty()) return Result<void>::failure("invalid UTF-8 clipboard text");
    if (!OpenClipboard(nullptr)) return Result<void>::failure("OpenClipboard failed");
    EmptyClipboard();
    const auto bytes = (wide.size() + 1) * sizeof(wchar_t);
    const auto memory = GlobalAlloc(GMEM_MOVEABLE, bytes);
    if (!memory) {
        CloseClipboard();
        return Result<void>::failure("GlobalAlloc failed");
    }
    const auto destination = static_cast<wchar_t*>(GlobalLock(memory));
    if (!destination) {
        GlobalFree(memory);
        CloseClipboard();
        return Result<void>::failure("GlobalLock failed");
    }
    std::copy(wide.begin(), wide.end(), destination);
    destination[wide.size()] = L'\0';
    GlobalUnlock(memory);
    if (!SetClipboardData(CF_UNICODETEXT, memory)) {
        GlobalFree(memory);
        CloseClipboard();
        return Result<void>::failure("SetClipboardData failed");
    }
    CloseClipboard();
    return key_event(KeyPayload{static_cast<std::uint16_t>('V'), KeyActionKind::Tap, {VK_CONTROL}});
}

Result<void> Win32InputSink::text_input(std::string_view utf8) {
    const auto wide = utf8_to_wide(utf8);
    if (wide.empty() && !utf8.empty()) {
        return Result<void>::failure("invalid UTF-8 text");
    }
    std::lock_guard lock(mutex_);
    std::vector<INPUT> inputs;
    inputs.reserve(wide.size() * 2);
    for (const auto character : wide) {
        INPUT down{};
        down.type = INPUT_KEYBOARD;
        down.ki.wScan = character;
        down.ki.dwFlags = KEYEVENTF_UNICODE;
        inputs.push_back(down);
        INPUT up = down;
        up.ki.dwFlags |= KEYEVENTF_KEYUP;
        inputs.push_back(up);
    }
    return inputs.empty() ? Result<void>::success() : send(inputs.data(), inputs.size());
}

void Win32InputSink::release_all() noexcept {
    try {
        std::lock_guard lock(mutex_);
        for (const auto key : held_keys_) {
            (void)send_key(key, KEYEVENTF_KEYUP);
        }
        for (const auto button : held_buttons_) {
            (void)send_mouse(mouse_button_flags(button, false),
                             button == MouseButton::X1 || button == MouseButton::X2
                                 ? mouse_button_data(button)
                                 : 0);
        }
        held_keys_.clear();
        held_buttons_.clear();
    } catch (...) {
        held_keys_.clear();
        held_buttons_.clear();
    }
}

} // namespace autoclicker
