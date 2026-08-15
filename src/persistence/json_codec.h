#pragma once

#include "core/model.h"

#include <nlohmann/json.hpp>

namespace autoclicker {

using json = nlohmann::json;

void to_json(json& value, const Hotkey& hotkey);
void from_json(const json& value, Hotkey& hotkey);
void to_json(json& value, const TimingRange& range);
void from_json(const json& value, TimingRange& range);
void to_json(json& value, const Action& action);
void from_json(const json& value, Action& action);
void to_json(json& value, const RunPolicy& policy);
void from_json(const json& value, RunPolicy& policy);
void to_json(json& value, const Profile& profile);
void from_json(const json& value, Profile& profile);
void to_json(json& value, const GlobalHotkeys& hotkeys);
void from_json(const json& value, GlobalHotkeys& hotkeys);
void to_json(json& value, const AppConfig& config);
void from_json(const json& value, AppConfig& config);

} // namespace autoclicker

