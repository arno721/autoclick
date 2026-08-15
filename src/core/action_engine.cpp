#include "core/action_engine.h"

#include "core/validation.h"

#include <algorithm>
#include <chrono>

namespace autoclicker {

ActionEngine::ActionEngine(IInputSink& input) : input_(input) {}

ActionEngine::~ActionEngine() {
    stop_and_wait();
}

Result<void> ActionEngine::start(Profile snapshot) {
    const auto issues = validate(snapshot);
    if (!issues.empty()) {
        return Result<void>::failure(issues.front().path + ": " + issues.front().message);
    }

    if (state() != EngineState::Idle && state() != EngineState::Error) {
        return Result<void>::failure("engine is already running");
    }
    if (worker_.joinable()) {
        worker_.join();
    }

    {
        std::lock_guard lock(mutex_);
        stop_requested_ = false;
        panic_requested_ = false;
        paused_ = false;
        completed_runs_ = 0;
        state_ = EngineState::Running;
    }

    worker_ = std::jthread([this, profile = std::move(snapshot)](std::stop_token token) mutable {
        run(std::move(profile), token);
    });
    emit(EngineState::Running, 0, "started");
    return Result<void>::success();
}

void ActionEngine::request_stop() {
    {
        std::lock_guard lock(mutex_);
        stop_requested_ = true;
        panic_requested_ = false;
        paused_ = false;
        if (state_.load() == EngineState::Running || state_.load() == EngineState::Paused) {
            state_ = EngineState::Stopping;
        }
    }
    if (worker_.joinable()) {
        worker_.request_stop();
    }
    control_cv_.notify_all();
}

void ActionEngine::stop_and_wait() {
    request_stop();
    if (worker_.joinable()) {
        worker_.join();
    }
    input_.release_all();
}

void ActionEngine::toggle_pause() {
    {
        std::lock_guard lock(mutex_);
        if (state_.load() != EngineState::Running && state_.load() != EngineState::Paused) {
            return;
        }
        paused_ = !paused_;
        state_ = paused_ ? EngineState::Paused : EngineState::Running;
    }
    control_cv_.notify_all();
    emit(state(), 0, state() == EngineState::Paused ? "paused" : "resumed");
}

void ActionEngine::panic_stop() {
    {
        std::lock_guard lock(mutex_);
        panic_requested_ = true;
        stop_requested_ = true;
        paused_ = false;
        state_ = EngineState::Stopping;
    }
    if (worker_.joinable()) {
        worker_.request_stop();
    }
    control_cv_.notify_all();
}

EngineState ActionEngine::state() const noexcept {
    return state_.load();
}

std::uint64_t ActionEngine::completed_runs() const noexcept {
    return completed_runs_.load();
}

void ActionEngine::set_event_callback(EventCallback callback) {
    std::lock_guard lock(mutex_);
    callback_ = std::move(callback);
}

void ActionEngine::run(Profile profile, std::stop_token token) {
    std::uint64_t target_runs = 1;
    if (profile.run_policy.mode == RunMode::Count) {
        target_runs = profile.run_policy.count;
    }

    std::uint64_t run_number = 0;
    while (!should_stop(token) &&
           (profile.run_policy.mode == RunMode::Infinite || run_number < target_runs)) {
        for (std::size_t index = 0; index < profile.actions.size(); ++index) {
            if (!execute_action(profile.actions[index], index, token)) {
                input_.release_all();
                finish(EngineState::Idle, "stopped");
                return;
            }
        }

        ++run_number;
        completed_runs_ = run_number;
        emit(EngineState::Running, profile.actions.size(), "run completed");
        if (profile.run_policy.mode != RunMode::Infinite && run_number >= target_runs) {
            break;
        }
        if (!wait_ms(sample_delay(profile.run_policy.loop_delay), token)) {
            input_.release_all();
            finish(EngineState::Idle, "stopped");
            return;
        }
    }

    input_.release_all();
    finish(EngineState::Idle, "completed");
}

bool ActionEngine::should_stop(std::stop_token token) const {
    return token.stop_requested() || stop_requested_ || panic_requested_;
}

bool ActionEngine::wait_ms(std::uint32_t milliseconds, std::stop_token token) {
    if (milliseconds == 0) {
        return !should_stop(token);
    }
    std::unique_lock lock(mutex_);
    const bool interrupted = control_cv_.wait_for(
        lock, token, std::chrono::milliseconds(milliseconds),
        [this, &token] { return should_stop(token) || paused_; });
    const bool paused = paused_.load();
    lock.unlock();
    if (interrupted && paused && !should_stop(token)) {
        return wait_until_resumed(token);
    }
    return !should_stop(token);
}

bool ActionEngine::wait_until_resumed(std::stop_token token) {
    std::unique_lock lock(mutex_);
    control_cv_.wait(lock, token, [this, &token] { return !paused_ || should_stop(token); });
    return !should_stop(token);
}

bool ActionEngine::execute_action(const Action& action, std::size_t index, std::stop_token token) {
    emit(state(), index, "executing");
    for (std::uint32_t repeat = 0; repeat < action.repeat_count; ++repeat) {
        if (!wait_until_resumed(token) || !execute_payload(action, token)) {
            return false;
        }
        if (!wait_ms(sample_delay(action.delay_after), token)) {
            return false;
        }
    }
    return true;
}

bool ActionEngine::execute_payload(const Action& action, std::stop_token token) {
    if (action.type == ActionType::Delay) {
        return wait_ms(std::get<DelayPayload>(action.payload).ms, token);
    }

    if (action.type == ActionType::MouseButton) {
        auto payload = std::get<MouseButtonPayload>(action.payload);
        if (payload.action == MouseButtonAction::Click) {
            payload.action = MouseButtonAction::Down;
            if (!input_.mouse_button(payload)) {
                return false;
            }
            if (!wait_ms(payload.hold_ms, token)) {
                return false;
            }
            payload.action = MouseButtonAction::Up;
            return static_cast<bool>(input_.mouse_button(payload));
        }
        return static_cast<bool>(input_.mouse_button(payload));
    }

    if (action.type == ActionType::MouseMove) {
        return static_cast<bool>(input_.mouse_move(std::get<MouseMovePayload>(action.payload)));
    }
    if (action.type == ActionType::MouseWheel) {
        return static_cast<bool>(input_.mouse_wheel(std::get<MouseWheelPayload>(action.payload)));
    }
    if (action.type == ActionType::Key) {
        return static_cast<bool>(input_.key_event(std::get<KeyPayload>(action.payload)));
    }
    if (action.type == ActionType::Text) {
        return static_cast<bool>(input_.text_input(std::get<TextPayload>(action.payload).utf8));
    }
    if (action.type == ActionType::ClipboardPaste) {
        return static_cast<bool>(input_.clipboard_paste(std::get<TextPayload>(action.payload).utf8));
    }
    return false;
}

std::uint32_t ActionEngine::sample_delay(const TimingRange& range) {
    if (range.max_ms <= range.min_ms) {
        return range.min_ms;
    }
    std::uniform_int_distribution<std::uint32_t> distribution(range.min_ms, range.max_ms);
    return distribution(random_);
}

void ActionEngine::emit(EngineState state, std::size_t action_index, std::string message) {
    EventCallback callback;
    {
        std::lock_guard lock(mutex_);
        callback = callback_;
    }
    if (callback) {
        callback(EngineEvent{state, completed_runs_.load(), action_index, std::move(message)});
    }
}

void ActionEngine::finish(EngineState state, std::string message) {
    state_ = state;
    emit(state, 0, std::move(message));
}

} // namespace autoclicker
