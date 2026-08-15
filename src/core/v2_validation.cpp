#include "core/v2_validation.h"

#include <algorithm>
#include <set>

namespace autoclicker::v2 {
namespace {

void add(std::vector<ValidationIssue>& issues, std::string path, std::string message) {
    issues.push_back({std::move(path), std::move(message)});
}

void validate_nodes(const std::vector<ActionNode>& nodes, const std::string& prefix,
                   std::set<NodeId>& ids, std::vector<ValidationIssue>& issues) {
    for (std::size_t index = 0; index < nodes.size(); ++index) {
        const auto& node = nodes[index];
        const auto path = prefix + "[" + std::to_string(index) + "]";
        if (node.id == 0) add(issues, path + ".id", "node id is required");
        if (!ids.insert(node.id).second) add(issues, path + ".id", "node id must be unique");
        if (node.before_delay.min_ms > node.before_delay.max_ms ||
            node.after_delay.min_ms > node.after_delay.max_ms) {
            add(issues, path + ".delay", "minimum delay exceeds maximum delay");
        }
        if (node.type == NodeType::Loop && node.payload.integer == 0 && !node.payload.flag) {
            add(issues, path + ".payload", "loop count must be positive or infinite");
        }
        if (node.type == NodeType::Variable && node.payload.variable.empty()) {
            add(issues, path + ".payload.variable", "variable name is required");
        }
        validate_nodes(node.children, path + ".children", ids, issues);
        validate_nodes(node.else_children, path + ".else_children", ids, issues);
    }
}

} // namespace

std::vector<ValidationIssue> validate(const ActionGraph& graph) {
    std::vector<ValidationIssue> issues;
    std::set<NodeId> ids;
    validate_nodes(graph.root, "root", ids, issues);
    return issues;
}

std::vector<ValidationIssue> validate(const ProfileV2& profile) {
    std::vector<ValidationIssue> issues;
    if (profile.id.empty()) add(issues, "id", "profile id is required");
    if (profile.name.empty()) add(issues, "name", "profile name is required");
    if (profile.graph.root.empty()) add(issues, "graph.root", "graph must contain at least one node");
    if (profile.run_policy.mode == RunMode::Count && profile.run_policy.count == 0) {
        add(issues, "run_policy.count", "run count must be positive");
    }
    auto graph_issues = validate(profile.graph);
    for (auto& issue : graph_issues) {
        issue.path = "graph." + issue.path;
        issues.push_back(std::move(issue));
    }
    return issues;
}

std::vector<ValidationIssue> validate(const ConfigV2& config) {
    std::vector<ValidationIssue> issues;
    if (config.schema_version != 2) add(issues, "schema_version", "schema version must be 2");
    if (config.profiles.empty()) add(issues, "profiles", "at least one profile is required");
    std::set<std::string> profile_ids;
    std::set<std::uint64_t> hotkeys;
    const auto hotkey_key = [](const Hotkey& hotkey) {
        return (static_cast<std::uint64_t>(hotkey.modifiers) << 16) | hotkey.virtual_key;
    };
    hotkeys.insert(hotkey_key(config.global_hotkeys.start_stop));
    hotkeys.insert(hotkey_key(config.global_hotkeys.pause_resume));
    hotkeys.insert(hotkey_key(config.global_hotkeys.panic_stop));
    for (std::size_t index = 0; index < config.profiles.size(); ++index) {
        const auto& profile = config.profiles[index];
        if (!profile_ids.insert(profile.id).second) {
            add(issues, "profiles[" + std::to_string(index) + "].id", "profile id must be unique");
        }
        auto profile_issues = validate(profile);
        for (auto& issue : profile_issues) {
            issue.path = "profiles[" + std::to_string(index) + "]." + issue.path;
            issues.push_back(std::move(issue));
        }
        for (const auto& trigger : profile.triggers) {
            if (trigger.type == TriggerType::Hotkey) {
                const auto key = hotkey_key(trigger.hotkey);
                if (!hotkeys.insert(key).second) add(issues, "profiles[" + std::to_string(index) + "].triggers",
                                                      "hotkey conflicts with another trigger");
            }
        }
        if (!profile.parent_id.empty() && profile.parent_id == profile.id) {
            add(issues, "profiles[" + std::to_string(index) + "].parent_id", "profile cannot inherit itself");
        }
    }
    for (std::size_t index = 0; index < config.profiles.size(); ++index) {
        const auto& profile = config.profiles[index];
        if (!profile.parent_id.empty() && profile_ids.find(profile.parent_id) == profile_ids.end()) {
            add(issues, "profiles[" + std::to_string(index) + "].parent_id", "parent profile was not found");
        }
    }
    if (std::none_of(config.profiles.begin(), config.profiles.end(),
                     [&](const ProfileV2& profile) { return profile.id == config.active_profile; })) {
        add(issues, "active_profile", "active profile was not found");
    }
    return issues;
}

} // namespace autoclicker::v2
