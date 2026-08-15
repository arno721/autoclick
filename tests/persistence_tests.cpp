#include "test_api.h"

#include "persistence/config_store.h"

#include <chrono>
#include <filesystem>
#include <stdexcept>

using namespace autoclicker;

void run_persistence_tests() {
    const auto stamp = std::chrono::steady_clock::now().time_since_epoch().count();
    const auto directory = std::filesystem::temp_directory_path() / ("autoclicker-tests-" + std::to_string(stamp));
    std::filesystem::create_directories(directory);
    const auto path = directory / "config.json";

    ConfigStore store(path);
    auto config = default_config();
    config.profiles.front().name = "Round Trip";
    config.profiles.front().run_policy.loop_delay = {25, 75};
    config.profiles.front().actions.push_back(Action{ActionType::Delay, DelayPayload{250}, 2, {10, 20}});
    config.profiles.front().actions.push_back(
        Action{ActionType::Key, KeyPayload{0x41, KeyActionKind::Tap, {0x11, 0x12}}, 1, {0, 0}});
    if (const auto saved = store.save(config); !saved) {
        throw std::runtime_error(saved.error().message);
    }
    const auto loaded = store.load();
    if (!loaded) throw std::runtime_error(loaded.error().message);
    if (loaded.value() != config) throw std::runtime_error("JSON round-trip mismatch");

    const auto profile_path = directory / "profile.json";
    if (const auto exported = store.export_profile(config.profiles.front(), profile_path); !exported) {
        throw std::runtime_error(exported.error().message);
    }
    const auto imported = store.import_profile(profile_path);
    if (!imported) throw std::runtime_error(imported.error().message);
    if (imported.value() != config.profiles.front()) throw std::runtime_error("profile round-trip mismatch");

    std::filesystem::remove_all(directory);
}
