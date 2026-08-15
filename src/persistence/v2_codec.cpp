#include "persistence/v2_codec.h"

#include "persistence/json_codec.h"

#include <algorithm>
#include <string>
#include <set>
#include <utility>
#include <vector>

namespace autoclicker::v2 {
namespace {

template <typename Enum>
Enum enum_or(const json& value, const char* key, Enum fallback,
             const std::vector<std::pair<std::string, Enum>>& values) {
    const auto text = value.value(key, std::string{});
    const auto found = std::find_if(values.begin(), values.end(),
                                    [&](const auto& item) { return item.first == text; });
    return found == values.end() ? fallback : found->second;
}

template <typename Enum>
std::string enum_name(Enum value, const std::vector<std::pair<std::string, Enum>>& values) {
    const auto found = std::find_if(values.begin(), values.end(),
                                    [&](const auto& item) { return item.second == value; });
    return found == values.end() ? std::string{} : found->first;
}

const auto node_types = std::vector<std::pair<std::string, NodeType>>{
    {"input", NodeType::Input}, {"delay", NodeType::Delay}, {"group", NodeType::Group},
    {"loop", NodeType::Loop}, {"branch", NodeType::Branch}, {"variable", NodeType::Variable},
    {"wait_condition", NodeType::WaitCondition}, {"window_operation", NodeType::WindowOperation},
    {"screenshot", NodeType::Screenshot}, {"notification", NodeType::Notification},
    {"log", NodeType::Log},
};
const auto error_policies = std::vector<std::pair<std::string, ErrorPolicy>>{
    {"stop", ErrorPolicy::Stop}, {"skip", ErrorPolicy::Skip}, {"continue", ErrorPolicy::Continue},
    {"retry", ErrorPolicy::Retry}, {"branch", ErrorPolicy::Branch},
};
const auto trigger_types = std::vector<std::pair<std::string, TriggerType>>{
    {"hotkey", TriggerType::Hotkey}, {"mouse_button", TriggerType::MouseButton},
    {"clipboard_changed", TriggerType::ClipboardChanged}, {"active_window", TriggerType::ActiveWindow},
    {"window_created", TriggerType::WindowCreated}, {"window_closed", TriggerType::WindowClosed},
    {"process_started", TriggerType::ProcessStarted}, {"process_exited", TriggerType::ProcessExited},
    {"cursor_region", TriggerType::CursorRegion}, {"pixel_changed", TriggerType::PixelChanged},
    {"system_idle", TriggerType::SystemIdle}, {"schedule", TriggerType::Schedule},
};
const auto hotkey_modes = std::vector<std::pair<std::string, HotkeyMode>>{
    {"toggle", HotkeyMode::Toggle}, {"hold", HotkeyMode::Hold}, {"one_shot", HotkeyMode::OneShot},
    {"double_tap", HotkeyMode::DoubleTap}, {"sequence", HotkeyMode::Sequence},
};
const auto concurrency_policies = std::vector<std::pair<std::string, ConcurrencyPolicy>>{
    {"ignore", ConcurrencyPolicy::Ignore}, {"queue", ConcurrencyPolicy::Queue},
    {"restart", ConcurrencyPolicy::Restart}, {"parallel", ConcurrencyPolicy::Parallel},
};
const auto schedule_types = std::vector<std::pair<std::string, ScheduleType>>{
    {"once", ScheduleType::Once}, {"daily", ScheduleType::Daily},
    {"weekly", ScheduleType::Weekly}, {"interval", ScheduleType::Interval},
};
const auto target_modes = std::vector<std::pair<std::string, TargetMode>>{
    {"active_desktop", TargetMode::ActiveDesktop}, {"foreground", TargetMode::Foreground},
    {"attached", TargetMode::Attached}, {"client", TargetMode::Client},
};

void node_payload_to_json(json& value, const NodePayload& payload) {
    value = json{{"input_action", payload.input_action}, {"text", payload.text},
                 {"variable", payload.variable}, {"expression", payload.expression},
                 {"condition", payload.condition}, {"operation", payload.operation},
                  {"path", payload.path}, {"integer", payload.integer}, {"number", payload.number},
                  {"flag", payload.flag}, {"parameters", payload.parameters}};
}

void node_payload_from_json(const json& value, NodePayload& payload) {
    payload.input_action = value.value("input_action", Action{});
    payload.text = value.value("text", std::string{});
    payload.variable = value.value("variable", std::string{});
    payload.expression = value.value("expression", std::string{});
    payload.condition = value.value("condition", std::string{});
    payload.operation = value.value("operation", std::string{});
    payload.path = value.value("path", std::string{});
    payload.integer = value.value("integer", 0LL);
    payload.number = value.value("number", 0.0);
    payload.flag = value.value("flag", false);
    payload.parameters = value.value("parameters", std::map<std::string, std::string>{});
}

} // namespace

void to_json(json& value, const NodePayload& payload) {
    node_payload_to_json(value, payload);
}

void from_json(const json& value, NodePayload& payload) {
    node_payload_from_json(value, payload);
}

void to_json(json& value, const ActionNode& node) {
    value = json{{"id", node.id}, {"type", enum_name(node.type, node_types)},
                 {"payload", node.payload}, {"before_delay", node.before_delay},
                 {"after_delay", node.after_delay}, {"error_policy", enum_name(node.error_policy, error_policies)},
                  {"retry_count", node.retry_count}, {"timeout_ms", node.timeout_ms},
                  {"retry_backoff_ms", node.retry_backoff_ms}, {"label", node.label},
                  {"children", node.children},
                 {"else_children", node.else_children}};
}

void from_json(const json& value, ActionNode& node) {
    node.id = value.value("id", 0ULL);
    node.type = enum_or(value, "type", NodeType::Input, node_types);
    node.payload = value.value("payload", NodePayload{});
    node.before_delay = value.value("before_delay", TimingRange{});
    node.after_delay = value.value("after_delay", TimingRange{});
    node.error_policy = enum_or(value, "error_policy", ErrorPolicy::Stop, error_policies);
    node.retry_count = value.value("retry_count", 0u);
    node.timeout_ms = value.value("timeout_ms", 0u);
    node.retry_backoff_ms = value.value("retry_backoff_ms", 0u);
    node.label = value.value("label", std::string{});
    node.children = value.value("children", std::vector<ActionNode>{});
    node.else_children = value.value("else_children", std::vector<ActionNode>{});
}

void to_json(json& value, const ActionGraph& graph) {
    value = json{{"next_id", graph.next_id}, {"root", graph.root}};
}

void from_json(const json& value, ActionGraph& graph) {
    graph.next_id = value.value("next_id", 1ULL);
    graph.root = value.value("root", std::vector<ActionNode>{});
}

void to_json(json& value, const TriggerFilter& filter) {
    value = json{{"value", filter.value}, {"secondary_value", filter.secondary_value},
                 {"x", filter.x}, {"y", filter.y}, {"width", filter.width}, {"height", filter.height}};
}

void from_json(const json& value, TriggerFilter& filter) {
    filter.value = value.value("value", std::string{});
    filter.secondary_value = value.value("secondary_value", std::string{});
    filter.x = value.value("x", 0);
    filter.y = value.value("y", 0);
    filter.width = value.value("width", 0);
    filter.height = value.value("height", 0);
}

void to_json(json& value, const TriggerSpec& trigger) {
    value = json{{"id", trigger.id}, {"type", enum_name(trigger.type, trigger_types)},
                 {"filter", trigger.filter}, {"hotkey", trigger.hotkey},
                 {"hotkey_mode", enum_name(trigger.hotkey_mode, hotkey_modes)},
                  {"debounce_ms", trigger.debounce_ms}, {"cooldown_ms", trigger.cooldown_ms},
                  {"concurrency", enum_name(trigger.concurrency, concurrency_policies)},
                  {"sequence", trigger.sequence}, {"profile_id", trigger.profile_id},
                  {"enabled", trigger.enabled}};
}

void from_json(const json& value, TriggerSpec& trigger) {
    trigger.id = value.value("id", std::string{});
    trigger.type = enum_or(value, "type", TriggerType::Hotkey, trigger_types);
    trigger.filter = value.value("filter", TriggerFilter{});
    trigger.hotkey = value.value("hotkey", Hotkey{});
    trigger.hotkey_mode = enum_or(value, "hotkey_mode", HotkeyMode::Toggle, hotkey_modes);
    trigger.debounce_ms = value.value("debounce_ms", 0u);
    trigger.cooldown_ms = value.value("cooldown_ms", 0u);
    trigger.concurrency = enum_or(value, "concurrency", ConcurrencyPolicy::Ignore, concurrency_policies);
    trigger.sequence = value.value("sequence", std::vector<std::string>{});
    trigger.profile_id = value.value("profile_id", std::string{});
    trigger.enabled = value.value("enabled", true);
}

void to_json(json& value, const ScheduleSpec& schedule) {
    value = json{{"id", schedule.id}, {"profile_id", schedule.profile_id},
                 {"type", enum_name(schedule.type, schedule_types)},
                 {"local_time", schedule.local_time}, {"weekday_mask", schedule.weekday_mask},
                  {"interval_ms", schedule.interval_ms}, {"start_date", schedule.start_date},
                  {"end_date", schedule.end_date}, {"excluded_dates", schedule.excluded_dates},
                  {"countdown_ms", schedule.countdown_ms}, {"timezone", schedule.timezone},
                  {"enabled", schedule.enabled}};
}

void from_json(const json& value, ScheduleSpec& schedule) {
    schedule.id = value.value("id", std::string{});
    schedule.profile_id = value.value("profile_id", std::string{});
    schedule.type = enum_or(value, "type", ScheduleType::Once, schedule_types);
    schedule.local_time = value.value("local_time", std::string{});
    schedule.weekday_mask = value.value("weekday_mask", 0u);
    schedule.interval_ms = value.value("interval_ms", 0u);
    schedule.start_date = value.value("start_date", std::string{});
    schedule.end_date = value.value("end_date", std::string{});
    schedule.excluded_dates = value.value("excluded_dates", std::vector<std::string>{});
    schedule.countdown_ms = value.value("countdown_ms", 0u);
    schedule.timezone = value.value("timezone", std::string{});
    schedule.enabled = value.value("enabled", true);
}

void to_json(json& value, const TargetSelector& target) {
    value = json{{"mode", enum_name(target.mode, target_modes)}, {"title_pattern", target.title_pattern},
                 {"class_pattern", target.class_pattern}, {"process_pattern", target.process_pattern},
                 {"window_handle", target.window_handle}, {"screen_index", target.screen_index},
                 {"route", target.route}, {"reacquire", target.reacquire},
                 {"activate", target.activate}, {"dry_run", target.dry_run}};
}

void from_json(const json& value, TargetSelector& target) {
    target.mode = enum_or(value, "mode", TargetMode::ActiveDesktop, target_modes);
    target.title_pattern = value.value("title_pattern", std::string{});
    target.class_pattern = value.value("class_pattern", std::string{});
    target.process_pattern = value.value("process_pattern", std::string{});
    target.window_handle = value.value("window_handle", 0ULL);
    target.screen_index = value.value("screen_index", -1);
    target.route = value.value("route", std::string{"foreground"});
    target.reacquire = value.value("reacquire", true);
    target.activate = value.value("activate", false);
    target.dry_run = value.value("dry_run", false);
}

void to_json(json& value, const ProfileV2& profile) {
    value = json{{"id", profile.id}, {"name", profile.name}, {"tags", profile.tags},
                 {"parent_id", profile.parent_id}, {"graph", profile.graph},
                 {"triggers", profile.triggers}, {"schedules", profile.schedules},
                 {"target", profile.target}, {"variables", profile.variables},
                 {"run_policy", profile.run_policy}, {"environment_variant", profile.environment_variant},
                 {"enabled", profile.enabled}, {"extensions", profile.extensions}};
}

void from_json(const json& value, ProfileV2& profile) {
    profile.id = value.value("id", std::string{});
    profile.name = value.value("name", profile.id);
    profile.tags = value.value("tags", std::vector<std::string>{});
    profile.parent_id = value.value("parent_id", std::string{});
    profile.graph = value.value("graph", ActionGraph{});
    profile.triggers = value.value("triggers", std::vector<TriggerSpec>{});
    profile.schedules = value.value("schedules", std::vector<ScheduleSpec>{});
    profile.target = value.value("target", TargetSelector{});
    profile.variables = value.value("variables", VariableTable{});
    profile.run_policy = value.value("run_policy", RunPolicy{});
    profile.environment_variant = value.value("environment_variant", false);
    profile.enabled = value.value("enabled", true);
    profile.extensions = value.value("extensions", std::map<std::string, std::string>{});
    const std::set<std::string> known = {"id", "name", "tags", "parent_id", "graph", "triggers",
                                         "schedules", "target", "variables", "run_policy",
                                         "environment_variant", "enabled", "extensions"};
    for (const auto& [key, item] : value.items()) {
        if (!known.contains(key)) profile.extensions[key] = item.dump();
    }
}

void to_json(json& value, const ConfigV2::FeatureSetting& setting) {
    value = json{{"enabled", setting.enabled}, {"settings", setting.settings}};
}

void from_json(const json& value, ConfigV2::FeatureSetting& setting) {
    setting.enabled = value.value("enabled", true);
    setting.settings = value.value("settings", std::map<std::string, std::string>{});
}

void to_json(json& value, const ConfigV2& config) {
    value = json{{"schema_version", 2}, {"active_profile", config.active_profile},
                 {"global_hotkeys", config.global_hotkeys}, {"start_with_windows", config.start_with_windows},
                 {"minimize_to_tray", config.minimize_to_tray}, {"profiles", config.profiles},
                 {"extensions", config.extensions}, {"features", config.features},
                 {"ui_settings", config.ui_settings}, {"backup_directory", config.backup_directory}};
}

void from_json(const json& value, ConfigV2& config) {
    config.schema_version = value.value("schema_version", 2);
    config.active_profile = value.value("active_profile", std::string{"default"});
    config.global_hotkeys = value.value("global_hotkeys", GlobalHotkeys{});
    config.start_with_windows = value.value("start_with_windows", false);
    config.minimize_to_tray = value.value("minimize_to_tray", true);
    config.profiles = value.value("profiles", std::vector<ProfileV2>{});
    config.extensions = value.value("extensions", std::map<std::string, std::string>{});
    config.features = value.value("features", std::map<std::string, ConfigV2::FeatureSetting>{});
    config.ui_settings = value.value("ui_settings", std::map<std::string, std::string>{});
    config.backup_directory = value.value("backup_directory", std::string{});
    const std::set<std::string> known = {"schema_version", "active_profile", "global_hotkeys",
                                         "start_with_windows", "minimize_to_tray", "profiles",
                                         "extensions", "features", "ui_settings", "backup_directory"};
    for (const auto& [key, item] : value.items()) {
        if (!known.contains(key)) config.extensions[key] = item.dump();
    }
}

} // namespace autoclicker::v2
