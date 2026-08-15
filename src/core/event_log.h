#pragma once

#include "core/result.h"
#include "core/v2_model.h"

#include <filesystem>
#include <mutex>
#include <string>
#include <vector>

namespace autoclicker::v2 {

struct LogRecord {
    RunEvent event;
    std::string profile_id;
};

class EventLog {
public:
    explicit EventLog(std::filesystem::path path = {});

    Result<void> append(LogRecord record);
    Result<std::vector<LogRecord>> read(std::string filter = {}) const;
    Result<void> export_csv(const std::filesystem::path& path, std::string filter = {}) const;
    Result<void> export_json(const std::filesystem::path& path, std::string filter = {}) const;
    const std::filesystem::path& path() const noexcept { return path_; }

private:
    std::filesystem::path path_;
    mutable std::mutex mutex_;
};

} // namespace autoclicker::v2
