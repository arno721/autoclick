#include "persistence/portable_package.h"

#include "core/feature_catalog.h"
#include "core/feature_registry.h"
#include "core/v2_validation.h"
#include "persistence/v2_codec.h"

#include <fstream>
#include <nlohmann/json.hpp>

namespace autoclicker::v2 {

Result<void> export_portable_package(const ConfigV2& original,
                                     const std::filesystem::path& directory) {
    auto config = original;
    FeatureRegistry::ensure(config);
    const auto issues = validate(config);
    if (!issues.empty()) return Result<void>::failure(issues.front().path + ": " + issues.front().message);
    try {
        std::filesystem::create_directories(directory);
        std::ofstream config_file(directory / "config.json", std::ios::trunc);
        if (!config_file) return Result<void>::failure("unable to create portable config");
        config_file << nlohmann::json(config).dump(2) << '\n';
        nlohmann::json manifest{{"format", "autoclicker-portable"}, {"schema_version", 2},
                                {"feature_count", kFeatureCatalog.size()}, {"active_profile", config.active_profile}};
        std::ofstream manifest_file(directory / "manifest.json", std::ios::trunc);
        if (!manifest_file) return Result<void>::failure("unable to create portable manifest");
        manifest_file << manifest.dump(2) << '\n';
        std::ofstream readme(directory / "README.txt", std::ios::trunc);
        readme << "Portable C++ Autoclicker v2 package\n"
               << "Open config.json with the Release executable or use --config.\n";
        return readme ? Result<void>::success() : Result<void>::failure("unable to create portable readme");
    } catch (const std::exception& exception) {
        return Result<void>::failure(std::string("portable export failed: ") + exception.what());
    }
}

Result<ConfigV2> import_portable_package(const std::filesystem::path& directory) {
    try {
        std::ifstream input(directory / "config.json");
        if (!input) return Result<ConfigV2>::failure("portable config not found");
        const auto document = nlohmann::json::parse(input);
        auto config = document.get<ConfigV2>();
        FeatureRegistry::ensure(config);
        const auto issues = validate(config);
        if (!issues.empty()) return Result<ConfigV2>::failure(issues.front().path + ": " + issues.front().message);
        return Result<ConfigV2>::success(std::move(config));
    } catch (const std::exception& exception) {
        return Result<ConfigV2>::failure(std::string("portable import failed: ") + exception.what());
    }
}

} // namespace autoclicker::v2
