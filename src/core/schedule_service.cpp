#include "core/schedule_service.h"

#include <algorithm>
#include <ctime>
#include <sstream>
#include <utility>

namespace autoclicker::v2 {
namespace {

std::tm local_tm(std::chrono::system_clock::time_point now) {
    const auto value = std::chrono::system_clock::to_time_t(now);
    std::tm result{};
#ifdef _WIN32
    localtime_s(&result, &value);
#else
    localtime_r(&value, &result);
#endif
    return result;
}

std::string date_key(const std::tm& local) {
    char buffer[32]{};
    std::strftime(buffer, sizeof(buffer), "%Y-%m-%d", &local);
    return buffer;
}

} // namespace

ScheduleService::~ScheduleService() { stop(); }

Result<void> ScheduleService::add(ScheduleSpec schedule, ScheduleCallback callback) {
    if (schedule.id.empty()) return Result<void>::failure("schedule id is required");
    if (!callback) return Result<void>::failure("schedule callback is required");
    if (schedule.type == ScheduleType::Interval && schedule.interval_ms == 0) {
        return Result<void>::failure("interval schedule requires interval_ms");
    }
    std::lock_guard lock(mutex_);
    entries_[schedule.id] = Entry{std::move(schedule), std::move(callback)};
    return Result<void>::success();
}

void ScheduleService::remove(const std::string& id) {
    std::lock_guard lock(mutex_);
    entries_.erase(id);
}

void ScheduleService::clear() {
    std::lock_guard lock(mutex_);
    entries_.clear();
}

std::size_t ScheduleService::tick(std::chrono::system_clock::time_point now) {
    std::vector<std::pair<ScheduleSpec, ScheduleCallback>> callbacks;
    {
        std::lock_guard lock(mutex_);
        for (auto& [id, entry] : entries_) {
            if (!entry.schedule.enabled || !due(entry, now)) continue;
            entry.last_fire = now;
            entry.fired_once = true;
            callbacks.emplace_back(entry.schedule, entry.callback);
        }
    }
    for (const auto& [schedule, callback] : callbacks) callback(schedule, now);
    return callbacks.size();
}

void ScheduleService::start(std::chrono::milliseconds poll_interval) {
    stop();
    worker_ = std::jthread([this, poll_interval](std::stop_token token) { loop(token, poll_interval); });
}

void ScheduleService::stop() {
    if (worker_.joinable()) {
        worker_.request_stop();
        worker_.join();
    }
}

bool ScheduleService::due(Entry& entry, std::chrono::system_clock::time_point now) {
    const auto local = local_tm(now);
    if (!date_allowed(entry.schedule, local)) return false;
    switch (entry.schedule.type) {
    case ScheduleType::Interval:
        return entry.last_fire.time_since_epoch().count() == 0 ||
               now - entry.last_fire >= std::chrono::milliseconds(entry.schedule.interval_ms);
    case ScheduleType::Once: {
        if (entry.fired_once) return false;
        int hour = 0, minute = 0;
        if (!parse_time(entry.schedule.local_time, hour, minute)) return false;
        return local.tm_hour == hour && local.tm_min == minute;
    }
    case ScheduleType::Daily: {
        int hour = 0, minute = 0;
        if (!parse_time(entry.schedule.local_time, hour, minute)) return false;
        if (local.tm_hour != hour || local.tm_min != minute) return false;
        return entry.last_fire.time_since_epoch().count() == 0 ||
               date_key(local_tm(entry.last_fire)) != date_key(local);
    }
    case ScheduleType::Weekly: {
        int hour = 0, minute = 0;
        if (!parse_time(entry.schedule.local_time, hour, minute)) return false;
        if (local.tm_hour != hour || local.tm_min != minute) return false;
        if ((entry.schedule.weekday_mask & (1u << static_cast<unsigned>(local.tm_wday))) == 0) return false;
        return entry.last_fire.time_since_epoch().count() == 0 ||
               date_key(local_tm(entry.last_fire)) != date_key(local);
    }
    }
    return false;
}

bool ScheduleService::date_allowed(const ScheduleSpec& schedule, const std::tm& local) {
    const auto key = date_key(local);
    if (!schedule.start_date.empty() && key < schedule.start_date) return false;
    if (!schedule.end_date.empty() && key > schedule.end_date) return false;
    if (std::find(schedule.excluded_dates.begin(), schedule.excluded_dates.end(), key) !=
        schedule.excluded_dates.end()) return false;
    return true;
}

bool ScheduleService::parse_time(const std::string& text, int& hour, int& minute) {
    if (text.size() != 5 || text[2] != ':') return false;
    try {
        hour = std::stoi(text.substr(0, 2));
        minute = std::stoi(text.substr(3, 2));
    } catch (...) {
        return false;
    }
    return hour >= 0 && hour <= 23 && minute >= 0 && minute <= 59;
}

void ScheduleService::loop(std::stop_token token, std::chrono::milliseconds poll_interval) {
    while (!token.stop_requested()) {
        tick(std::chrono::system_clock::now());
        std::this_thread::sleep_for(poll_interval);
    }
}

} // namespace autoclicker::v2
