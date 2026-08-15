#pragma once

#include "core/action_engine.h"
#include "core/model.h"
#include "persistence/config_store.h"
#include "persistence/v2_config_store.h"
#include "platform/hotkey_manager.h"
#include "platform/win32_input.h"

#include <filesystem>
#include <memory>

namespace autoclicker {

class MainWindow;

class Application {
public:
    explicit Application(HINSTANCE instance);
    ~Application();

    int run(int show_command);

private:
    static std::filesystem::path config_path();

    HINSTANCE instance_;
    HANDLE instance_mutex_{nullptr};
    AppConfig config_;
    ConfigStore store_;
    v2::ConfigV2 modern_config_;
    v2::ConfigStore modern_store_;
    Win32InputSink input_;
    ActionEngine engine_;
    HotkeyManager hotkeys_;
    std::unique_ptr<MainWindow> window_;
};

} // namespace autoclicker
