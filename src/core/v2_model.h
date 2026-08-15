#pragma once

#include "core/model.h"

#include <cstdint>
#include <map>
#include <string>
#include <utility>
#include <vector>

namespace autoclicker::v2 {

using NodeId = std::uint64_t;
using RunId = std::uint64_t;
using VariableTable = std::map<std::string, std::string>;

enum class NodeType {
    Input,
    Delay,
    Group,
    Loop,
    Branch,
    Variable,
    WaitCondition,
    WindowOperation,
    Screenshot,
    Notification,
    Log,
};

enum class ErrorPolicy { Stop, Skip, Continue, Retry, Branch };
enum class TriggerType {
    Hotkey,
    MouseButton,
    ClipboardChanged,
    ActiveWindow,
    WindowCreated,
    WindowClosed,
    ProcessStarted,
    ProcessExited,
    CursorRegion,
    PixelChanged,
    SystemIdle,
    Schedule,
};

enum class HotkeyMode { Toggle, Hold, OneShot, DoubleTap, Sequence };
enum class ConcurrencyPolicy { Ignore, Queue, Restart, Parallel };
enum class ScheduleType { Once, Daily, Weekly, Interval };
enum class TargetMode { ActiveDesktop, Foreground, Attached, Client };
enum class WindowOperation { Activate, Restore, Minimize, Maximize, Move, Resize, AlwaysOnTop };
enum class ConditionType {
    Expression,
    PixelColor,
    PixelChanged,
    WindowText,
    WindowState,
    ImageMatch,
    ClipboardText,
    ForegroundWindow,
    TimeRange,
};

struct NodePayload {
    Action input_action{};
    std::string text;
    std::string variable;
    std::string expression;
    std::string condition;
    std::string operation;
    std::string path;
    std::int64_t integer{0};
    double number{0.0};
    bool flag{false};
    // Extensible parameters cover editor-only options (curves, anchors,
    // scan-code flags, template arguments and condition settings) without
    // breaking the v2 wire format.
    std::map<std::string, std::string> parameters;
    bool operator==(const NodePayload&) const = default;
};

struct ActionNode {
    NodeId id{0};
    NodeType type{NodeType::Input};
    NodePayload payload;
    TimingRange before_delay;
    TimingRange after_delay;
    ErrorPolicy error_policy{ErrorPolicy::Stop};
    std::uint32_t retry_count{0};
    std::uint32_t timeout_ms{0};
    std::uint32_t retry_backoff_ms{0};
    std::string label;
    std::vector<ActionNode> children;
    std::vector<ActionNode> else_children;
    bool operator==(const ActionNode&) const = default;
};

struct ActionGraph {
    NodeId next_id{1};
    std::vector<ActionNode> root;
    bool operator==(const ActionGraph&) const = default;
};

struct TriggerFilter {
    std::string value;
    std::string secondary_value;
    std::int32_t x{0};
    std::int32_t y{0};
    std::int32_t width{0};
    std::int32_t height{0};
    bool operator==(const TriggerFilter&) const = default;
};

struct TriggerSpec {
    std::string id;
    TriggerType type{TriggerType::Hotkey};
    TriggerFilter filter;
    Hotkey hotkey;
    HotkeyMode hotkey_mode{HotkeyMode::Toggle};
    std::uint32_t debounce_ms{0};
    std::uint32_t cooldown_ms{0};
    ConcurrencyPolicy concurrency{ConcurrencyPolicy::Ignore};
    std::vector<std::string> sequence;
    std::string profile_id;
    bool enabled{true};
    bool operator==(const TriggerSpec&) const = default;
};

struct ScheduleSpec {
    std::string id;
    std::string profile_id;
    ScheduleType type{ScheduleType::Once};
    std::string local_time;
    std::uint32_t weekday_mask{0};
    std::uint32_t interval_ms{0};
    std::string start_date;
    std::string end_date;
    std::vector<std::string> excluded_dates;
    std::uint32_t countdown_ms{0};
    std::string timezone;
    bool enabled{true};
    bool operator==(const ScheduleSpec&) const = default;
};

struct TargetSelector {
    TargetMode mode{TargetMode::ActiveDesktop};
    std::string title_pattern;
    std::string class_pattern;
    std::string process_pattern;
    std::uint64_t window_handle{0};
    std::int32_t screen_index{-1};
    std::string route{"foreground"};
    bool reacquire{true};
    bool activate{false};
    bool dry_run{false};
    bool operator==(const TargetSelector&) const = default;
};

struct RunOptions {
    bool simulation{false};
    bool capture_failures{true};
    std::uint32_t default_timeout_ms{0};
    std::uint32_t max_parallel_runs{1};
    std::uint64_t random_seed{0};
};

struct SimulationOptions {
    bool emit_events{true};
    bool apply_variables{true};
};

struct ProfileV2 {
    std::string id;
    std::string name;
    std::vector<std::string> tags;
    std::string parent_id;
    ActionGraph graph;
    std::vector<TriggerSpec> triggers;
    std::vector<ScheduleSpec> schedules;
    TargetSelector target;
    VariableTable variables;
    RunPolicy run_policy;
    bool environment_variant{false};
    bool enabled{true};
    std::map<std::string, std::string> extensions;
    bool operator==(const ProfileV2&) const = default;
};

struct ConfigV2 {
    int schema_version{2};
    std::string active_profile{"default"};
    GlobalHotkeys global_hotkeys;
    bool start_with_windows{false};
    bool minimize_to_tray{true};
    std::vector<ProfileV2> profiles;
    std::map<std::string, std::string> extensions;
    struct FeatureSetting {
        bool enabled{true};
        std::map<std::string, std::string> settings;
        bool operator==(const FeatureSetting&) const = default;
    };
    std::map<std::string, FeatureSetting> features;
    std::map<std::string, std::string> ui_settings;
    std::string backup_directory;
    bool operator==(const ConfigV2&) const = default;
};

struct TriggerEvent {
    TriggerType type{TriggerType::Hotkey};
    std::string key;
    std::string value;
    std::uint64_t timestamp_ms{0};
};

struct RunEvent {
    RunId run_id{0};
    NodeId node_id{0};
    EngineState state{EngineState::Idle};
    std::string message;
    std::uint64_t timestamp_ms{0};
};

inline ActionNode make_input_node(NodeId id, Action action) {
    ActionNode node;
    node.id = id;
    node.type = NodeType::Input;
    node.payload.input_action = std::move(action);
    return node;
}

inline ProfileV2 migrate_profile(const Profile& legacy) {
    ProfileV2 profile;
    profile.id = legacy.id;
    profile.name = legacy.name;
    profile.run_policy = legacy.run_policy;
    NodeId next = 1;
    for (const auto& action : legacy.actions) {
        profile.graph.root.push_back(make_input_node(next++, action));
    }
    profile.graph.next_id = next;
    return profile;
}

inline ConfigV2 migrate_config(const AppConfig& legacy) {
    ConfigV2 config;
    config.active_profile = legacy.active_profile;
    config.global_hotkeys = legacy.global_hotkeys;
    config.start_with_windows = legacy.start_with_windows;
    config.minimize_to_tray = legacy.minimize_to_tray;
    for (const auto& profile : legacy.profiles) config.profiles.push_back(migrate_profile(profile));
    return config;
}

} // namespace autoclicker::v2
