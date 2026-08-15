#pragma once

#include "core/input_sink.h"
#include "core/model.h"
#include "core/result.h"

#include <atomic>
#include <condition_variable>
#include <functional>
#include <mutex>
#include <random>
#include <stop_token>
#include <thread>

namespace autoclicker {

class ActionEngine {
public:
    using EventCallback = std::function<void(const EngineEvent&)>;

    explicit ActionEngine(IInputSink& input);
    ~ActionEngine();

    ActionEngine(const ActionEngine&) = delete;
    ActionEngine& operator=(const ActionEngine&) = delete;

    Result<void> start(Profile snapshot);
    void request_stop();
    void stop_and_wait();
    void toggle_pause();
    void panic_stop();
    EngineState state() const noexcept;
    std::uint64_t completed_runs() const noexcept;
    void set_event_callback(EventCallback callback);

private:
    void run(Profile profile, std::stop_token token);
    bool should_stop(std::stop_token token) const;
    bool wait_ms(std::uint32_t milliseconds, std::stop_token token);
    bool wait_until_resumed(std::stop_token token);
    bool execute_action(const Action& action, std::size_t index, std::stop_token token);
    bool execute_payload(const Action& action, std::stop_token token);
    std::uint32_t sample_delay(const TimingRange& range);
    void emit(EngineState state, std::size_t action_index, std::string message = {});
    void finish(EngineState state, std::string message = {});

    IInputSink& input_;
    mutable std::mutex mutex_;
    std::condition_variable_any control_cv_;
    std::jthread worker_;
    EventCallback callback_;
    std::atomic<EngineState> state_{EngineState::Idle};
    std::atomic<std::uint64_t> completed_runs_{0};
    std::atomic_bool stop_requested_{false};
    std::atomic_bool panic_requested_{false};
    std::atomic_bool paused_{false};
    std::mt19937 random_{std::random_device{}()};
};

} // namespace autoclicker
