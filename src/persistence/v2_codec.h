#pragma once

#include "core/v2_model.h"

#include <nlohmann/json.hpp>

namespace autoclicker::v2 {

using json = nlohmann::json;

void to_json(json& value, const NodePayload& payload);
void from_json(const json& value, NodePayload& payload);
void to_json(json& value, const ActionNode& node);
void from_json(const json& value, ActionNode& node);
void to_json(json& value, const ActionGraph& graph);
void from_json(const json& value, ActionGraph& graph);
void to_json(json& value, const TriggerFilter& filter);
void from_json(const json& value, TriggerFilter& filter);
void to_json(json& value, const TriggerSpec& trigger);
void from_json(const json& value, TriggerSpec& trigger);
void to_json(json& value, const ScheduleSpec& schedule);
void from_json(const json& value, ScheduleSpec& schedule);
void to_json(json& value, const TargetSelector& target);
void from_json(const json& value, TargetSelector& target);
void to_json(json& value, const ProfileV2& profile);
void from_json(const json& value, ProfileV2& profile);
void to_json(json& value, const ConfigV2& config);
void from_json(const json& value, ConfigV2& config);
void to_json(json& value, const ConfigV2::FeatureSetting& setting);
void from_json(const json& value, ConfigV2::FeatureSetting& setting);

} // namespace autoclicker::v2
