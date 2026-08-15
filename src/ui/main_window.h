#pragma once

#include "core/action_engine.h"
#include "core/model.h"
#include "persistence/config_store.h"
#include "platform/hotkey_manager.h"

#include <functional>
#include <shellapi.h>
#include <string>
#include <vector>
#include <windows.h>

namespace autoclicker {

class MainWindow {
public:
    using RebindHotkeys = std::function<Result<void>(const GlobalHotkeys&)>;

    MainWindow(HINSTANCE instance, AppConfig& config, ConfigStore& store,
               ActionEngine& engine, HotkeyManager& hotkeys, RebindHotkeys rebind_hotkeys);
    ~MainWindow();

    Result<void> create(int show_command);
    HWND hwnd() const noexcept { return window_; }
    void notify_engine_event(const EngineEvent& event);
    void handle_hotkey(int id);

private:
    static constexpr UINT WM_ENGINE_EVENT = WM_APP + 1;
    static constexpr UINT WM_TRAY_EVENT = WM_APP + 2;

    static LRESULT CALLBACK window_proc(HWND window, UINT message, WPARAM wparam, LPARAM lparam);
    LRESULT handle_message(UINT message, WPARAM wparam, LPARAM lparam);
    void create_controls();
    void layout_controls(int width, int height);
    void refresh_profiles();
    void refresh_actions();
    void refresh_fields();
    void refresh_status(const EngineEvent& event);
    void add_click_action();
    void add_key_action();
    void add_delay_action();
    void add_profile();
    void duplicate_profile();
    void delete_profile();
    void delete_action();
    void move_action(int direction);
    void apply_selected_action();
    void capture_mouse();
    void capture_key();
    void save_config();
    void apply_hotkeys();
    void export_profile();
    void import_profile();
    void start_or_stop();
    void minimize_to_tray();
    void restore_from_tray();
    void show_tray_menu();
    void show_feature_catalog();
    void install_tray_icon();
    void remove_tray_icon();
    void update_startup_setting();
    void set_status(std::wstring text);
    void show_error(const std::string& text);
    Profile* active_profile();
    const Profile* active_profile() const;
    Action* selected_action();
    std::wstring action_summary(const Action& action) const;
    static std::wstring hotkey_to_string(const Hotkey& hotkey);
    static Result<Hotkey> parse_hotkey(const std::wstring& text);
    static std::vector<std::uint16_t> parse_modifier_keys(const std::wstring& text);
    static std::wstring modifier_keys_to_string(const std::vector<std::uint16_t>& modifiers);
    static TimingRange parse_timing_range(HWND control, TimingRange fallback);
    static std::wstring timing_range_to_string(const TimingRange& range);
    static std::wstring utf8_to_wide(const std::string& text);
    static std::string wide_to_utf8(const std::wstring& text);
    int selected_profile_index() const;
    int selected_action_index() const;

    HINSTANCE instance_;
    HWND window_{nullptr};
    AppConfig& config_;
    ConfigStore& store_;
    ActionEngine& engine_;
    HotkeyManager& hotkeys_;
    RebindHotkeys rebind_hotkeys_;
    NOTIFYICONDATAW tray_icon_{};
    bool tray_installed_{false};
    bool capture_key_pending_{false};

    HWND profile_combo_{nullptr};
    HWND action_list_{nullptr};
    HWND type_combo_{nullptr};
    HWND x_edit_{nullptr};
    HWND y_edit_{nullptr};
    HWND coordinate_combo_{nullptr};
    HWND button_combo_{nullptr};
    HWND button_action_combo_{nullptr};
    HWND key_edit_{nullptr};
    HWND key_action_combo_{nullptr};
    HWND key_modifiers_edit_{nullptr};
    HWND text_edit_{nullptr};
    HWND delay_edit_{nullptr};
    HWND repeat_edit_{nullptr};
    HWND after_edit_{nullptr};
    HWND run_mode_combo_{nullptr};
    HWND run_count_edit_{nullptr};
    HWND loop_delay_edit_{nullptr};
    HWND start_hotkey_edit_{nullptr};
    HWND pause_hotkey_edit_{nullptr};
    HWND panic_hotkey_edit_{nullptr};
    HWND startup_check_{nullptr};
    HWND status_label_{nullptr};
    HWND start_button_{nullptr};
    HWND pause_button_{nullptr};
    HWND panic_button_{nullptr};
    std::vector<HWND> labels_;
};

} // namespace autoclicker
