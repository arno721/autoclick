#include "core/event_log.h"

#include "core/run_journal.h"

#include <fstream>
#include <nlohmann/json.hpp>
#include <sstream>

namespace autoclicker::v2 {
namespace {
using json = nlohmann::json;

json encode(const LogRecord& record) {
    return json{{"run_id", record.event.run_id}, {"node_id", record.event.node_id},
                {"state", RunJournal::state_name(record.event.state)}, {"message", record.event.message},
                {"timestamp_ms", record.event.timestamp_ms}, {"profile_id", record.profile_id}};
}

LogRecord decode(const json& value) {
    LogRecord record;
    record.event.run_id = value.value("run_id", 0ULL);
    record.event.node_id = value.value("node_id", 0ULL);
    record.event.state = RunJournal::parse_state(value.value("state", std::string{"idle"}));
    record.event.message = value.value("message", std::string{});
    record.event.timestamp_ms = value.value("timestamp_ms", 0ULL);
    record.profile_id = value.value("profile_id", std::string{});
    return record;
}
}

EventLog::EventLog(std::filesystem::path path) : path_(std::move(path)) {}

Result<void> EventLog::append(LogRecord record) {
    if (path_.empty()) return Result<void>::success();
    try {
        std::lock_guard lock(mutex_);
        if (!path_.parent_path().empty()) std::filesystem::create_directories(path_.parent_path());
        std::ofstream output(path_, std::ios::app);
        if (!output) return Result<void>::failure("unable to open event log");
        output << encode(record).dump() << '\n';
        return output ? Result<void>::success() : Result<void>::failure("unable to write event log");
    } catch (const std::exception& exception) {
        return Result<void>::failure(std::string("event log append failed: ") + exception.what());
    }
}

Result<std::vector<LogRecord>> EventLog::read(std::string filter) const {
    std::vector<LogRecord> result;
    if (path_.empty() || !std::filesystem::exists(path_)) return Result<std::vector<LogRecord>>::success(result);
    try {
        std::lock_guard lock(mutex_);
        std::ifstream input(path_);
        std::string line;
        while (std::getline(input, line)) {
            if (line.empty()) continue;
            try {
                auto record = decode(json::parse(line));
                if (filter.empty() || record.event.message.find(filter) != std::string::npos ||
                    record.profile_id.find(filter) != std::string::npos) result.push_back(std::move(record));
            } catch (...) {}
        }
        return Result<std::vector<LogRecord>>::success(std::move(result));
    } catch (const std::exception& exception) {
        return Result<std::vector<LogRecord>>::failure(std::string("event log read failed: ") + exception.what());
    }
}

Result<void> EventLog::export_csv(const std::filesystem::path& path, std::string filter) const {
    const auto records = read(std::move(filter));
    if (!records) return Result<void>::failure(records.error().message);
    std::ofstream output(path, std::ios::trunc);
    if (!output) return Result<void>::failure("unable to create CSV log");
    output << "run_id,node_id,state,message,timestamp_ms,profile_id\n";
    for (const auto& record : records.value()) {
        output << record.event.run_id << ',' << record.event.node_id << ','
               << RunJournal::state_name(record.event.state) << ',"' << record.event.message << "\","
               << record.event.timestamp_ms << ',' << record.profile_id << '\n';
    }
    return output ? Result<void>::success() : Result<void>::failure("unable to write CSV log");
}

Result<void> EventLog::export_json(const std::filesystem::path& path, std::string filter) const {
    const auto records = read(std::move(filter));
    if (!records) return Result<void>::failure(records.error().message);
    nlohmann::json document = nlohmann::json::array();
    for (const auto& record : records.value()) document.push_back(encode(record));
    std::ofstream output(path, std::ios::trunc);
    if (!output) return Result<void>::failure("unable to create JSON log");
    output << document.dump(2) << '\n';
    return output ? Result<void>::success() : Result<void>::failure("unable to write JSON log");
}

} // namespace autoclicker::v2
