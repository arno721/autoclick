#include "core/graph_engine.h"

#include "core/v2_validation.h"

#include <algorithm>
#include <chrono>
#include <random>
#include <utility>

namespace autoclicker::v2 {

Result<bool> DefaultGraphEnvironment::evaluate_condition(const std::string& expression,
                                                         const VariableTable& variables) {
    return v2::evaluate_condition(expression, variables);
}

Result<void> DefaultGraphEnvironment::window_operation(const TargetSelector&, const NodePayload&) {
    return Result<void>::failure("window operation provider is not installed");
}

Result<void> DefaultGraphEnvironment::capture_screenshot(const TargetSelector&, const NodePayload&) {
    return Result<void>::failure("screenshot provider is not installed");
}

GraphEngine::GraphEngine(IInputSink& input, IGraphEnvironment& environment)
    : input_(input), environment_(environment) {}

GraphEngine::~GraphEngine() {
    if (active_run_id() != 0) stop(active_run_id(), "engine destroyed");
    if (worker_.joinable()) worker_.join();
    input_.release_all();
}

Result<RunId> GraphEngine::start(ProfileV2 snapshot, RunOptions options) {
    const auto issues = validate(snapshot);
    if (!issues.empty()) return Result<RunId>::failure(issues.front().path + ": " + issues.front().message);
    if (running()) return Result<RunId>::failure("a graph run is already active");
    if (worker_.joinable()) worker_.join();

    const auto run_id = next_run_id_.fetch_add(1);
    stop_requested_ = false;
    paused_ = false;
    if (options.random_seed != 0) random_.seed(static_cast<std::mt19937::result_type>(options.random_seed));
    active_run_id_ = run_id;
    state_ = EngineState::Running;
    worker_ = std::jthread([this, run_id, profile = std::move(snapshot), options](std::stop_token token) mutable {
        run(run_id, std::move(profile), options, token);
    });
    emit(run_id, 0, EngineState::Running, "graph started");
    return Result<RunId>::success(run_id);
}

Result<void> GraphEngine::stop(RunId run_id, std::string reason) {
    if (run_id == 0 || active_run_id() != run_id) return Result<void>::failure("run id is not active");
    stop_requested_ = true;
    state_ = EngineState::Stopping;
    if (worker_.joinable()) worker_.request_stop();
    condition_.notify_all();
    emit(run_id, 0, EngineState::Stopping, std::move(reason));
    return Result<void>::success();
}

Result<void> GraphEngine::pause(RunId run_id) {
    if (run_id == 0 || active_run_id() != run_id) return Result<void>::failure("run id is not active");
    paused_ = true;
    state_ = EngineState::Paused;
    condition_.notify_all();
    emit(run_id, 0, EngineState::Paused, "paused");
    return Result<void>::success();
}

Result<void> GraphEngine::resume(RunId run_id) {
    if (run_id == 0 || active_run_id() != run_id) return Result<void>::failure("run id is not active");
    paused_ = false;
    state_ = EngineState::Running;
    condition_.notify_all();
    emit(run_id, 0, EngineState::Running, "resumed");
    return Result<void>::success();
}

Result<void> GraphEngine::simulate(ProfileV2 snapshot, SimulationOptions options) {
    RunOptions run_options;
    run_options.simulation = true;
    run_options.capture_failures = false;
    if (options.emit_events) {
        set_event_callback(callback_);
    }
    const auto result = start(std::move(snapshot), run_options);
    return result ? Result<void>::success() : Result<void>::failure(result.error().message);
}

void GraphEngine::wait() {
    if (worker_.joinable()) worker_.join();
}

bool GraphEngine::running() const noexcept {
    return active_run_id() != 0 && state_.load() != EngineState::Idle;
}

RunId GraphEngine::active_run_id() const noexcept { return active_run_id_.load(); }

void GraphEngine::set_event_callback(EventCallback callback) {
    std::lock_guard lock(mutex_);
    callback_ = std::move(callback);
}

void GraphEngine::run(RunId run_id, ProfileV2 profile, RunOptions options, std::stop_token token) {
    VariableTable variables = profile.variables;
    std::uint64_t completed = 0;
    const auto max_runs = profile.run_policy.mode == RunMode::Count ? profile.run_policy.count : 1;
    while (!should_stop(token) &&
           (profile.run_policy.mode == RunMode::Infinite || completed < max_runs)) {
        if (!execute_nodes(run_id, profile.graph.root, variables, profile, options, token)) break;
        ++completed;
        if (profile.run_policy.mode != RunMode::Infinite && completed >= max_runs) break;
        if (!wait_ms(sample_delay(profile.run_policy.loop_delay), token)) break;
    }
    input_.release_all();
    state_ = EngineState::Idle;
    active_run_id_ = 0;
    emit(run_id, 0, EngineState::Idle, should_stop(token) ? "graph stopped" : "graph completed");
}

bool GraphEngine::execute_nodes(RunId run_id, const std::vector<ActionNode>& nodes,
                                VariableTable& variables, const ProfileV2& profile,
                                const RunOptions& options, std::stop_token token) {
    for (const auto& node : nodes) {
        if (should_stop(token)) return false;
        if (!wait_until_resumed(token)) return false;
        if (!execute_node(run_id, node, variables, profile, options, token)) {
            if (node.error_policy == ErrorPolicy::Skip || node.error_policy == ErrorPolicy::Continue) continue;
            if (node.error_policy == ErrorPolicy::Branch) {
                if (!execute_nodes(run_id, node.else_children, variables, profile, options, token)) return false;
                continue;
            }
            return false;
        }
    }
    return true;
}

bool GraphEngine::execute_node(RunId run_id, const ActionNode& node, VariableTable& variables,
                               const ProfileV2& profile, const RunOptions& options,
                               std::stop_token token) {
    const auto started = std::chrono::steady_clock::now();
    emit(run_id, node.id, state_.load(), "executing");
    if (!wait_ms(sample_delay(node.before_delay), token)) return false;

    bool success = true;
    switch (node.type) {
    case NodeType::Input:
        success = execute_input(node.payload.input_action, variables, options, token);
        break;
    case NodeType::Delay:
        success = wait_ms(static_cast<std::uint32_t>(std::max<std::int64_t>(0, node.payload.integer)), token);
        break;
    case NodeType::Group:
        success = execute_nodes(run_id, node.children, variables, profile, options, token);
        break;
    case NodeType::Loop: {
        const auto count = node.payload.flag ? std::uint64_t{0} : static_cast<std::uint64_t>(node.payload.integer);
        std::uint64_t iteration = 0;
        while (!should_stop(token) && (node.payload.flag || iteration < count)) {
            if (!execute_nodes(run_id, node.children, variables, profile, options, token)) {
                success = false;
                break;
            }
            ++iteration;
        }
        break;
    }
    case NodeType::Branch: {
        bool random_branch = false;
        if (const auto found = node.payload.parameters.find("random");
            found != node.payload.parameters.end()) random_branch = found->second == "true";
        const auto condition = random_branch
                                   ? Result<bool>::success(std::uniform_int_distribution<int>(0, 1)(random_) != 0)
                                   : environment_.evaluate_condition(node.payload.condition, variables);
        if (!condition) {
            success = false;
        } else {
            success = execute_nodes(run_id, condition.value() ? node.children : node.else_children,
                                    variables, profile, options, token);
        }
        break;
    }
    case NodeType::Variable: {
        const auto value = evaluate_expression(node.payload.expression, variables);
        if (!value) {
            success = false;
        } else {
            variables[node.payload.variable] = expression_to_string(value.value());
        }
        break;
    }
    case NodeType::WaitCondition: {
        const auto deadline = std::chrono::steady_clock::now() +
                              std::chrono::milliseconds(std::max<std::int64_t>(0, node.payload.integer));
        success = false;
        while (!should_stop(token) && std::chrono::steady_clock::now() <= deadline) {
            const auto condition = environment_.evaluate_condition(node.payload.condition, variables);
            if (condition && condition.value()) {
                success = true;
                break;
            }
            if (!wait_ms(25, token)) break;
        }
        break;
    }
    case NodeType::WindowOperation:
        success = static_cast<bool>(environment_.window_operation(profile.target, node.payload));
        break;
    case NodeType::Screenshot:
        success = static_cast<bool>(environment_.capture_screenshot(profile.target, node.payload));
        break;
    case NodeType::Notification:
        environment_.notify(node.payload.text, node.payload.expression);
        break;
    case NodeType::Log:
        environment_.log(node.payload.text);
        break;
    }

    if (success) success = wait_ms(sample_delay(node.after_delay), token);
    if (success && node.timeout_ms != 0) {
        const auto elapsed = std::chrono::duration_cast<std::chrono::milliseconds>(
            std::chrono::steady_clock::now() - started).count();
        if (elapsed > node.timeout_ms) success = false;
    }
    if (!success && node.error_policy == ErrorPolicy::Retry) {
        for (std::uint32_t attempt = 0; attempt < node.retry_count && !should_stop(token); ++attempt) {
            if (!wait_ms(node.retry_backoff_ms, token)) return false;
            if (execute_node(run_id, node, variables, profile, options, token)) return true;
        }
    }
    if (!success) emit(run_id, node.id, EngineState::Error, "node failed");
    return success;
}

bool GraphEngine::execute_input(const Action& action, VariableTable& variables,
                                const RunOptions& options, std::stop_token token) {
    const auto repetitions = std::max<std::uint32_t>(1, action.repeat_count);
    for (std::uint32_t repetition = 0; repetition < repetitions; ++repetition) {
        if (should_stop(token)) return false;
        if (action.type == ActionType::Delay) {
            if (!wait_ms(std::get<DelayPayload>(action.payload).ms, token)) return false;
        } else if (options.simulation) {
            if (!wait_ms(sample_delay(action.delay_after), token)) return false;
        } else if (action.type == ActionType::MouseMove) {
            if (!input_.mouse_move(std::get<MouseMovePayload>(action.payload))) return false;
        } else if (action.type == ActionType::MouseWheel) {
            if (!input_.mouse_wheel(std::get<MouseWheelPayload>(action.payload))) return false;
        } else if (action.type == ActionType::Key) {
            if (!input_.key_event(std::get<KeyPayload>(action.payload))) return false;
        } else if (action.type == ActionType::Text) {
            std::string text = std::get<TextPayload>(action.payload).utf8;
            for (std::size_t index = 0; index < text.size();) {
                if (text[index] == '$' && index + 1 < text.size() && text[index + 1] == '{') {
                    const auto end = text.find('}', index + 2);
                    if (end != std::string::npos) {
                        const auto name = text.substr(index + 2, end - index - 2);
                        const auto found = variables.find(name);
                        if (found != variables.end()) text.replace(index, end - index + 1, found->second), index += found->second.size();
                        else index = end + 1;
                        continue;
                    }
                }
                ++index;
            }
            for (const auto& [name, value] : variables) {
                const auto template_token = "{{" + name + "}}";
                std::size_t position = 0;
                while ((position = text.find(template_token, position)) != std::string::npos) {
                    text.replace(position, template_token.size(), value);
                    position += value.size();
                }
            }
            if (!input_.text_input(text)) return false;
        } else if (action.type == ActionType::ClipboardPaste) {
            if (!input_.clipboard_paste(std::get<TextPayload>(action.payload).utf8)) return false;
        } else if (action.type == ActionType::MouseButton) {
            auto payload = std::get<MouseButtonPayload>(action.payload);
            if (payload.action == MouseButtonAction::Click) {
                payload.action = MouseButtonAction::Down;
                if (!input_.mouse_button(payload)) return false;
                if (!wait_ms(payload.hold_ms, token)) return false;
                payload.action = MouseButtonAction::Up;
                if (!input_.mouse_button(payload)) return false;
            } else if (!input_.mouse_button(payload)) {
                return false;
            }
        } else {
            return false;
        }
        if (!wait_ms(sample_delay(action.delay_after), token)) return false;
    }
    return true;
}

bool GraphEngine::wait_ms(std::uint32_t milliseconds, std::stop_token token) {
    if (milliseconds == 0) return !should_stop(token);
    std::unique_lock lock(mutex_);
    const bool signaled = condition_.wait_for(lock, token, std::chrono::milliseconds(milliseconds),
                                               [this, &token] { return should_stop(token) || paused_.load(); });
    const bool paused = paused_.load();
    lock.unlock();
    return !(signaled && paused && !should_stop(token)) ? !should_stop(token) : wait_until_resumed(token);
}

bool GraphEngine::wait_until_resumed(std::stop_token token) {
    std::unique_lock lock(mutex_);
    condition_.wait(lock, token, [this, &token] { return !paused_.load() || should_stop(token); });
    return !should_stop(token);
}

bool GraphEngine::should_stop(std::stop_token token) const {
    return token.stop_requested() || stop_requested_.load();
}

std::uint32_t GraphEngine::sample_delay(const TimingRange& range) {
    if (range.max_ms <= range.min_ms) return range.min_ms;
    return std::uniform_int_distribution<std::uint32_t>(range.min_ms, range.max_ms)(random_);
}

void GraphEngine::emit(RunId run_id, NodeId node_id, EngineState state, std::string message) {
    EventCallback callback;
    {
        std::lock_guard lock(mutex_);
        callback = callback_;
    }
    if (callback) callback(RunEvent{run_id, node_id, state, std::move(message),
                                    static_cast<std::uint64_t>(
                                        std::chrono::duration_cast<std::chrono::milliseconds>(
                                            std::chrono::system_clock::now().time_since_epoch()).count())});
}

} // namespace autoclicker::v2
