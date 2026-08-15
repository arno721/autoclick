#pragma once

#include "core/expression.h"
#include "core/input_sink.h"
#include "core/result.h"
#include "core/v2_model.h"

#include <atomic>
#include <condition_variable>
#include <functional>
#include <mutex>
#include <random>
#include <stop_token>
#include <string>
#include <string_view>
#include <thread>

namespace autoclicker::v2 {

class IGraphEnvironment {
public:
    virtual ~IGraphEnvironment() = default;
    virtual Result<bool> evaluate_condition(const std::string& expression,
                                             const VariableTable& variables) = 0;
    virtual Result<void> window_operation(const TargetSelector& target,
                                           const NodePayload& payload) = 0;
    virtual Result<void> capture_screenshot(const TargetSelector& target,
                                            const NodePayload& payload) = 0;
    virtual void notify(std::string_view title, std::string_view message) = 0;
    virtual void log(std::string_view message) = 0;
};

class DefaultGraphEnvironment final : public IGraphEnvironment {
public:
    Result<bool> evaluate_condition(const std::string& expression,
                                    const VariableTable& variables) override;
    Result<void> window_operation(const TargetSelector&, const NodePayload&) override;
    Result<void> capture_screenshot(const TargetSelector&, const NodePayload&) override;
    void notify(std::string_view, std::string_view) override {}
    void log(std::string_view) override {}
};

class GraphEngine {
public:
    using EventCallback = std::function<void(const RunEvent&)>;

    GraphEngine(IInputSink& input, IGraphEnvironment& environment);
    ~GraphEngine();

    GraphEngine(const GraphEngine&) = delete;
    GraphEngine& operator=(const GraphEngine&) = delete;

    Result<RunId> start(ProfileV2 snapshot, RunOptions options = {});
    Result<void> stop(RunId run_id, std::string reason = "stop");
    Result<void> pause(RunId run_id);
    Result<void> resume(RunId run_id);
    Result<void> simulate(ProfileV2 snapshot, SimulationOptions options = {});
    void wait();
    bool running() const noexcept;
    RunId active_run_id() const noexcept;
    void set_event_callback(EventCallback callback);

private:
    void run(RunId run_id, ProfileV2 profile, RunOptions options, std::stop_token token);
    bool execute_nodes(RunId run_id, const std::vector<ActionNode>& nodes,
                       VariableTable& variables, const ProfileV2& profile,
                       const RunOptions& options, std::stop_token token);
    bool execute_node(RunId run_id, const ActionNode& node, VariableTable& variables,
                      const ProfileV2& profile, const RunOptions& options,
                      std::stop_token token);
    bool execute_input(const Action& action, VariableTable& variables,
                       const RunOptions& options, std::stop_token token);
    bool wait_ms(std::uint32_t milliseconds, std::stop_token token);
    bool wait_until_resumed(std::stop_token token);
    bool should_stop(std::stop_token token) const;
    std::uint32_t sample_delay(const TimingRange& range);
    void emit(RunId run_id, NodeId node_id, EngineState state, std::string message);

    IInputSink& input_;
    IGraphEnvironment& environment_;
    mutable std::mutex mutex_;
    std::condition_variable_any condition_;
    std::jthread worker_;
    EventCallback callback_;
    std::atomic<RunId> next_run_id_{1};
    std::atomic<RunId> active_run_id_{0};
    std::atomic<EngineState> state_{EngineState::Idle};
    std::atomic_bool stop_requested_{false};
    std::atomic_bool paused_{false};
    std::mt19937 random_{std::random_device{}()};
};

} // namespace autoclicker::v2
