#include "persistence/json_codec.h"

#include <stdexcept>

namespace autoclicker {
namespace {

std::string mouse_button_name(MouseButton button) {
    switch (button) {
    case MouseButton::Left: return "left";
    case MouseButton::Middle: return "middle";
    case MouseButton::Right: return "right";
    case MouseButton::X1: return "x1";
    case MouseButton::X2: return "x2";
    }
    return "left";
}

MouseButton parse_mouse_button(const std::string& value) {
    if (value == "middle") return MouseButton::Middle;
    if (value == "right") return MouseButton::Right;
    if (value == "x1") return MouseButton::X1;
    if (value == "x2") return MouseButton::X2;
    return MouseButton::Left;
}

std::string action_name(MouseButtonAction action) {
    switch (action) {
    case MouseButtonAction::Down: return "down";
    case MouseButtonAction::Up: return "up";
    case MouseButtonAction::Click: return "click";
    }
    return "click";
}

MouseButtonAction parse_button_action(const std::string& value) {
    if (value == "down") return MouseButtonAction::Down;
    if (value == "up") return MouseButtonAction::Up;
    return MouseButtonAction::Click;
}

std::string key_action_name(KeyActionKind action) {
    switch (action) {
    case KeyActionKind::Down: return "down";
    case KeyActionKind::Up: return "up";
    case KeyActionKind::Tap: return "tap";
    }
    return "tap";
}

KeyActionKind parse_key_action(const std::string& value) {
    if (value == "down") return KeyActionKind::Down;
    if (value == "up") return KeyActionKind::Up;
    return KeyActionKind::Tap;
}

std::string action_type_name(ActionType type) {
    switch (type) {
    case ActionType::MouseMove: return "mouse_move";
    case ActionType::MouseButton: return "mouse_button";
    case ActionType::MouseWheel: return "mouse_wheel";
    case ActionType::Key: return "key";
    case ActionType::Text: return "text";
    case ActionType::ClipboardPaste: return "clipboard_paste";
    case ActionType::Delay: return "delay";
    }
    return "delay";
}

ActionType parse_action_type(const std::string& value) {
    if (value == "mouse_move") return ActionType::MouseMove;
    if (value == "mouse_button") return ActionType::MouseButton;
    if (value == "mouse_wheel") return ActionType::MouseWheel;
    if (value == "key") return ActionType::Key;
    if (value == "text") return ActionType::Text;
    if (value == "clipboard_paste") return ActionType::ClipboardPaste;
    return ActionType::Delay;
}

std::string run_mode_name(RunMode mode) {
    switch (mode) {
    case RunMode::Once: return "once";
    case RunMode::Count: return "count";
    case RunMode::Infinite: return "infinite";
    }
    return "once";
}

RunMode parse_run_mode(const std::string& value) {
    if (value == "count") return RunMode::Count;
    if (value == "infinite") return RunMode::Infinite;
    return RunMode::Once;
}

std::string coordinate_name(CoordinateMode mode) {
    return mode == CoordinateMode::Relative ? "relative" : "absolute";
}

CoordinateMode parse_coordinate(const std::string& value) {
    return value == "relative" ? CoordinateMode::Relative : CoordinateMode::Absolute;
}

} // namespace

void to_json(json& value, const Hotkey& hotkey) {
    value = json{{"modifiers", hotkey.modifiers}, {"virtual_key", hotkey.virtual_key}};
}

void from_json(const json& value, Hotkey& hotkey) {
    hotkey.modifiers = value.value("modifiers", HotkeyNone);
    hotkey.virtual_key = static_cast<std::uint16_t>(value.value("virtual_key", 0));
}

void to_json(json& value, const TimingRange& range) {
    value = json{{"min_ms", range.min_ms}, {"max_ms", range.max_ms}};
}

void from_json(const json& value, TimingRange& range) {
    range.min_ms = value.value("min_ms", 0u);
    range.max_ms = value.value("max_ms", range.min_ms);
}

void to_json(json& value, const Action& action) {
    value = json{{"type", action_type_name(action.type)},
                 {"repeat_count", action.repeat_count},
                 {"delay_after", action.delay_after}};

    if (const auto* mouse_move = std::get_if<MouseMovePayload>(&action.payload)) {
        value["x"] = mouse_move->x;
        value["y"] = mouse_move->y;
        value["coordinate"] = coordinate_name(mouse_move->coordinate);
    } else if (const auto* mouse_button = std::get_if<MouseButtonPayload>(&action.payload)) {
        value["button"] = mouse_button_name(mouse_button->button);
        value["action"] = action_name(mouse_button->action);
        value["hold_ms"] = mouse_button->hold_ms;
    } else if (const auto* mouse_wheel = std::get_if<MouseWheelPayload>(&action.payload)) {
        value["delta"] = mouse_wheel->delta;
    } else if (const auto* key = std::get_if<KeyPayload>(&action.payload)) {
        value["virtual_key"] = key->virtual_key;
        value["action"] = key_action_name(key->action);
        value["modifiers"] = key->modifiers;
        value["scan_code"] = key->scan_code;
        value["extended"] = key->extended;
    } else if (const auto* text = std::get_if<TextPayload>(&action.payload)) {
        value["text"] = text->utf8;
    } else if (const auto* delay = std::get_if<DelayPayload>(&action.payload)) {
        value["ms"] = delay->ms;
    }
}

void from_json(const json& value, Action& action) {
    action.type = parse_action_type(value.value("type", "delay"));
    action.repeat_count = value.value("repeat_count", 1u);
    action.delay_after = value.value("delay_after", TimingRange{});

    switch (action.type) {
    case ActionType::MouseMove:
        action.payload = MouseMovePayload{value.value("x", 0), value.value("y", 0),
                                          parse_coordinate(value.value("coordinate", "absolute"))};
        break;
    case ActionType::MouseButton:
        action.payload = MouseButtonPayload{
            parse_mouse_button(value.value("button", "left")),
            parse_button_action(value.value("action", "click")),
            value.value("hold_ms", 0u)};
        break;
    case ActionType::MouseWheel:
        action.payload = MouseWheelPayload{static_cast<std::int32_t>(value.value("delta", 120))};
        break;
    case ActionType::Key:
        action.payload = KeyPayload{static_cast<std::uint16_t>(value.value("virtual_key", 0)),
                                    parse_key_action(value.value("action", "tap")),
                                    value.value("modifiers", std::vector<std::uint16_t>{}),
                                    value.value("scan_code", false), value.value("extended", false)};
        break;
    case ActionType::Text:
        action.payload = TextPayload{value.value("text", std::string{})};
        break;
    case ActionType::ClipboardPaste:
        action.payload = TextPayload{value.value("text", std::string{})};
        break;
    case ActionType::Delay:
        action.payload = DelayPayload{value.value("ms", 0u)};
        break;
    }
}

void to_json(json& value, const RunPolicy& policy) {
    value = json{{"mode", run_mode_name(policy.mode)},
                 {"count", policy.count},
                 {"loop_delay", policy.loop_delay}};
}

void from_json(const json& value, RunPolicy& policy) {
    policy.mode = parse_run_mode(value.value("mode", "once"));
    policy.count = value.value("count", 1ull);
    policy.loop_delay = value.value("loop_delay", TimingRange{});
}

void to_json(json& value, const Profile& profile) {
    value = json{{"id", profile.id},
                 {"name", profile.name},
                 {"run_policy", profile.run_policy},
                 {"actions", profile.actions}};
}

void from_json(const json& value, Profile& profile) {
    profile.id = value.value("id", std::string{"profile"});
    profile.name = value.value("name", profile.id);
    profile.run_policy = value.value("run_policy", RunPolicy{});
    profile.actions = value.value("actions", std::vector<Action>{});
}

void to_json(json& value, const GlobalHotkeys& hotkeys) {
    value = json{{"start_stop", hotkeys.start_stop},
                 {"pause_resume", hotkeys.pause_resume},
                 {"panic_stop", hotkeys.panic_stop}};
}

void from_json(const json& value, GlobalHotkeys& hotkeys) {
    hotkeys.start_stop = value.value("start_stop", Hotkey{});
    hotkeys.pause_resume = value.value("pause_resume", Hotkey{});
    hotkeys.panic_stop = value.value("panic_stop", Hotkey{});
}

void to_json(json& value, const AppConfig& config) {
    value = json{{"schema_version", config.schema_version},
                 {"active_profile", config.active_profile},
                 {"global_hotkeys", config.global_hotkeys},
                 {"start_with_windows", config.start_with_windows},
                 {"minimize_to_tray", config.minimize_to_tray},
                 {"profiles", config.profiles}};
}

void from_json(const json& value, AppConfig& config) {
    config.schema_version = value.value("schema_version", 1);
    config.active_profile = value.value("active_profile", std::string{"default"});
    config.global_hotkeys = value.value("global_hotkeys", GlobalHotkeys{});
    config.start_with_windows = value.value("start_with_windows", false);
    config.minimize_to_tray = value.value("minimize_to_tray", true);
    config.profiles = value.value("profiles", std::vector<Profile>{});
}

} // namespace autoclicker
