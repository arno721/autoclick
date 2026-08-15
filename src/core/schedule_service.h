#pragma once

#include "core/result.h"
#include "core/v2_model.h"

#include <chrono>
#include <functional>
#include <map>
#include <mutex>
#include <stop_token>
#include <thread>
#include <vector>

namespace autoclicker::v2 {

using ScheduleCallback = std::function<void(const ScheduleSpec&, std::chrono::system_clock::time_point)>;

class ScheduleService {
public:
    ScheduleService() = default;
    ~ScheduleService();

    Result<void> add(ScheduleSpec schedule, ScheduleCallback callback);
    void remove(const std::string& id);
    void clear();
    std::size_t tick(std::chrono::system_clock::time_point now);
    void start(std::chrono::milliseconds poll_interval = std::chrono::seconds(1));
    void stop();

private:
    struct Entry {
        ScheduleSpec schedule;
        ScheduleCallback callback;
        std::chrono::system_clock::time_point last_fire{};
        bool fired_once{false};
    };

    static bool due(Entry& entry, std::chrono::system_clock::time_point now);
    static bool date_allowed(const ScheduleSpec& schedule, const std::tm& local);
    static bool parse_time(const std::string& text, int& hour, int& minute);
    void loop(std::stop_token token, std::chrono::milliseconds poll_interval);

    std::mutex mutex_;
    std::map<std::string, Entry> entries_;
    std::jthread worker_;
};

} // namespace autoclicker::v2
