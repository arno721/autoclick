#pragma once

#include "core/result.h"
#include "core/v2_model.h"

#include <filesystem>

namespace autoclicker::v2 {

Result<void> export_portable_package(const ConfigV2& config,
                                     const std::filesystem::path& directory);
Result<ConfigV2> import_portable_package(const std::filesystem::path& directory);

} // namespace autoclicker::v2
