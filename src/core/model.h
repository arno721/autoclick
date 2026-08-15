#pragma once

#include <cstdint>
#include <string>
#include <variant>
#include <vector>

namespace autoclicker {

enum class MouseButton { Left, Middle, Right, X1, X2 };
enum class MouseButtonAction { Down, Up, Click };
enum class KeyActionKind { Down, Up, Tap };
enum class ActionType { MouseMove, MouseButton, MouseWheel, Key, Text, Delay, ClipboardPaste };
enum class CoordinateMode { Absolute, Relative };
enum class RunMode { Once, Count, Infinite };
enum class EngineState { Idle, Running, Paused, Stopping, Error };

enum HotkeyModifier : std::uint32_t {
    HotkeyNone = 0,
    HotkeyCtrl = 1u << 0,
    HotkeyAlt = 1u << 1,
    HotkeyShift = 1u << 2,
    HotkeyWin = 1u << 3,
};

struct Hotkey {
    std::uint32_t modifiers{HotkeyNone};
    std::uint16_t virtual_key{0};
    bool operator==(const Hotkey&) const = default;
};

struct TimingRange {
    std::uint32_t min_ms{0};
    std::uint32_t max_ms{0};
    bool operator==(const TimingRange&) const = default;
};

struct MouseMovePayload {
    std::int32_t x{0};
    std::int32_t y{0};
    CoordinateMode coordinate{CoordinateMode::Absolute};
    bool operator==(const MouseMovePayload&) const = default;
};

struct MouseButtonPayload {
    MouseButton button{MouseButton::Left};
    MouseButtonAction action{MouseButtonAction::Click};
    std::uint32_t hold_ms{0};
    bool operator==(const MouseButtonPayload&) const = default;
};

struct MouseWheelPayload {
    std::int32_t delta{120};
    bool operator==(const MouseWheelPayload&) const = default;
};

struct KeyPayload {
    std::uint16_t virtual_key{0};
    KeyActionKind action{KeyActionKind::Tap};
    std::vector<std::uint16_t> modifiers;
    bool scan_code{false};
    bool extended{false};
    bool operator==(const KeyPayload&) const = default;
};

struct TextPayload {
    std::string utf8;
    bool operator==(const TextPayload&) const = default;
};

struct DelayPayload {
    std::uint32_t ms{0};
    bool operator==(const DelayPayload&) const = default;
};

using ActionPayload = std::variant<MouseMovePayload, MouseButtonPayload, MouseWheelPayload,
                                   KeyPayload, TextPayload, DelayPayload>;

struct Action {
    ActionType type{ActionType::Delay};
    ActionPayload payload{DelayPayload{100}};
    std::uint32_t repeat_count{1};
    TimingRange delay_after;
    bool operator==(const Action&) const = default;
};

struct RunPolicy {
    RunMode mode{RunMode::Once};
    std::uint64_t count{1};
    TimingRange loop_delay;
    bool operator==(const RunPolicy&) const = default;
};

struct Profile {
    std::string id;
    std::string name;
    RunPolicy run_policy;
    std::vector<Action> actions;
    bool operator==(const Profile&) const = default;
};

struct GlobalHotkeys {
    Hotkey start_stop{HotkeyCtrl | HotkeyAlt, 0x75}; // F6
    Hotkey pause_resume{HotkeyCtrl | HotkeyAlt, 0x76}; // F7
    Hotkey panic_stop{HotkeyCtrl | HotkeyAlt, 0x77}; // F8
    bool operator==(const GlobalHotkeys&) const = default;
};

struct AppConfig {
    int schema_version{1};
    std::string active_profile{"default"};
    GlobalHotkeys global_hotkeys;
    bool start_with_windows{false};
    bool minimize_to_tray{true};
    std::vector<Profile> profiles;
    bool operator==(const AppConfig&) const = default;
};

struct EngineEvent {
    EngineState state{EngineState::Idle};
    std::uint64_t completed_runs{0};
    std::size_t action_index{0};
    std::string message;
};

inline Profile default_profile() {
    Profile profile;
    profile.id = "default";
    profile.name = "Default";
    profile.run_policy.mode = RunMode::Once;
    profile.actions.push_back(Action{ActionType::MouseButton, MouseButtonPayload{}, 1, {0, 0}});
    return profile;
}

inline AppConfig default_config() {
    AppConfig config;
    config.profiles.push_back(default_profile());
    return config;
}

} // namespace autoclicker
