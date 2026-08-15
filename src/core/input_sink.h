#pragma once

#include "core/model.h"
#include "core/result.h"

#include <string_view>

namespace autoclicker {

class IInputSink {
public:
    virtual ~IInputSink() = default;

    virtual Result<void> mouse_move(const MouseMovePayload& payload) = 0;
    virtual Result<void> mouse_button(const MouseButtonPayload& payload) = 0;
    virtual Result<void> mouse_wheel(const MouseWheelPayload& payload) = 0;
    virtual Result<void> key_event(const KeyPayload& payload) = 0;
    virtual Result<void> text_input(std::string_view utf8) = 0;
    virtual Result<void> clipboard_paste(std::string_view utf8) { return text_input(utf8); }
    virtual void release_all() noexcept = 0;
};

} // namespace autoclicker
