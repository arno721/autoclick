#pragma once

#include "core/result.h"
#include "core/v2_model.h"

#include <filesystem>
#include <string>
#include <vector>

namespace autoclicker::v2 {

class ConfigStore {
public:
    explicit ConfigStore(std::filesystem::path path);

    Result<ConfigV2> load();
    Result<void> save(const ConfigV2& config) const;
    Result<void> restore_backup(const std::filesystem::path& backup) const;
    Result<void> export_profile(const ProfileV2& profile, const std::filesystem::path& path) const;
    Result<ProfileV2> import_profile(const std::filesystem::path& path) const;
    std::vector<std::filesystem::path> list_backups() const;
    static std::string diff(const ConfigV2& before, const ConfigV2& after);
    const std::filesystem::path& path() const noexcept { return path_; }

private:
    std::filesystem::path path_;
};

} // namespace autoclicker::v2
