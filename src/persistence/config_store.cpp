#include "persistence/config_store.h"

#include "core/validation.h"
#include "persistence/json_codec.h"
#include "persistence/v2_codec.h"
#include "persistence/v2_config_store.h"

#include <chrono>
#include <algorithm>
#include <fstream>
#include <sstream>
#include <stdexcept>

#ifdef _WIN32
#include <windows.h>
#endif

namespace autoclicker {
namespace {

std::string read_file(const std::filesystem::path& path) {
    std::ifstream input(path, std::ios::binary);
    if (!input) {
        throw std::runtime_error("unable to open configuration file");
    }
    std::ostringstream buffer;
    buffer << input.rdbuf();
    return buffer.str();
}

Result<void> write_atomically(const std::filesystem::path& destination, const std::string& text) {
    const auto temporary = destination.string() + ".tmp";
    {
        std::ofstream output(temporary, std::ios::binary | std::ios::trunc);
        if (!output) {
            return Result<void>::failure("unable to create temporary configuration file");
        }
        output.write(text.data(), static_cast<std::streamsize>(text.size()));
        output.flush();
        if (!output) {
            return Result<void>::failure("unable to write temporary configuration file");
        }
    }

#ifdef _WIN32
    if (!MoveFileExW(std::filesystem::path(temporary).c_str(), destination.c_str(),
                     MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) {
        std::filesystem::remove(temporary);
        return Result<void>::failure("unable to replace configuration file");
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

std::string invalid_backup_name(const std::filesystem::path& path) {
    const auto now = std::chrono::system_clock::now().time_since_epoch();
    const auto stamp = std::chrono::duration_cast<std::chrono::milliseconds>(now).count();
    return path.string() + ".invalid-" + std::to_string(stamp) + ".json";
}

void flatten_graph(const std::vector<v2::ActionNode>& nodes, std::vector<Action>& actions) {
    for (const auto& node : nodes) {
        if (node.type == v2::NodeType::Input) actions.push_back(node.payload.input_action);
        else if (node.type == v2::NodeType::Delay) {
            const auto delay = node.payload.integer > 0 ? static_cast<std::uint32_t>(node.payload.integer) : 0u;
            actions.push_back(Action{ActionType::Delay,
                                     DelayPayload{delay},
                                     1, node.after_delay});
        }
        flatten_graph(node.children, actions);
        flatten_graph(node.else_children, actions);
    }
}

AppConfig project_v2(const v2::ConfigV2& source) {
    AppConfig result;
    result.active_profile = source.active_profile;
    result.global_hotkeys = source.global_hotkeys;
    result.start_with_windows = source.start_with_windows;
    result.minimize_to_tray = source.minimize_to_tray;
    for (const auto& profile : source.profiles) {
        Profile legacy;
        legacy.id = profile.id;
        legacy.name = profile.name;
        legacy.run_policy = profile.run_policy;
        flatten_graph(profile.graph.root, legacy.actions);
        if (legacy.actions.empty()) legacy.actions.push_back(default_profile().actions.front());
        result.profiles.push_back(std::move(legacy));
    }
    if (result.profiles.empty()) result.profiles.push_back(default_profile());
    return result;
}

v2::ConfigV2 merge_legacy(const v2::ConfigV2& original, const AppConfig& legacy) {
    auto result = original;
    const auto projected = v2::migrate_config(legacy);
    result.active_profile = legacy.active_profile;
    result.global_hotkeys = legacy.global_hotkeys;
    result.start_with_windows = legacy.start_with_windows;
    result.minimize_to_tray = legacy.minimize_to_tray;
    for (const auto& profile : projected.profiles) {
        auto found = std::find_if(result.profiles.begin(), result.profiles.end(),
                                  [&](const v2::ProfileV2& value) { return value.id == profile.id; });
        if (found == result.profiles.end()) result.profiles.push_back(profile);
        else {
            found->name = profile.name;
            found->run_policy = profile.run_policy;
            found->graph = profile.graph;
        }
    }
    return result;
}

} // namespace

ConfigStore::ConfigStore(std::filesystem::path path) : path_(std::move(path)) {}

Result<AppConfig> ConfigStore::load() {
    if (!std::filesystem::exists(path_)) {
        return Result<AppConfig>::success(default_config());
    }

    try {
        const auto document = json::parse(read_file(path_));
        if (document.value("schema_version", 1) == 2) {
            v2::ConfigStore modern(path_);
            const auto loaded = modern.load();
            if (!loaded) return Result<AppConfig>::failure(loaded.error().message);
            return Result<AppConfig>::success(project_v2(loaded.value()));
        }
        AppConfig config = document.get<AppConfig>();
        const auto issues = validate(config);
        if (!issues.empty()) {
            return Result<AppConfig>::failure(issues.front().path + ": " + issues.front().message);
        }
        return Result<AppConfig>::success(std::move(config));
    } catch (const std::exception& exception) {
        std::error_code error;
        std::filesystem::copy_file(path_, invalid_backup_name(path_),
                                   std::filesystem::copy_options::overwrite_existing, error);
        return Result<AppConfig>::failure(std::string("configuration load failed: ") + exception.what());
    }
}

Result<void> ConfigStore::save(const AppConfig& config) const {
    const auto issues = validate(config);
    if (!issues.empty()) {
        return Result<void>::failure(issues.front().path + ": " + issues.front().message);
    }
    try {
        if (!path_.parent_path().empty()) {
            std::filesystem::create_directories(path_.parent_path());
        }
        if (std::filesystem::exists(path_)) {
            try {
                const auto existing = json::parse(read_file(path_));
                if (existing.value("schema_version", 1) == 2) {
                    v2::ConfigStore modern(path_);
                    const auto current = modern.load();
                    if (!current) return Result<void>::failure(current.error().message);
                    return modern.save(merge_legacy(current.value(), config));
                }
            } catch (...) {
                // Fall through to the normal v1 save path; its atomic writer
                // and invalid-file backup preserve the old behavior.
            }
        }
        const json document = config;
        return write_atomically(path_, document.dump(2) + "\n");
    } catch (const std::exception& exception) {
        return Result<void>::failure(std::string("configuration save failed: ") + exception.what());
    }
}

Result<void> ConfigStore::export_profile(const Profile& profile,
                                         const std::filesystem::path& path) const {
    const auto issues = validate(profile);
    if (!issues.empty()) {
        return Result<void>::failure(issues.front().path + ": " + issues.front().message);
    }
    try {
        std::ofstream output(path, std::ios::binary | std::ios::trunc);
        if (!output) {
            return Result<void>::failure("unable to create profile export file");
        }
        const json document = json{{"schema_version", 1}, {"profile", profile}};
        output << document.dump(2) << "\n";
        return output ? Result<void>::success()
                      : Result<void>::failure("unable to write profile export file");
    } catch (const std::exception& exception) {
        return Result<void>::failure(std::string("profile export failed: ") + exception.what());
    }
}

Result<Profile> ConfigStore::import_profile(const std::filesystem::path& path) const {
    try {
        const auto document = json::parse(read_file(path));
        const auto profile_document = document.contains("profile") ? document.at("profile") : document;
        Profile profile = profile_document.get<Profile>();
        const auto issues = validate(profile);
        if (!issues.empty()) {
            return Result<Profile>::failure(issues.front().path + ": " + issues.front().message);
        }
        return Result<Profile>::success(std::move(profile));
    } catch (const std::exception& exception) {
        return Result<Profile>::failure(std::string("profile import failed: ") + exception.what());
    }
}

} // namespace autoclicker
