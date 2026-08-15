#include "core/automation_runtime.h"

#include "core/v2_validation.h"
#include "core/profile_resolver.h"

#include <chrono>
#include <utility>

namespace autoclicker::v2 {

AutomationRuntime::AutomationRuntime(IInputSink& input, IGraphEnvironment& environment)
    : input_(input), environment_(environment), engine_(input, environment) {
    engine_.set_event_callback([this](const RunEvent& event) { on_run_event(event); });
}

AutomationRuntime::~AutomationRuntime() { stop(); }

Result<void> AutomationRuntime::load(ConfigV2 config) {
    const auto issues = validate(config);
    if (!issues.empty()) return Result<void>::failure(issues.front().path + ": " + issues.front().message);
    stop();
    config_ = std::move(config);
    for (const auto& profile : config_.profiles) {
        for (auto trigger : profile.triggers) {
            if (trigger.id.empty()) continue;
            if (trigger.profile_id.empty()) trigger.profile_id = profile.id;
            const auto subscription = trigger_bus_.subscribe(std::move(trigger),
                [this](const TriggerSpec& value, const TriggerEvent& event) { on_trigger(value, event); });
            if (!subscription) return Result<void>::failure(subscription.error().message);
            subscriptions_.push_back(subscription.value());
        }
        for (auto schedule : profile.schedules) {
            if (schedule.id.empty()) continue;
            if (schedule.profile_id.empty()) schedule.profile_id = profile.id;
            const auto added = schedule_service_.add(std::move(schedule),
                [this](const ScheduleSpec& value, std::chrono::system_clock::time_point now) {
                    on_schedule(value, now);
                });
            if (!added) return added;
        }
    }
    schedule_service_.start();
    return Result<void>::success();
}

Result<std::size_t> AutomationRuntime::publish(TriggerEvent event) {
    return Result<std::size_t>::success(trigger_bus_.publish(std::move(event)));
}

Result<RunId> AutomationRuntime::start_profile(const std::string& profile_id, ConcurrencyPolicy policy) {
    const auto resolved = resolve_profile(config_, profile_id.empty() ? config_.active_profile : profile_id);
    if (!resolved) return Result<RunId>::failure(resolved.error().message);
    auto profile = resolved.value();
    if (!profile.enabled) return Result<RunId>::failure("profile is disabled: " + profile.id);
    if (engine_.running()) {
        if (policy == ConcurrencyPolicy::Ignore) return Result<RunId>::failure("profile is already running");
        if (policy == ConcurrencyPolicy::Restart) {
            queue_.clear();
            (void)engine_.stop(engine_.active_run_id(), "trigger restart");
        }
        queue_.push_back(profile);
        return Result<RunId>::success(engine_.active_run_id());
    }
    return engine_.start(std::move(profile));
}

void AutomationRuntime::stop() {
    schedule_service_.stop();
    schedule_service_.clear();
    trigger_bus_.clear();
    subscriptions_.clear();
    {
        std::lock_guard lock(mutex_);
        queue_.clear();
    }
    if (engine_.running()) (void)engine_.stop(engine_.active_run_id(), "runtime stopped");
    if (launcher_.joinable()) {
        launcher_.request_stop();
        launcher_.join();
    }
}

void AutomationRuntime::set_event_callback(EventCallback callback) {
    std::lock_guard lock(mutex_);
    callback_ = std::move(callback);
}

void AutomationRuntime::on_trigger(const TriggerSpec& trigger, const TriggerEvent&) {
    (void)start_profile(trigger.profile_id, trigger.concurrency);
}

void AutomationRuntime::on_schedule(const ScheduleSpec& schedule, std::chrono::system_clock::time_point) {
    (void)start_profile(schedule.profile_id, ConcurrencyPolicy::Queue);
}

void AutomationRuntime::on_run_event(const RunEvent& event) {
    EventCallback callback;
    {
        std::lock_guard lock(mutex_);
        callback = callback_;
    }
    if (callback) callback(event);
    if (event.state == EngineState::Idle && event.node_id == 0) {
        ProfileV2 next;
        bool has_next = false;
        {
            std::lock_guard lock(mutex_);
            if (!queue_.empty()) {
                next = std::move(queue_.front());
                queue_.pop_front();
                has_next = true;
            }
        }
        if (has_next) launch_when_idle(std::move(next));
    }
}

void AutomationRuntime::launch_when_idle(ProfileV2 profile) {
    if (launcher_.joinable()) launcher_.join();
    launcher_ = std::jthread([this, profile = std::move(profile)](std::stop_token token) {
        while (!token.stop_requested() && engine_.running()) std::this_thread::sleep_for(std::chrono::milliseconds(5));
        if (!token.stop_requested()) (void)engine_.start(profile);
    });
}

} // namespace autoclicker::v2
