#pragma once

#include "core/result.h"
#include "core/v2_model.h"

#include <string>

namespace autoclicker::v2 {

Result<ProfileV2> resolve_profile(const ConfigV2& config, const std::string& id);

} // namespace autoclicker::v2
