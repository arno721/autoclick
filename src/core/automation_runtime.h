#pragma once

#include "core/graph_engine.h"
#include "core/schedule_service.h"
#include "core/trigger_bus.h"

#include <deque>
#include <functional>
#include <map>
#include <mutex>
#include <stop_token>
#include <thread>
#include <vector>

namespace autoclicker::v2 {

class AutomationRuntime {
public:
    using EventCallback = std::function<void(const RunEvent&)>;

    AutomationRuntime(IInputSink& input, IGraphEnvironment& environment);
    ~AutomationRuntime();

    Result<void> load(ConfigV2 config);
    Result<std::size_t> publish(TriggerEvent event);
    Result<RunId> start_profile(const std::string& profile_id,
                                ConcurrencyPolicy policy = ConcurrencyPolicy::Ignore);
    void stop();
    void set_event_callback(EventCallback callback);
    GraphEngine& engine() noexcept { return engine_; }
    TriggerBus& trigger_bus() noexcept { return trigger_bus_; }
    ScheduleService& schedule_service() noexcept { return schedule_service_; }

private:
    void on_trigger(const TriggerSpec& trigger, const TriggerEvent& event);
    void on_schedule(const ScheduleSpec& schedule, std::chrono::system_clock::time_point);
    void on_run_event(const RunEvent& event);
    void launch_when_idle(ProfileV2 profile);

    IInputSink& input_;
    IGraphEnvironment& environment_;
    GraphEngine engine_;
    TriggerBus trigger_bus_;
    ScheduleService schedule_service_;
    ConfigV2 config_;
    std::vector<TriggerSubscriptionId> subscriptions_;
    std::deque<ProfileV2> queue_;
    std::mutex mutex_;
    EventCallback callback_;
    std::jthread launcher_;
};

} // namespace autoclicker::v2
