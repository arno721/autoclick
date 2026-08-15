#include "test_api.h"

#include "core/feature_catalog.h"
#include "core/feature_registry.h"
#include "core/automation_runtime.h"
#include "core/autosave.h"
#include "core/event_log.h"
#include "core/graph_history.h"
#include "core/graph_engine.h"
#include "core/profile_resolver.h"
#include "core/run_journal.h"
#include "core/schedule_service.h"
#include "core/trigger_bus.h"
#include "core/variable_store.h"
#include "core/v2_validation.h"
#include "persistence/v2_codec.h"
#include "persistence/v2_config_store.h"
#include "persistence/json_codec.h"

#include <chrono>
#include <atomic>
#include <filesystem>
#include <fstream>
#include <mutex>
#include <nlohmann/json.hpp>
#include <stdexcept>
#include <string>
#include <thread>
#include <vector>

using namespace autoclicker;
using namespace autoclicker::v2;

namespace {

void expect(bool condition, const char* message) {
    if (!condition) throw std::runtime_error(message);
}

class Sink final : public IInputSink {
public:
    Result<void> mouse_move(const MouseMovePayload&) override { record("move"); return Result<void>::success(); }
    Result<void> mouse_button(const MouseButtonPayload& value) override {
        record(value.action == MouseButtonAction::Down ? "down" : value.action == MouseButtonAction::Up ? "up" : "click");
        return Result<void>::success();
    }
    Result<void> mouse_wheel(const MouseWheelPayload&) override { record("wheel"); return Result<void>::success(); }
    Result<void> key_event(const KeyPayload&) override { record("key"); return Result<void>::success(); }
    Result<void> text_input(std::string_view) override { record("text"); return Result<void>::success(); }
    void release_all() noexcept override { std::lock_guard lock(mutex); ++releases; }
    std::size_t count() const { std::lock_guard lock(mutex); return events.size(); }
    void record(std::string event) { std::lock_guard lock(mutex); events.push_back(std::move(event)); }
    mutable std::mutex mutex;
    std::vector<std::string> events;
    int releases{0};
};

bool wait_idle(GraphEngine& engine) {
    for (int index = 0; index < 200; ++index) {
        if (!engine.running()) return true;
        std::this_thread::sleep_for(std::chrono::milliseconds(2));
    }
    return false;
}

} // namespace

void run_v2_tests() {
    expect(kFeatureCatalog.size() == 100, "feature catalog must contain exactly 100 entries");

    auto profile = migrate_profile(default_profile());
    profile.name = "v2 round trip";
    profile.variables["counter"] = "1";
    ActionNode variable;
    variable.id = 2;
    variable.type = NodeType::Variable;
    variable.payload.variable = "counter";
    variable.payload.expression = "counter + 2";
    profile.graph.root.push_back(variable);
    auto input = make_input_node(3, Action{ActionType::Text, TextPayload{"${counter}"}, 2, {3, 3}});
    input.label = "templated text";
    input.timeout_ms = 1000;
    profile.graph.root.push_back(input);
    profile.graph.next_id = 4;
    profile.tags = {"demo", "v2"};
    TriggerSpec trigger;
    trigger.id = "hotkey-a";
    trigger.hotkey = {HotkeyNone, 0x78};
    trigger.debounce_ms = 50;
    trigger.cooldown_ms = 100;
    profile.triggers.push_back(trigger);

    ConfigV2 config;
    config.profiles.push_back(profile);
    config.active_profile = profile.id;
    FeatureRegistry::ensure(config);
    const auto json = nlohmann::json(config);
    const auto round_trip = json.get<ConfigV2>();
    expect(round_trip == config, "v2 JSON round trip mismatch");

    auto invalid = profile;
    invalid.graph.root.front().id = 0;
    expect(!validate(invalid).empty(), "v2 invalid node must be rejected");

    VariableStore variables({{"counter", "2"}});
    expect(variables.assign_expression("counter", "counter + 3").ok(), "variable expression assignment failed");
    expect(variables.get("counter").value() == "5", "variable expression result mismatch");
    expect(variables.substitute("value=${counter}") == "value=5", "variable substitution mismatch");

    TriggerBus bus;
    std::size_t trigger_count = 0;
    const auto subscription = bus.subscribe(trigger,
        [&](const TriggerSpec&, const TriggerEvent&) { ++trigger_count; });
    expect(subscription.ok(), "trigger subscription failed");
    TriggerEvent event{TriggerType::Hotkey, "", "", 1000};
    expect(bus.publish(event) == 1, "first trigger should dispatch");
    event.timestamp_ms = 1020;
    expect(bus.publish(event) == 0, "debounce should suppress trigger");
    event.timestamp_ms = 1200;
    expect(bus.publish(event) == 1 && trigger_count == 2, "cooldown trigger should dispatch later");

    ScheduleService schedules;
    std::size_t schedule_count = 0;
    ScheduleSpec interval;
    interval.id = "interval";
    interval.type = ScheduleType::Interval;
    interval.interval_ms = 100;
    expect(schedules.add(interval, [&](const ScheduleSpec&, auto) { ++schedule_count; }).ok(), "schedule add failed");
    const auto now = std::chrono::system_clock::now();
    expect(schedules.tick(now) == 1, "interval schedule first tick failed");
    expect(schedules.tick(now + std::chrono::milliseconds(50)) == 0, "interval schedule fired too early");
    expect(schedules.tick(now + std::chrono::milliseconds(101)) == 1 && schedule_count == 2,
           "interval schedule second tick failed");

    Sink sink;
    DefaultGraphEnvironment environment;
    GraphEngine engine(sink, environment);
    profile.run_policy.mode = RunMode::Count;
    profile.run_policy.count = 2;
    profile.graph.root = {make_input_node(1, Action{ActionType::MouseButton, MouseButtonPayload{}, 2, {0, 0}})};
    expect(engine.start(profile, RunOptions{true, false, 0, 1, 1234}).ok(), "graph engine did not start");
    expect(wait_idle(engine), "graph engine did not finish");
    expect(sink.count() == 0 && sink.releases > 0, "simulation must not send input and must release state");

    const auto stamp = std::chrono::steady_clock::now().time_since_epoch().count();
    const auto directory = std::filesystem::temp_directory_path() / ("autoclicker-v2-tests-" + std::to_string(stamp));
    std::filesystem::create_directories(directory);
    RunJournal journal(directory / "journal.jsonl");
    expect(journal.begin(7, "default").ok(), "journal begin failed");
    expect(journal.finish(7, EngineState::Idle, "done").ok(), "journal finish failed");
    expect(journal.recover_incomplete().value().empty(), "finished run should not be recovered");

    ConfigStore store(directory / "config.json");
    expect(store.save(config).ok(), "v2 config save failed");
    expect(store.save(config).ok(), "v2 config second save failed");
    const auto loaded = store.load();
    expect(loaded && loaded.value() == config, "v2 config load mismatch");
    expect(!store.list_backups().empty(), "versioned backup should be created");
    expect(ConfigStore::diff(config, loaded.value()).empty(), "equal config diff should be empty");

    const auto legacy_path = directory / "legacy.json";
    AppConfig legacy = default_config();
    legacy.profiles.front().actions.push_back(Action{ActionType::Delay, DelayPayload{17}, 1, {0, 0}});
    {
        std::ofstream output(legacy_path, std::ios::trunc);
        output << nlohmann::json(legacy).dump(2);
    }
    v2::ConfigStore migration_store(legacy_path);
    const auto migrated = migration_store.load();
    expect(migrated && migrated.value().schema_version == 2, "v1 migration did not produce v2");
    expect(migrated.value().profiles.front().graph.root.size() == 2, "v1 action order was not migrated");
    bool migration_backup = false;
    for (const auto& item : std::filesystem::directory_iterator(directory)) {
        if (item.path().filename().string().find("legacy.json.v1-backup-") == 0) migration_backup = true;
    }
    expect(migration_backup, "v1 migration backup was not created");

    GraphHistory history(2);
    history.reset(profile.graph);
    auto changed = profile.graph;
    changed.next_id = 99;
    history.commit(changed);
    expect(history.can_undo() && history.undo().value().next_id == profile.graph.next_id,
           "graph undo failed");
    expect(history.can_redo() && history.redo().value().next_id == 99, "graph redo failed");

    EventLog event_log(directory / "events.jsonl");
    expect(event_log.append({{1, 2, EngineState::Running, "event message", 10}, "default"}).ok(),
           "event log append failed");
    expect(event_log.read("message").value().size() == 1, "event log filter failed");
    expect(event_log.export_csv(directory / "events.csv").ok(), "event log CSV export failed");

    AutosaveService autosave;
    std::atomic_int autosave_count{0};
    autosave.request([&] { ++autosave_count; }, std::chrono::milliseconds(15));
    std::this_thread::sleep_for(std::chrono::milliseconds(35));
    expect(autosave_count == 1, "debounced autosave did not fire exactly once");
    autosave.cancel();

    ConfigV2 inherited = config;
    auto child = profile;
    child.id = "child";
    child.name = "Child";
    child.parent_id = profile.id;
    child.variables["child_only"] = "yes";
    inherited.profiles.push_back(child);
    expect(resolve_profile(inherited, "child").value().variables.contains("counter"),
           "profile inheritance did not preserve parent variables");

    ConfigV2 runtime_config;
    auto runtime_profile = migrate_profile(default_profile());
    runtime_profile.triggers.push_back(TriggerSpec{"run", TriggerType::Hotkey, {},
                                                    {HotkeyNone, 0x78}, HotkeyMode::OneShot,
                                                    0, 0, ConcurrencyPolicy::Ignore, {}, runtime_profile.id, true});
    runtime_config.profiles.push_back(runtime_profile);
    runtime_config.active_profile = runtime_profile.id;
    Sink runtime_sink;
    DefaultGraphEnvironment runtime_environment;
    AutomationRuntime runtime(runtime_sink, runtime_environment);
    expect(runtime.load(runtime_config).ok(), "automation runtime load failed");
    expect(runtime.publish({TriggerType::Hotkey, "", "", 1000}).ok(), "automation runtime publish failed");
    for (int index = 0; index < 100 && runtime.engine().running(); ++index) {
        std::this_thread::sleep_for(std::chrono::milliseconds(2));
    }
    runtime.engine().wait();
    expect(runtime_sink.count() > 0, "automation runtime did not start profile");
    runtime.stop();
    std::filesystem::remove_all(directory);
}
