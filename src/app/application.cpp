#include "app/application.h"

#include "ui/main_window.h"
#include "persistence/v2_config_store.h"

#include <shellapi.h>

#include <windows.h>

namespace autoclicker {

Application::Application(HINSTANCE instance)
    : instance_(instance), config_(default_config()), store_(config_path()), modern_config_(),
      modern_store_(config_path()), engine_(input_) {}

Application::~Application() {
    if (instance_mutex_) {
        ReleaseMutex(instance_mutex_);
        CloseHandle(instance_mutex_);
    }
}

std::filesystem::path Application::config_path() {
    wchar_t module_path[MAX_PATH]{};
    const auto length = GetModuleFileNameW(nullptr, module_path, MAX_PATH);
    if (length == 0 || length >= MAX_PATH) {
        return std::filesystem::current_path() / "config.json";
    }
    return std::filesystem::path(module_path).parent_path() / "config.json";
}

int Application::run(int show_command) {
    instance_mutex_ = CreateMutexW(nullptr, TRUE, L"Local\\Autoclicker.SingleInstance");
    if (!instance_mutex_ || GetLastError() == ERROR_ALREADY_EXISTS) {
        if (instance_mutex_) {
            CloseHandle(instance_mutex_);
            instance_mutex_ = nullptr;
        }
        MessageBoxW(nullptr, L"連點器已經在系統匣執行。", L"連點器", MB_OK | MB_ICONINFORMATION);
        return 0;
    }

    SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);

    if (!std::filesystem::exists(store_.path())) {
        v2::ConfigStore modern_store(store_.path());
        const auto modern = modern_store.load();
        if (modern) (void)modern_store.save(modern.value());
    }
    if (const auto modern = modern_store_.load(); modern) modern_config_ = modern.value();
    const auto loaded = store_.load();
    if (loaded) {
        config_ = loaded.value();
        if (!std::filesystem::exists(store_.path())) {
            (void)store_.save(config_);
        }
    } else {
        config_ = default_config();
        (void)store_.save(config_);
    }

    window_ = std::make_unique<MainWindow>(
        instance_, config_, store_, engine_, hotkeys_,
        [this](const GlobalHotkeys& hotkeys) {
            const auto global = hotkeys_.register_all(window_->hwnd(), hotkeys);
            if (!global) return global;
            return hotkeys_.register_profile_hotkeys(window_->hwnd(), modern_config_.profiles);
        });
    const auto created = window_->create(show_command);
    if (!created) {
        MessageBoxW(nullptr, L"主視窗建立失敗。", L"連點器", MB_OK | MB_ICONERROR);
        return 1;
    }

    engine_.set_event_callback([this](const EngineEvent& event) {
        if (window_) window_->notify_engine_event(event);
    });

    const auto registered = hotkeys_.register_all(window_->hwnd(), config_.global_hotkeys);
    if (!registered) {
        MessageBoxW(window_->hwnd(), L"全域熱鍵註冊失敗，請在主視窗重新設定。",
                    L"連點器", MB_OK | MB_ICONWARNING);
    }
    const auto profile_registered = hotkeys_.register_profile_hotkeys(window_->hwnd(), modern_config_.profiles);
    if (!profile_registered) {
        MessageBoxW(window_->hwnd(), L"部分設定檔熱鍵註冊失敗，請檢查衝突矩陣。",
                    L"連點器", MB_OK | MB_ICONWARNING);
    }

    MSG message{};
    while (GetMessageW(&message, nullptr, 0, 0) > 0) {
        TranslateMessage(&message);
        DispatchMessageW(&message);
    }

    hotkeys_.unregister_all(window_->hwnd());
    engine_.stop_and_wait();
    const auto saved = store_.save(config_);
    (void)saved;
    window_.reset();
    return static_cast<int>(message.wParam);
}

} // namespace autoclicker
