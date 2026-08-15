#include "core/run_journal.h"

#include <chrono>
#include <fstream>
#include <nlohmann/json.hpp>
#include <set>
#include <sstream>

namespace autoclicker::v2 {
namespace {
using json = nlohmann::json;

json encode(const JournalEntry& entry) {
    return json{{"run_id", entry.run_id}, {"node_id", entry.node_id},
                {"state", RunJournal::state_name(entry.state)}, {"event", entry.event},
                {"message", entry.message}, {"timestamp_ms", entry.timestamp_ms},
                {"attempt", entry.attempt}};
}

JournalEntry decode(const json& value) {
    JournalEntry entry;
    entry.run_id = value.value("run_id", 0ULL);
    entry.node_id = value.value("node_id", 0ULL);
    entry.state = RunJournal::parse_state(value.value("state", std::string{"idle"}));
    entry.event = value.value("event", std::string{});
    entry.message = value.value("message", std::string{});
    entry.timestamp_ms = value.value("timestamp_ms", 0ULL);
    entry.attempt = value.value("attempt", 0u);
    return entry;
}
} // namespace

RunJournal::RunJournal(std::filesystem::path path) : path_(std::move(path)) {}

Result<void> RunJournal::append(const JournalEntry& entry) {
    if (path_.empty()) return Result<void>::success();
    try {
        std::lock_guard lock(mutex_);
        if (!path_.parent_path().empty()) std::filesystem::create_directories(path_.parent_path());
        std::ofstream output(path_, std::ios::binary | std::ios::app);
        if (!output) return Result<void>::failure("unable to open run journal");
        output << encode(entry).dump() << '\n';
        return output ? Result<void>::success() : Result<void>::failure("unable to append run journal");
    } catch (const std::exception& exception) {
        return Result<void>::failure(std::string("journal append failed: ") + exception.what());
    }
}

Result<void> RunJournal::begin(RunId run_id, const std::string& profile_id) {
    return append(JournalEntry{run_id, 0, EngineState::Running, "begin", profile_id, now_ms(), 0});
}

Result<void> RunJournal::finish(RunId run_id, EngineState state, const std::string& message) {
    return append(JournalEntry{run_id, 0, state, "finish", message, now_ms(), 0});
}

Result<std::vector<JournalEntry>> RunJournal::read() const {
    std::vector<JournalEntry> result;
    if (path_.empty() || !std::filesystem::exists(path_)) return Result<std::vector<JournalEntry>>::success(result);
    try {
        std::lock_guard lock(mutex_);
        std::ifstream input(path_, std::ios::binary);
        std::string line;
        while (std::getline(input, line)) {
            if (line.empty()) continue;
            try { result.push_back(decode(json::parse(line))); } catch (...) { /* keep journal readable */ }
        }
        return Result<std::vector<JournalEntry>>::success(std::move(result));
    } catch (const std::exception& exception) {
        return Result<std::vector<JournalEntry>>::failure(std::string("journal read failed: ") + exception.what());
    }
}

Result<std::vector<RunId>> RunJournal::recover_incomplete() const {
    const auto entries = read();
    if (!entries) return Result<std::vector<RunId>>::failure(entries.error().message);
    std::set<RunId> active;
    for (const auto& entry : entries.value()) {
        if (entry.event == "begin") active.insert(entry.run_id);
        if (entry.event == "finish") active.erase(entry.run_id);
    }
    return Result<std::vector<RunId>>::success({active.begin(), active.end()});
}

std::uint64_t RunJournal::now_ms() {
    return static_cast<std::uint64_t>(std::chrono::duration_cast<std::chrono::milliseconds>(
        std::chrono::system_clock::now().time_since_epoch()).count());
}

std::string RunJournal::state_name(EngineState state) {
    switch (state) {
    case EngineState::Idle: return "idle";
    case EngineState::Running: return "running";
    case EngineState::Paused: return "paused";
    case EngineState::Stopping: return "stopping";
    case EngineState::Error: return "error";
    }
    return "idle";
}

EngineState RunJournal::parse_state(const std::string& value) {
    if (value == "running") return EngineState::Running;
    if (value == "paused") return EngineState::Paused;
    if (value == "stopping") return EngineState::Stopping;
    if (value == "error") return EngineState::Error;
    return EngineState::Idle;
}

} // namespace autoclicker::v2
