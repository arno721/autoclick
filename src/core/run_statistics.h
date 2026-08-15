#pragma once

#include "core/v2_model.h"

#include <cstdint>
#include <mutex>
#include <string>

namespace autoclicker::v2 {

struct RunStatisticsSnapshot {
    std::uint64_t started{0};
    std::uint64_t completed{0};
    std::uint64_t failed{0};
    std::uint64_t stopped{0};
    std::uint64_t events{0};
    RunId current_run{0};
    NodeId current_node{0};
    std::string current_message;
};

class RunStatistics {
public:
    void observe(const RunEvent& event);
    RunStatisticsSnapshot snapshot() const;
    void reset();

private:
    mutable std::mutex mutex_;
    RunStatisticsSnapshot snapshot_;
};

} // namespace autoclicker::v2
