#include "core/feature_registry.h"

#include <algorithm>

namespace autoclicker::v2 {

void FeatureRegistry::ensure(ConfigV2& config) {
    for (const auto& feature : kFeatureCatalog) {
        config.features.try_emplace(std::string(feature.id), ConfigV2::FeatureSetting{});
    }
}

Result<void> FeatureRegistry::set_enabled(ConfigV2& config, const std::string& id, bool enabled) {
    if (!contains(id)) return Result<void>::failure("unknown feature: " + id);
    config.features[id].enabled = enabled;
    return Result<void>::success();
}

Result<void> FeatureRegistry::set_setting(ConfigV2& config, const std::string& id,
                                          std::string key, std::string value) {
    if (!contains(id)) return Result<void>::failure("unknown feature: " + id);
    if (key.empty()) return Result<void>::failure("feature setting key is required");
    config.features[id].settings[std::move(key)] = std::move(value);
    return Result<void>::success();
}

Result<FeatureStatus> FeatureRegistry::get(const ConfigV2& config, const std::string& id) {
    const auto found = std::find_if(kFeatureCatalog.begin(), kFeatureCatalog.end(),
                                    [&](const FeatureInfo& item) { return item.id == id; });
    if (found == kFeatureCatalog.end()) return Result<FeatureStatus>::failure("unknown feature: " + id);
    const auto state = config.features.find(id);
    return Result<FeatureStatus>::success({std::string(found->id), std::string(found->name),
                                            std::string(found->category),
                                            state == config.features.end() ? true : state->second.enabled,
                                            state == config.features.end() ? std::map<std::string, std::string>{}
                                                                           : state->second.settings});
}

std::vector<FeatureStatus> FeatureRegistry::list(const ConfigV2& config) {
    std::vector<FeatureStatus> result;
    result.reserve(kFeatureCatalog.size());
    for (const auto& feature : kFeatureCatalog) {
        const auto value = get(config, std::string(feature.id));
        if (value) result.push_back(value.value());
    }
    return result;
}

bool FeatureRegistry::contains(const std::string& id) {
    return std::any_of(kFeatureCatalog.begin(), kFeatureCatalog.end(),
                       [&](const FeatureInfo& item) { return item.id == id; });
}

} // namespace autoclicker::v2
