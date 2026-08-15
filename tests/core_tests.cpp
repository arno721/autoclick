#include "test_api.h"

#include "core/action_engine.h"
#include "core/validation.h"

#include <chrono>
#include <mutex>
#include <stdexcept>
#include <string>
#include <thread>
#include <vector>

using namespace autoclicker;

namespace {

void expect(bool condition, const char* message) {
    if (!condition) throw std::runtime_error(message);
}

class RecordingSink final : public IInputSink {
public:
    Result<void> mouse_move(const MouseMovePayload&) override {
        std::lock_guard lock(mutex);
        events.push_back("move");
        return Result<void>::success();
    }
    Result<void> mouse_button(const MouseButtonPayload& payload) override {
        std::lock_guard lock(mutex);
        events.push_back(payload.action == MouseButtonAction::Down ? "down" : "up");
        return Result<void>::success();
    }
    Result<void> mouse_wheel(const MouseWheelPayload&) override {
        std::lock_guard lock(mutex);
        events.push_back("wheel");
        return Result<void>::success();
    }
    Result<void> key_event(const KeyPayload&) override {
        std::lock_guard lock(mutex);
        events.push_back("key");
        return Result<void>::success();
    }
    Result<void> text_input(std::string_view) override {
        std::lock_guard lock(mutex);
        events.push_back("text");
        return Result<void>::success();
    }
    void release_all() noexcept override {
        std::lock_guard lock(mutex);
        ++release_count;
    }

    std::size_t event_count() const {
        std::lock_guard lock(mutex);
        return events.size();
    }

    mutable std::mutex mutex;
    std::vector<std::string> events;
    int release_count{0};
};

bool wait_for_idle(ActionEngine& engine) {
    for (int attempt = 0; attempt < 200; ++attempt) {
        if (engine.state() == EngineState::Idle || engine.state() == EngineState::Error) return true;
        std::this_thread::sleep_for(std::chrono::milliseconds(5));
    }
    return false;
}

} // namespace

void run_core_tests() {
    const auto config = default_config();
    expect(validate(config).empty(), "default config must validate");

    auto invalid = config;
    invalid.global_hotkeys.pause_resume = invalid.global_hotkeys.start_stop;
    expect(!validate(invalid).empty(), "duplicate hotkeys must be rejected");

    RecordingSink sink;
    ActionEngine engine(sink);
    Profile profile = default_profile();
    profile.actions = {
        Action{ActionType::MouseButton, MouseButtonPayload{}, 1, {0, 0}},
        Action{ActionType::Key, KeyPayload{0x20, KeyActionKind::Tap, {}}, 1, {0, 0}},
    };
    expect(engine.start(profile).ok(), "engine should start a valid profile");
    expect(wait_for_idle(engine), "once profile should finish");
    expect(sink.event_count() == 3, "click plus key should emit three events");
    expect(sink.release_count > 0, "engine should release input state");

    sink.events.clear();
    profile.run_policy.mode = RunMode::Count;
    profile.run_policy.count = 3;
    expect(engine.start(profile).ok(), "count profile should start");
    expect(wait_for_idle(engine), "count profile should finish");
    expect(sink.event_count() == 9, "count profile event count mismatch");

    profile.run_policy.mode = RunMode::Infinite;
    profile.actions = {Action{ActionType::Delay, DelayPayload{100}, 1, {0, 0}}};
    expect(engine.start(profile).ok(), "infinite profile should start");
    std::this_thread::sleep_for(std::chrono::milliseconds(15));
    engine.toggle_pause();
    expect(engine.state() == EngineState::Paused, "engine should pause");
    engine.panic_stop();
    expect(wait_for_idle(engine), "panic stop should return to idle");
}
