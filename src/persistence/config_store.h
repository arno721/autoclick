#pragma once

#include "core/model.h"
#include "core/result.h"

#include <filesystem>

namespace autoclicker {

class ConfigStore {
public:
    explicit ConfigStore(std::filesystem::path path);

    Result<AppConfig> load();
    Result<void> save(const AppConfig& config) const;
    Result<void> export_profile(const Profile& profile, const std::filesystem::path& path) const;
    Result<Profile> import_profile(const std::filesystem::path& path) const;
    const std::filesystem::path& path() const noexcept { return path_; }

private:
    std::filesystem::path path_;
};

} // namespace autoclicker

