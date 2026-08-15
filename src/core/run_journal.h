#pragma once

#include "core/result.h"
#include "core/v2_model.h"

#include <filesystem>
#include <mutex>
#include <string>
#include <vector>

namespace autoclicker::v2 {

struct JournalEntry {
    RunId run_id{0};
    NodeId node_id{0};
    EngineState state{EngineState::Idle};
    std::string event;
    std::string message;
    std::uint64_t timestamp_ms{0};
    std::uint32_t attempt{0};
};

class RunJournal {
public:
    explicit RunJournal(std::filesystem::path path = {});

    Result<void> append(const JournalEntry& entry);
    Result<void> begin(RunId run_id, const std::string& profile_id);
    Result<void> finish(RunId run_id, EngineState state, const std::string& message);
    Result<std::vector<JournalEntry>> read() const;
    Result<std::vector<RunId>> recover_incomplete() const;
    const std::filesystem::path& path() const noexcept { return path_; }

    static std::string state_name(EngineState state);
    static EngineState parse_state(const std::string& value);

private:
    static std::uint64_t now_ms();

    std::filesystem::path path_;
    mutable std::mutex mutex_;
};

} // namespace autoclicker::v2
