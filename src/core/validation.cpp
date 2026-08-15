#include "core/validation.h"

#include <algorithm>
#include <sstream>

namespace autoclicker {
namespace {

void add(std::vector<ValidationIssue>& issues, std::string path, std::string message) {
    issues.push_back({std::move(path), std::move(message)});
}

bool valid_hotkey(const Hotkey& hotkey) {
    return hotkey.virtual_key != 0;
}

std::string action_path(std::size_t index) {
    std::ostringstream out;
    out << "actions[" << index << "]";
    return out.str();
}

} // namespace

std::vector<ValidationIssue> validate(const Profile& profile) {
    std::vector<ValidationIssue> issues;
    if (profile.id.empty()) {
        add(issues, "id", "profile id is required");
    }
    if (profile.name.empty()) {
        add(issues, "name", "profile name is required");
    }
    if (profile.actions.empty()) {
        add(issues, "actions", "at least one action is required");
    }
    if (profile.run_policy.mode == RunMode::Count && profile.run_policy.count == 0) {
        add(issues, "run_policy.count", "count must be greater than zero");
    }
    if (profile.run_policy.loop_delay.min_ms > profile.run_policy.loop_delay.max_ms) {
        add(issues, "run_policy.loop_delay", "minimum delay exceeds maximum delay");
    }

    for (std::size_t i = 0; i < profile.actions.size(); ++i) {
        const auto& action = profile.actions[i];
        const auto path = action_path(i);
        if (action.repeat_count == 0) {
            add(issues, path + ".repeat_count", "repeat count must be greater than zero");
        }
        if (action.delay_after.min_ms > action.delay_after.max_ms) {
            add(issues, path + ".delay_after", "minimum delay exceeds maximum delay");
        }
        if (action.type == ActionType::MouseMove) {
            if (!std::holds_alternative<MouseMovePayload>(action.payload)) {
                add(issues, path, "payload type does not match action type");
            }
        } else if (action.type == ActionType::MouseButton) {
            if (!std::holds_alternative<MouseButtonPayload>(action.payload)) {
                add(issues, path, "payload type does not match action type");
            }
        } else if (action.type == ActionType::MouseWheel) {
            if (!std::holds_alternative<MouseWheelPayload>(action.payload)) {
                add(issues, path, "payload type does not match action type");
            } else if (std::get<MouseWheelPayload>(action.payload).delta == 0) {
                add(issues, path + ".delta", "wheel delta must not be zero");
            }
        } else if (action.type == ActionType::Key) {
            if (!std::holds_alternative<KeyPayload>(action.payload)) {
                add(issues, path, "payload type does not match action type");
            } else if (std::get<KeyPayload>(action.payload).virtual_key == 0) {
                add(issues, path + ".virtual_key", "virtual key is required");
            }
        } else if (action.type == ActionType::Text) {
            if (!std::holds_alternative<TextPayload>(action.payload)) {
                add(issues, path, "payload type does not match action type");
            } else if (std::get<TextPayload>(action.payload).utf8.empty()) {
                add(issues, path + ".text", "text must not be empty");
            }
        } else if (action.type == ActionType::Delay &&
                   !std::holds_alternative<DelayPayload>(action.payload)) {
            add(issues, path, "payload type does not match action type");
        }
    }
    return issues;
}

std::vector<ValidationIssue> validate(const AppConfig& config) {
    std::vector<ValidationIssue> issues;
    if (config.schema_version != 1) {
        add(issues, "schema_version", "unsupported schema version");
    }
    if (!valid_hotkey(config.global_hotkeys.start_stop)) {
        add(issues, "global_hotkeys.start_stop", "virtual key is required");
    }
    if (!valid_hotkey(config.global_hotkeys.pause_resume)) {
        add(issues, "global_hotkeys.pause_resume", "virtual key is required");
    }
    if (!valid_hotkey(config.global_hotkeys.panic_stop)) {
        add(issues, "global_hotkeys.panic_stop", "virtual key is required");
    }
    if (config.global_hotkeys.start_stop == config.global_hotkeys.pause_resume ||
        config.global_hotkeys.start_stop == config.global_hotkeys.panic_stop ||
        config.global_hotkeys.pause_resume == config.global_hotkeys.panic_stop) {
        add(issues, "global_hotkeys", "hotkeys must be distinct");
    }
    if (config.profiles.empty()) {
        add(issues, "profiles", "at least one profile is required");
    }

    std::vector<std::string> ids;
    for (std::size_t i = 0; i < config.profiles.size(); ++i) {
        auto profile_issues = validate(config.profiles[i]);
        for (auto& issue : profile_issues) {
            issue.path = "profiles[" + std::to_string(i) + "]." + issue.path;
            issues.push_back(std::move(issue));
        }
        if (std::find(ids.begin(), ids.end(), config.profiles[i].id) != ids.end()) {
            add(issues, "profiles[" + std::to_string(i) + "].id", "profile id must be unique");
        }
        ids.push_back(config.profiles[i].id);
    }

    const auto active = std::find_if(config.profiles.begin(), config.profiles.end(),
                                     [&](const Profile& p) { return p.id == config.active_profile; });
    if (active == config.profiles.end()) {
        add(issues, "active_profile", "active profile id was not found");
    }
    return issues;
}

} // namespace autoclicker

