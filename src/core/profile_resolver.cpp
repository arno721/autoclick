#include "core/profile_resolver.h"

#include <algorithm>
#include <set>
#include <utility>

namespace autoclicker::v2 {
namespace {

Result<ProfileV2> resolve(const ConfigV2& config, const ProfileV2& profile, std::set<std::string>& seen) {
    if (profile.parent_id.empty()) return Result<ProfileV2>::success(profile);
    if (!seen.insert(profile.id).second) return Result<ProfileV2>::failure("profile inheritance cycle");
    const auto parent = std::find_if(config.profiles.begin(), config.profiles.end(),
                                     [&](const ProfileV2& item) { return item.id == profile.parent_id; });
    if (parent == config.profiles.end()) return Result<ProfileV2>::failure("parent profile not found: " + profile.parent_id);
    const auto inherited = resolve(config, *parent, seen);
    if (!inherited) return inherited;
    auto result = inherited.value();
    result.id = profile.id;
    result.name = profile.name;
    result.parent_id = profile.parent_id;
    if (!profile.graph.root.empty()) result.graph = profile.graph;
    if (!profile.triggers.empty()) result.triggers = profile.triggers;
    if (!profile.schedules.empty()) result.schedules = profile.schedules;
    if (!profile.tags.empty()) result.tags.insert(result.tags.end(), profile.tags.begin(), profile.tags.end());
    for (const auto& [key, value] : profile.variables) result.variables[key] = value;
    result.target = profile.target;
    result.run_policy = profile.run_policy;
    result.environment_variant = profile.environment_variant;
    result.enabled = profile.enabled;
    for (const auto& [key, value] : profile.extensions) result.extensions[key] = value;
    return Result<ProfileV2>::success(std::move(result));
}

} // namespace

Result<ProfileV2> resolve_profile(const ConfigV2& config, const std::string& id) {
    const auto found = std::find_if(config.profiles.begin(), config.profiles.end(),
                                    [&](const ProfileV2& item) { return item.id == id; });
    if (found == config.profiles.end()) return Result<ProfileV2>::failure("profile not found: " + id);
    std::set<std::string> seen;
    return resolve(config, *found, seen);
}

} // namespace autoclicker::v2
