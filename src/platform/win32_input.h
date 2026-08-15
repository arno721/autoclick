#pragma once

#include "core/input_sink.h"

#include <mutex>
#include <set>

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

namespace autoclicker {

class Win32InputSink final : public IInputSink {
public:
    Result<void> mouse_move(const MouseMovePayload& payload) override;
    Result<void> mouse_button(const MouseButtonPayload& payload) override;
    Result<void> mouse_wheel(const MouseWheelPayload& payload) override;
    Result<void> key_event(const KeyPayload& payload) override;
    Result<void> text_input(std::string_view utf8) override;
    Result<void> clipboard_paste(std::string_view utf8) override;
    void release_all() noexcept override;

private:
    Result<void> send(INPUT* inputs, std::size_t count);
    Result<void> send_key(WORD virtual_key, DWORD flags);
    Result<void> send_mouse(DWORD flags, DWORD data = 0, LONG dx = 0, LONG dy = 0);
    static DWORD mouse_button_flags(MouseButton button, bool down);
    static DWORD mouse_button_data(MouseButton button);
    static LONG absolute_x(LONG x);
    static LONG absolute_y(LONG y);

    std::mutex mutex_;
    std::set<WORD> held_keys_;
    std::set<MouseButton> held_buttons_;
};

} // namespace autoclicker
