#include "core/run_statistics.h"

namespace autoclicker::v2 {

void RunStatistics::observe(const RunEvent& event) {
    std::lock_guard lock(mutex_);
    ++snapshot_.events;
    snapshot_.current_run = event.run_id;
    snapshot_.current_node = event.node_id;
    snapshot_.current_message = event.message;
    if (event.state == EngineState::Running && event.node_id == 0) ++snapshot_.started;
    if (event.state == EngineState::Idle && event.node_id == 0) {
        if (event.message.find("completed") != std::string::npos) ++snapshot_.completed;
        else ++snapshot_.stopped;
        snapshot_.current_run = 0;
    }
    if (event.state == EngineState::Error) ++snapshot_.failed;
}

RunStatisticsSnapshot RunStatistics::snapshot() const {
    std::lock_guard lock(mutex_);
    return snapshot_;
}

void RunStatistics::reset() {
    std::lock_guard lock(mutex_);
    snapshot_ = {};
}

} // namespace autoclicker::v2
