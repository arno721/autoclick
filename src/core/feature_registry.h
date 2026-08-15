#pragma once

#include "core/feature_catalog.h"
#include "core/result.h"
#include "core/v2_model.h"

#include <string>
#include <vector>

namespace autoclicker::v2 {

struct FeatureStatus {
    std::string id;
    std::string name;
    std::string category;
    bool enabled{true};
    std::map<std::string, std::string> settings;
};

class FeatureRegistry {
public:
    static void ensure(ConfigV2& config);
    static Result<void> set_enabled(ConfigV2& config, const std::string& id, bool enabled);
    static Result<void> set_setting(ConfigV2& config, const std::string& id,
                                    std::string key, std::string value);
    static Result<FeatureStatus> get(const ConfigV2& config, const std::string& id);
    static std::vector<FeatureStatus> list(const ConfigV2& config);
    static bool contains(const std::string& id);
};

} // namespace autoclicker::v2
