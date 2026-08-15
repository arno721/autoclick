#include "persistence/v2_config_store.h"

#include "core/v2_validation.h"
#include "core/feature_catalog.h"
#include "core/feature_registry.h"
#include "persistence/json_codec.h"
#include "persistence/v2_codec.h"

#include <chrono>
#include <fstream>
#include <nlohmann/json.hpp>
#include <sstream>
#include <stdexcept>
#include <utility>

#ifdef _WIN32
#include <windows.h>
#endif

namespace autoclicker::v2 {
namespace {

using json = nlohmann::json;

std::string read_file(const std::filesystem::path& path) {
    std::ifstream input(path, std::ios::binary);
    if (!input) throw std::runtime_error("unable to open configuration file");
    std::ostringstream buffer;
    buffer << input.rdbuf();
    return buffer.str();
}

Result<void> write_atomically(const std::filesystem::path& destination, const std::string& text) {
    const auto temporary = destination.string() + ".v2.tmp";
    {
        std::ofstream output(temporary, std::ios::binary | std::ios::trunc);
        if (!output) return Result<void>::failure("unable to create v2 temporary file");
        output << text;
        output.flush();
        if (!output) return Result<void>::failure("unable to write v2 temporary file");
    }
#ifdef _WIN32
    if (!MoveFileExW(std::filesystem::path(temporary).c_str(), destination.c_str(),
                     MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) {
        std::filesystem::remove(temporary);
        return Result<void>::failure("unable to replace v2 configuration");
    }
#else
    std::error_code error;
    std::filesystem::rename(temporary, destination, error);
    if (error) {
        std::filesystem::remove(temporary);
        return Result<void>::failure(error.message());
    }
#endif
    return Result<void>::success();
}

std::filesystem::path backup_path(const std::filesystem::path& path) {
    const auto now = std::chrono::system_clock::now().time_since_epoch();
    const auto stamp = std::chrono::duration_cast<std::chrono::milliseconds>(now).count();
    return path.string() + ".v1-backup-" + std::to_string(stamp) + ".json";
}

std::filesystem::path versioned_backup_path(const std::filesystem::path& path) {
    const auto now = std::chrono::system_clock::now().time_since_epoch();
    const auto stamp = std::chrono::duration_cast<std::chrono::milliseconds>(now).count();
    return path.string() + ".backup-" + std::to_string(stamp) + ".json";
}

ConfigV2 default_v2_config() {
    ConfigV2 config;
    config.profiles.push_back(migrate_profile(default_profile()));
    FeatureRegistry::ensure(config);
    return config;
}

void ensure_feature_defaults(ConfigV2& config) {
    for (const auto& feature : kFeatureCatalog) {
        config.features.try_emplace(std::string(feature.id), ConfigV2::FeatureSetting{});
    }
}

} // namespace

ConfigStore::ConfigStore(std::filesystem::path path) : path_(std::move(path)) {}

Result<ConfigV2> ConfigStore::load() {
    if (!std::filesystem::exists(path_)) {
        return Result<ConfigV2>::success(default_v2_config());
    }
    try {
        const auto document = json::parse(read_file(path_));
        const auto version = document.value("schema_version", 1);
        if (version == 1) {
            const auto legacy = document.get<autoclicker::AppConfig>();
            auto migrated = migrate_config(legacy);
            ensure_feature_defaults(migrated);
            std::error_code copy_error;
            std::filesystem::copy_file(path_, backup_path(path_),
                                        std::filesystem::copy_options::overwrite_existing, copy_error);
            const auto saved = save(migrated);
            if (!saved) return Result<ConfigV2>::failure(saved.error().message);
            return Result<ConfigV2>::success(std::move(migrated));
        }
        ConfigV2 config = document.get<ConfigV2>();
        FeatureRegistry::ensure(config);
        const auto issues = validate(config);
        if (!issues.empty()) return Result<ConfigV2>::failure(issues.front().path + ": " + issues.front().message);
        return Result<ConfigV2>::success(std::move(config));
    } catch (const std::exception& exception) {
        std::error_code copy_error;
        std::filesystem::copy_file(path_, path_.string() + ".invalid-v2.json",
                                   std::filesystem::copy_options::overwrite_existing, copy_error);
        auto fallback = default_v2_config();
        fallback.extensions["load_error"] = exception.what();
        return Result<ConfigV2>::success(std::move(fallback));
    }
}

Result<void> ConfigStore::save(const ConfigV2& config) const {
    auto normalized = config;
    FeatureRegistry::ensure(normalized);
    const auto issues = validate(normalized);
    if (!issues.empty()) return Result<void>::failure(issues.front().path + ": " + issues.front().message);
    try {
        if (!path_.parent_path().empty()) std::filesystem::create_directories(path_.parent_path());
        if (std::filesystem::exists(path_)) {
            std::error_code backup_error;
            std::filesystem::copy_file(path_, versioned_backup_path(path_),
                                       std::filesystem::copy_options::overwrite_existing, backup_error);
        }
        const json document = normalized;
        return write_atomically(path_, document.dump(2) + "\n");
    } catch (const std::exception& exception) {
        return Result<void>::failure(std::string("v2 configuration save failed: ") + exception.what());
    }
}

Result<void> ConfigStore::restore_backup(const std::filesystem::path& backup) const {
    try {
        const auto document = json::parse(read_file(backup));
        ConfigV2 config = document.get<ConfigV2>();
        return save(config);
    } catch (const std::exception& exception) {
        return Result<void>::failure(std::string("v2 backup restore failed: ") + exception.what());
    }
}

std::vector<std::filesystem::path> ConfigStore::list_backups() const {
    std::vector<std::filesystem::path> result;
    const auto directory = path_.parent_path().empty() ? std::filesystem::current_path() : path_.parent_path();
    const auto prefix = path_.filename().string() + ".backup-";
    if (!std::filesystem::exists(directory)) return result;
    for (const auto& item : std::filesystem::directory_iterator(directory)) {
        if (item.is_regular_file() && item.path().filename().string().rfind(prefix, 0) == 0) {
            result.push_back(item.path());
        }
    }
    std::sort(result.begin(), result.end());
    return result;
}

std::string ConfigStore::diff(const ConfigV2& before, const ConfigV2& after) {
    const json left = before;
    const json right = after;
    std::ostringstream output;
    for (const auto& operation : json::diff(left, right)) output << operation.dump() << '\n';
    return output.str();
}

Result<void> ConfigStore::export_profile(const ProfileV2& profile,
                                         const std::filesystem::path& path) const {
    const auto issues = validate(profile);
    if (!issues.empty()) return Result<void>::failure(issues.front().path + ": " + issues.front().message);
    try {
        std::ofstream output(path, std::ios::binary | std::ios::trunc);
        if (!output) return Result<void>::failure("unable to create v2 profile export");
        output << json{{"schema_version", 2}, {"profile", profile}}.dump(2) << "\n";
        return output ? Result<void>::success() : Result<void>::failure("unable to write v2 profile export");
    } catch (const std::exception& exception) {
        return Result<void>::failure(std::string("v2 profile export failed: ") + exception.what());
    }
}

Result<ProfileV2> ConfigStore::import_profile(const std::filesystem::path& path) const {
    try {
        const auto document = json::parse(read_file(path));
        const auto profile_document = document.contains("profile") ? document.at("profile") : document;
        ProfileV2 profile = profile_document.get<ProfileV2>();
        const auto issues = validate(profile);
        if (!issues.empty()) return Result<ProfileV2>::failure(issues.front().path + ": " + issues.front().message);
        return Result<ProfileV2>::success(std::move(profile));
    } catch (const std::exception& exception) {
        return Result<ProfileV2>::failure(std::string("v2 profile import failed: ") + exception.what());
    }
}

} // namespace autoclicker::v2
