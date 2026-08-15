#include "ui/main_window.h"

#include "core/validation.h"
#include "core/feature_catalog.h"
#include "platform/startup_manager.h"

#include <commctrl.h>
#include <commdlg.h>
#include <shellapi.h>
#include <windowsx.h>

#include <algorithm>
#include <charconv>
#include <cwctype>
#include <memory>
#include <sstream>
#include <type_traits>

namespace autoclicker {
namespace {

enum ControlId : int {
    IDC_PROFILE = 1001,
    IDC_PROFILE_ADD,
    IDC_PROFILE_DUPLICATE,
    IDC_PROFILE_DELETE,
    IDC_PROFILE_EXPORT,
    IDC_PROFILE_IMPORT,
    IDC_ACTIONS,
    IDC_ADD_CLICK,
    IDC_ADD_KEY,
    IDC_ADD_DELAY,
    IDC_ACTION_DELETE,
    IDC_ACTION_UP,
    IDC_ACTION_DOWN,
    IDC_ACTION_APPLY,
    IDC_CAPTURE_MOUSE,
    IDC_CAPTURE_KEY,
    IDC_TYPE,
    IDC_X,
    IDC_Y,
    IDC_COORDINATE,
    IDC_BUTTON,
    IDC_BUTTON_ACTION,
    IDC_KEY,
    IDC_KEY_ACTION,
    IDC_KEY_MODIFIERS,
    IDC_TEXT,
    IDC_DELAY,
    IDC_REPEAT,
    IDC_AFTER,
    IDC_RUN_MODE,
    IDC_RUN_COUNT,
    IDC_LOOP_DELAY,
    IDC_START_HOTKEY,
    IDC_PAUSE_HOTKEY,
    IDC_PANIC_HOTKEY,
    IDC_HOTKEY_APPLY,
    IDC_STARTUP,
    IDC_SAVE,
    IDC_START,
    IDC_PAUSE,
    IDC_PANIC,
    IDC_STATUS,
    IDC_FEATURES,
};

constexpr int IDC_TRAY_SHOW = 50001;
constexpr int IDC_TRAY_START = 50002;
constexpr int IDC_TRAY_PAUSE = 50003;
constexpr int IDC_TRAY_PANIC = 50004;
constexpr int IDC_TRAY_EXIT = 50005;

HWND make_control(HWND parent, LPCWSTR class_name, LPCWSTR text, DWORD style, int id) {
    return CreateWindowExW(0, class_name, text, style, 0, 0, 0, 0, parent,
                           reinterpret_cast<HMENU>(static_cast<INT_PTR>(id)), nullptr, nullptr);
}

void set_font(HWND control) {
    if (control) {
        SendMessageW(control, WM_SETFONT,
                     reinterpret_cast<WPARAM>(GetStockObject(DEFAULT_GUI_FONT)), TRUE);
    }
}

void set_text(HWND control, const std::wstring& text) {
    SetWindowTextW(control, text.c_str());
}

std::wstring get_text(HWND control) {
    const int length = GetWindowTextLengthW(control);
    std::wstring text(static_cast<std::size_t>(length) + 1, L'\0');
    if (length > 0) GetWindowTextW(control, text.data(), length + 1);
    text.resize(static_cast<std::size_t>(length));
    return text;
}

template <typename T>
T parse_number(HWND control, T fallback) {
    const auto text = get_text(control);
    if (text.empty()) {
        return fallback;
    }
    try {
        if constexpr (std::is_signed_v<T>) {
            return static_cast<T>(std::stoll(text));
        } else {
            return static_cast<T>(std::stoull(text));
        }
    } catch (...) {
        return fallback;
    }
}

std::wstring button_name(MouseButton button) {
    switch (button) {
    case MouseButton::Left: return L"Left";
    case MouseButton::Middle: return L"Middle";
    case MouseButton::Right: return L"Right";
    case MouseButton::X1: return L"X1";
    case MouseButton::X2: return L"X2";
    }
    return L"Left";
}

std::wstring type_name(ActionType type) {
    switch (type) {
    case ActionType::MouseMove: return L"Mouse Move";
    case ActionType::MouseButton: return L"Mouse Button";
    case ActionType::MouseWheel: return L"Mouse Wheel";
    case ActionType::Key: return L"Key";
    case ActionType::Text: return L"Text";
    case ActionType::Delay: return L"Delay";
    case ActionType::ClipboardPaste: return L"Clipboard Paste";
    }
    return L"Delay";
}

} // namespace

MainWindow::MainWindow(HINSTANCE instance, AppConfig& config, ConfigStore& store,
                       ActionEngine& engine, HotkeyManager& hotkeys,
                       RebindHotkeys rebind_hotkeys)
    : instance_(instance), config_(config), store_(store), engine_(engine), hotkeys_(hotkeys),
      rebind_hotkeys_(std::move(rebind_hotkeys)) {}

MainWindow::~MainWindow() {
    remove_tray_icon();
}

Result<void> MainWindow::create(int show_command) {
    INITCOMMONCONTROLSEX common_controls{sizeof(INITCOMMONCONTROLSEX), ICC_LISTVIEW_CLASSES};
    InitCommonControlsEx(&common_controls);

    WNDCLASSEXW window_class{sizeof(WNDCLASSEXW)};
    window_class.hInstance = instance_;
    window_class.lpfnWndProc = &MainWindow::window_proc;
    window_class.lpszClassName = L"Autoclicker.MainWindow";
    window_class.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    window_class.hIcon = LoadIconW(nullptr, IDI_APPLICATION);
    window_class.hbrBackground = reinterpret_cast<HBRUSH>(COLOR_WINDOW + 1);
    if (!RegisterClassExW(&window_class) && GetLastError() != ERROR_CLASS_ALREADY_EXISTS) {
        return Result<void>::failure("unable to register main window class");
    }

    window_ = CreateWindowExW(WS_EX_APPWINDOW, window_class.lpszClassName,
                             L"C++ 可編排連點器", WS_OVERLAPPEDWINDOW,
                             CW_USEDEFAULT, CW_USEDEFAULT, 1120, 760, nullptr, nullptr,
                             instance_, this);
    if (!window_) {
        return Result<void>::failure("unable to create main window");
    }

    create_controls();
    refresh_profiles();
    refresh_actions();
    refresh_fields();
    set_text(start_hotkey_edit_, hotkey_to_string(config_.global_hotkeys.start_stop));
    set_text(pause_hotkey_edit_, hotkey_to_string(config_.global_hotkeys.pause_resume));
    set_text(panic_hotkey_edit_, hotkey_to_string(config_.global_hotkeys.panic_stop));
    Button_SetCheck(startup_check_, config_.start_with_windows ? BST_CHECKED : BST_UNCHECKED);
    install_tray_icon();

    ShowWindow(window_, show_command);
    UpdateWindow(window_);
    return Result<void>::success();
}

void MainWindow::create_controls() {
    const auto label = [this](LPCWSTR text) {
        auto control = make_control(window_, L"STATIC", text, WS_CHILD | WS_VISIBLE, 0);
        set_font(control);
        labels_.push_back(control);
        return control;
    };
    const auto button = [this](LPCWSTR text, int id) {
        auto control = make_control(window_, L"BUTTON", text,
                                    WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_PUSHBUTTON, id);
        set_font(control);
        return control;
    };
    const auto edit = [this](int id, DWORD extra = 0) {
        auto control = make_control(window_, L"EDIT", L"",
                                    WS_CHILD | WS_VISIBLE | WS_TABSTOP | WS_BORDER | ES_AUTOHSCROLL |
                                        extra,
                                    id);
        set_font(control);
        return control;
    };
    const auto combo = [this](int id) {
        auto control = make_control(window_, WC_COMBOBOXW, L"",
                                    WS_CHILD | WS_VISIBLE | WS_TABSTOP | WS_BORDER |
                                        CBS_DROPDOWNLIST | CBS_HASSTRINGS,
                                    id);
        set_font(control);
        return control;
    };

    label(L"設定檔");
    profile_combo_ = combo(IDC_PROFILE);
    button(L"新增", IDC_PROFILE_ADD);
    button(L"複製", IDC_PROFILE_DUPLICATE);
    button(L"刪除", IDC_PROFILE_DELETE);
    button(L"匯出", IDC_PROFILE_EXPORT);
    button(L"匯入", IDC_PROFILE_IMPORT);

    action_list_ = make_control(window_, WC_LISTVIEWW, L"",
                                WS_CHILD | WS_VISIBLE | WS_TABSTOP | WS_BORDER | LVS_REPORT |
                                    LVS_SINGLESEL | LVS_SHOWSELALWAYS,
                                IDC_ACTIONS);
    set_font(action_list_);
    ListView_SetExtendedListViewStyle(action_list_, LVS_EX_FULLROWSELECT | LVS_EX_GRIDLINES);
    LVCOLUMNW column{LVCF_TEXT | LVCF_WIDTH};
    column.cx = 45; column.pszText = const_cast<LPWSTR>(L"#"); ListView_InsertColumn(action_list_, 0, &column);
    column.cx = 120; column.pszText = const_cast<LPWSTR>(L"類型"); ListView_InsertColumn(action_list_, 1, &column);
    column.cx = 300; column.pszText = const_cast<LPWSTR>(L"內容"); ListView_InsertColumn(action_list_, 2, &column);
    column.cx = 70; column.pszText = const_cast<LPWSTR>(L"重複"); ListView_InsertColumn(action_list_, 3, &column);
    column.cx = 90; column.pszText = const_cast<LPWSTR>(L"後延遲"); ListView_InsertColumn(action_list_, 4, &column);

    button(L"新增點擊", IDC_ADD_CLICK);
    button(L"新增按鍵", IDC_ADD_KEY);
    button(L"新增延遲", IDC_ADD_DELAY);
    button(L"刪除動作", IDC_ACTION_DELETE);
    button(L"上移", IDC_ACTION_UP);
    button(L"下移", IDC_ACTION_DOWN);
    button(L"套用動作", IDC_ACTION_APPLY);
    button(L"擷取座標", IDC_CAPTURE_MOUSE);
    button(L"擷取按鍵", IDC_CAPTURE_KEY);

    label(L"動作類型"); type_combo_ = combo(IDC_TYPE);
    for (const auto& text : {L"Mouse Move", L"Mouse Button", L"Mouse Wheel", L"Key", L"Text", L"Delay", L"Clipboard Paste"}) {
        ComboBox_AddString(type_combo_, text);
    }
    label(L"X / Delta"); x_edit_ = edit(IDC_X);
    label(L"Y"); y_edit_ = edit(IDC_Y);
    coordinate_combo_ = combo(IDC_COORDINATE);
    ComboBox_AddString(coordinate_combo_, L"Absolute");
    ComboBox_AddString(coordinate_combo_, L"Relative");
    label(L"滑鼠按鍵"); button_combo_ = combo(IDC_BUTTON);
    for (const auto& text : {L"Left", L"Middle", L"Right", L"X1", L"X2"}) ComboBox_AddString(button_combo_, text);
    label(L"滑鼠事件"); button_action_combo_ = combo(IDC_BUTTON_ACTION);
    for (const auto& text : {L"Click", L"Down", L"Up"}) ComboBox_AddString(button_action_combo_, text);
    label(L"Virtual Key"); key_edit_ = edit(IDC_KEY);
    label(L"按鍵事件"); key_action_combo_ = combo(IDC_KEY_ACTION);
    for (const auto& text : {L"Tap", L"Down", L"Up"}) ComboBox_AddString(key_action_combo_, text);
    label(L"修飾鍵"); key_modifiers_edit_ = edit(IDC_KEY_MODIFIERS);
    label(L"文字"); text_edit_ = edit(IDC_TEXT);
    label(L"延遲/滾輪"); delay_edit_ = edit(IDC_DELAY);
    label(L"重複"); repeat_edit_ = edit(IDC_REPEAT);
    label(L"後延遲"); after_edit_ = edit(IDC_AFTER);

    label(L"執行模式"); run_mode_combo_ = combo(IDC_RUN_MODE);
    ComboBox_AddString(run_mode_combo_, L"Once");
    ComboBox_AddString(run_mode_combo_, L"Count");
    ComboBox_AddString(run_mode_combo_, L"Infinite");
    label(L"次數"); run_count_edit_ = edit(IDC_RUN_COUNT);
    label(L"循環延遲"); loop_delay_edit_ = edit(IDC_LOOP_DELAY);

    label(L"啟停熱鍵"); start_hotkey_edit_ = edit(IDC_START_HOTKEY);
    label(L"暫停熱鍵"); pause_hotkey_edit_ = edit(IDC_PAUSE_HOTKEY);
    label(L"緊急中止"); panic_hotkey_edit_ = edit(IDC_PANIC_HOTKEY);
    button(L"套用熱鍵", IDC_HOTKEY_APPLY);
    startup_check_ = make_control(window_, L"BUTTON", L"開機啟動",
                                  WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_AUTOCHECKBOX, IDC_STARTUP);
    set_font(startup_check_);
    button(L"保存設定", IDC_SAVE);
    button(L"F01-F100 功能", IDC_FEATURES);
    start_button_ = button(L"開始", IDC_START);
    pause_button_ = button(L"暫停", IDC_PAUSE);
    panic_button_ = button(L"緊急中止", IDC_PANIC);
    status_label_ = label(L"狀態：待命");
}

void MainWindow::layout_controls(int width, int height) {
    (void)height;
    auto move = [](HWND control, int x, int y, int w, int h) {
        if (control) MoveWindow(control, x, y, w, h, TRUE);
    };
    move(profile_combo_, 70, 10, 220, 24);
    move(GetDlgItem(window_, IDC_PROFILE_ADD), 300, 10, 56, 24);
    move(GetDlgItem(window_, IDC_PROFILE_DUPLICATE), 360, 10, 56, 24);
    move(GetDlgItem(window_, IDC_PROFILE_DELETE), 420, 10, 56, 24);
    move(GetDlgItem(window_, IDC_PROFILE_EXPORT), 480, 10, 56, 24);
    move(GetDlgItem(window_, IDC_PROFILE_IMPORT), 540, 10, 56, 24);

    const int list_width = std::max(480, width * 57 / 100);
    move(action_list_, 10, 45, list_width, 335);
    const int right = list_width + 25;
    const int right_width = std::max(350, width - right - 12);
    move(type_combo_, right + 105, 45, 150, 180);
    move(x_edit_, right + 105, 75, 105, 24);
    move(y_edit_, right + 270, 75, 105, 24);
    move(coordinate_combo_, right + 105, 105, 150, 180);
    move(button_combo_, right + 105, 135, 120, 180);
    move(button_action_combo_, right + 270, 135, 120, 180);
    move(key_edit_, right + 105, 165, 105, 24);
    move(key_action_combo_, right + 270, 165, 120, 180);
    move(key_modifiers_edit_, right + 105, 195, right_width - 115, 24);
    move(text_edit_, right + 105, 225, right_width - 115, 24);
    move(delay_edit_, right + 105, 255, 105, 24);
    move(repeat_edit_, right + 105, 285, 105, 24);
    move(after_edit_, right + 270, 285, 105, 24);
    move(GetDlgItem(window_, IDC_ACTION_APPLY), right + 105, 320, 105, 26);
    move(GetDlgItem(window_, IDC_CAPTURE_MOUSE), right + 220, 320, 105, 26);
    move(GetDlgItem(window_, IDC_CAPTURE_KEY), right + 335, 320, 105, 26);

    const int button_y = 390;
    move(GetDlgItem(window_, IDC_ADD_CLICK), 10, button_y, 80, 26);
    move(GetDlgItem(window_, IDC_ADD_KEY), 95, button_y, 80, 26);
    move(GetDlgItem(window_, IDC_ADD_DELAY), 180, button_y, 80, 26);
    move(GetDlgItem(window_, IDC_ACTION_DELETE), 265, button_y, 80, 26);
    move(GetDlgItem(window_, IDC_ACTION_UP), 350, button_y, 55, 26);
    move(GetDlgItem(window_, IDC_ACTION_DOWN), 410, button_y, 55, 26);

    move(run_mode_combo_, 105, 435, 120, 180);
    move(run_count_edit_, 290, 435, 90, 24);
    move(loop_delay_edit_, 470, 435, 120, 24);
    move(start_hotkey_edit_, 105, 470, 150, 24);
    move(pause_hotkey_edit_, 105, 500, 150, 24);
    move(panic_hotkey_edit_, 105, 530, 150, 24);
    move(GetDlgItem(window_, IDC_HOTKEY_APPLY), 270, 500, 100, 26);
    move(startup_check_, 650, 435, 100, 24);
    move(GetDlgItem(window_, IDC_SAVE), 400, 470, 100, 26);
    move(GetDlgItem(window_, IDC_FEATURES), 510, 470, 145, 26);
    move(start_button_, 520, 435, 90, 30);
    move(pause_button_, 620, 435, 90, 30);
    move(panic_button_, 720, 435, 105, 30);
    move(status_label_, 400, 530, std::max(300, width - 410), 40);

    const std::vector<POINT> label_positions = {
        {10, 13}, {right, 48}, {right, 78}, {right + 165, 78}, {right, 138},
        {right + 165, 138}, {right, 168}, {right + 165, 168}, {right, 198},
        {right, 228}, {right, 258}, {right, 288}, {right + 165, 288},
        {10, 438}, {240, 438}, {400, 438}, {10, 473}, {10, 503}, {10, 533}, {400, 530},
    };
    for (std::size_t index = 0; index < labels_.size() && index < label_positions.size(); ++index) {
        const int label_width = index == 0 ? 55 : 100;
        MoveWindow(labels_[index], label_positions[index].x, label_positions[index].y,
                   label_width, 22, TRUE);
    }
}

void MainWindow::refresh_profiles() {
    const auto selected = selected_profile_index();
    ComboBox_ResetContent(profile_combo_);
    int target = 0;
    for (std::size_t i = 0; i < config_.profiles.size(); ++i) {
        ComboBox_AddString(profile_combo_, utf8_to_wide(config_.profiles[i].name).c_str());
        if (config_.profiles[i].id == config_.active_profile) target = static_cast<int>(i);
    }
    if (config_.profiles.empty()) return;
    if (selected >= 0 && selected < static_cast<int>(config_.profiles.size()) &&
        config_.profiles[selected].id == config_.active_profile) {
        target = selected;
    }
    ComboBox_SetCurSel(profile_combo_, target);
    config_.active_profile = config_.profiles[target].id;
}

void MainWindow::refresh_actions() {
    ListView_DeleteAllItems(action_list_);
    const auto* profile = active_profile();
    if (!profile) return;
    for (std::size_t i = 0; i < profile->actions.size(); ++i) {
        const auto& action = profile->actions[i];
        LVITEMW item{LVIF_TEXT};
        const auto number = std::to_wstring(i + 1);
        item.iItem = static_cast<int>(i);
        item.pszText = const_cast<LPWSTR>(number.c_str());
        ListView_InsertItem(action_list_, &item);
        const auto type = type_name(action.type);
        ListView_SetItemText(action_list_, static_cast<int>(i), 1, const_cast<LPWSTR>(type.c_str()));
        const auto summary = action_summary(action);
        ListView_SetItemText(action_list_, static_cast<int>(i), 2, const_cast<LPWSTR>(summary.c_str()));
        const auto repeat = std::to_wstring(action.repeat_count);
        ListView_SetItemText(action_list_, static_cast<int>(i), 3, const_cast<LPWSTR>(repeat.c_str()));
        const auto after = std::to_wstring(action.delay_after.min_ms);
        ListView_SetItemText(action_list_, static_cast<int>(i), 4, const_cast<LPWSTR>(after.c_str()));
    }
    if (!profile->actions.empty()) {
        ListView_SetItemState(action_list_, 0, LVIS_SELECTED | LVIS_FOCUSED,
                              LVIS_SELECTED | LVIS_FOCUSED);
    }
}

void MainWindow::refresh_fields() {
    const auto* action = selected_action();
    if (!action) return;
    ComboBox_SetCurSel(type_combo_, static_cast<int>(action->type));
    set_text(x_edit_, L"0");
    set_text(y_edit_, L"0");
    set_text(delay_edit_, L"0");
    set_text(repeat_edit_, std::to_wstring(action->repeat_count));
    set_text(after_edit_, timing_range_to_string(action->delay_after));
    set_text(key_modifiers_edit_, L"");
    ComboBox_SetCurSel(coordinate_combo_, 0);
    ComboBox_SetCurSel(button_combo_, 0);
    ComboBox_SetCurSel(button_action_combo_, 0);
    ComboBox_SetCurSel(key_action_combo_, 0);
    set_text(key_edit_, L"0");
    set_text(text_edit_, L"");

    if (const auto* mouse_move = std::get_if<MouseMovePayload>(&action->payload)) {
        set_text(x_edit_, std::to_wstring(mouse_move->x));
        set_text(y_edit_, std::to_wstring(mouse_move->y));
        ComboBox_SetCurSel(coordinate_combo_, mouse_move->coordinate == CoordinateMode::Relative ? 1 : 0);
    } else if (const auto* mouse_button = std::get_if<MouseButtonPayload>(&action->payload)) {
        ComboBox_SetCurSel(button_combo_, static_cast<int>(mouse_button->button));
        const int action_index = mouse_button->action == MouseButtonAction::Click
                                     ? 0
                                     : mouse_button->action == MouseButtonAction::Down ? 1 : 2;
        ComboBox_SetCurSel(button_action_combo_, action_index);
        set_text(delay_edit_, std::to_wstring(mouse_button->hold_ms));
    } else if (const auto* mouse_wheel = std::get_if<MouseWheelPayload>(&action->payload)) {
        set_text(x_edit_, std::to_wstring(mouse_wheel->delta));
    } else if (const auto* key = std::get_if<KeyPayload>(&action->payload)) {
        set_text(key_edit_, std::to_wstring(key->virtual_key));
        set_text(key_modifiers_edit_, modifier_keys_to_string(key->modifiers));
        const int action_index = key->action == KeyActionKind::Tap
                                     ? 0
                                     : key->action == KeyActionKind::Down ? 1 : 2;
        ComboBox_SetCurSel(key_action_combo_, action_index);
    } else if (const auto* text = std::get_if<TextPayload>(&action->payload)) {
        set_text(text_edit_, utf8_to_wide(text->utf8));
    } else if (const auto* delay = std::get_if<DelayPayload>(&action->payload)) {
        set_text(delay_edit_, std::to_wstring(delay->ms));
    }

    const auto* profile = active_profile();
    if (profile) {
        ComboBox_SetCurSel(run_mode_combo_, profile->run_policy.mode == RunMode::Count
                                               ? 1
                                               : profile->run_policy.mode == RunMode::Infinite ? 2 : 0);
        set_text(run_count_edit_, std::to_wstring(profile->run_policy.count));
        set_text(loop_delay_edit_, timing_range_to_string(profile->run_policy.loop_delay));
    }
}

void MainWindow::refresh_status(const EngineEvent& event) {
    std::wstring state;
    switch (event.state) {
    case EngineState::Idle: state = L"待命"; break;
    case EngineState::Running: state = L"執行中"; break;
    case EngineState::Paused: state = L"已暫停"; break;
    case EngineState::Stopping: state = L"停止中"; break;
    case EngineState::Error: state = L"錯誤"; break;
    }
    set_status(L"狀態：" + state + L"｜完成次數：" + std::to_wstring(event.completed_runs) +
               L"｜" + utf8_to_wide(event.message));
    set_text(start_button_, event.state == EngineState::Idle ? L"開始" : L"停止");
    set_text(pause_button_, event.state == EngineState::Paused ? L"繼續" : L"暫停");
}

void MainWindow::add_click_action() {
    auto* profile = active_profile();
    if (!profile) return;
    POINT point{};
    GetCursorPos(&point);
    profile->actions.push_back(Action{ActionType::MouseMove,
                                      MouseMovePayload{point.x, point.y, CoordinateMode::Absolute}, 1, {0, 0}});
    profile->actions.push_back(Action{ActionType::MouseButton, MouseButtonPayload{}, 1, {0, 0}});
    refresh_actions();
    ListView_SetItemState(action_list_, static_cast<int>(profile->actions.size() - 1),
                          LVIS_SELECTED | LVIS_FOCUSED, LVIS_SELECTED | LVIS_FOCUSED);
    refresh_fields();
}

void MainWindow::add_key_action() {
    auto* profile = active_profile();
    if (!profile) return;
    profile->actions.push_back(Action{ActionType::Key, KeyPayload{VK_SPACE, KeyActionKind::Tap, {}}, 1, {0, 0}});
    refresh_actions();
    ListView_SetItemState(action_list_, static_cast<int>(profile->actions.size() - 1),
                          LVIS_SELECTED | LVIS_FOCUSED, LVIS_SELECTED | LVIS_FOCUSED);
    refresh_fields();
}

void MainWindow::add_delay_action() {
    auto* profile = active_profile();
    if (!profile) return;
    profile->actions.push_back(Action{ActionType::Delay, DelayPayload{100}, 1, {0, 0}});
    refresh_actions();
    ListView_SetItemState(action_list_, static_cast<int>(profile->actions.size() - 1),
                          LVIS_SELECTED | LVIS_FOCUSED, LVIS_SELECTED | LVIS_FOCUSED);
    refresh_fields();
}

void MainWindow::add_profile() {
    const auto id = "profile-" + std::to_string(config_.profiles.size() + 1);
    Profile profile = default_profile();
    profile.id = id;
    profile.name = "Profile " + std::to_string(config_.profiles.size() + 1);
    config_.profiles.push_back(std::move(profile));
    config_.active_profile = id;
    refresh_profiles();
    refresh_actions();
    refresh_fields();
}

void MainWindow::duplicate_profile() {
    const auto* source = active_profile();
    if (!source) return;
    Profile copy = *source;
    copy.id = "profile-" + std::to_string(config_.profiles.size() + 1);
    copy.name += " Copy";
    config_.profiles.push_back(std::move(copy));
    config_.active_profile = config_.profiles.back().id;
    refresh_profiles();
    refresh_actions();
    refresh_fields();
}

void MainWindow::delete_profile() {
    if (config_.profiles.size() <= 1) {
        show_error("至少保留一個設定檔");
        return;
    }
    const auto index = selected_profile_index();
    if (index < 0 || index >= static_cast<int>(config_.profiles.size())) return;
    config_.profiles.erase(config_.profiles.begin() + index);
    config_.active_profile = config_.profiles.front().id;
    refresh_profiles();
    refresh_actions();
    refresh_fields();
}

void MainWindow::delete_action() {
    auto* profile = active_profile();
    const auto index = selected_action_index();
    if (!profile || index < 0 || index >= static_cast<int>(profile->actions.size())) return;
    profile->actions.erase(profile->actions.begin() + index);
    if (profile->actions.empty()) profile->actions.push_back(Action{ActionType::Delay, DelayPayload{100}, 1, {0, 0}});
    refresh_actions();
    const auto next = std::min(index, static_cast<int>(profile->actions.size()) - 1);
    ListView_SetItemState(action_list_, next, LVIS_SELECTED | LVIS_FOCUSED, LVIS_SELECTED | LVIS_FOCUSED);
    refresh_fields();
}

void MainWindow::move_action(int direction) {
    auto* profile = active_profile();
    const auto index = selected_action_index();
    if (!profile || index < 0 || index >= static_cast<int>(profile->actions.size())) return;
    const auto target = index + direction;
    if (target < 0 || target >= static_cast<int>(profile->actions.size())) return;
    std::swap(profile->actions[index], profile->actions[target]);
    refresh_actions();
    ListView_SetItemState(action_list_, target, LVIS_SELECTED | LVIS_FOCUSED, LVIS_SELECTED | LVIS_FOCUSED);
    refresh_fields();
}

void MainWindow::apply_selected_action() {
    auto* action = selected_action();
    if (!action) return;
    const auto type = static_cast<ActionType>(ComboBox_GetCurSel(type_combo_));
    action->type = type;
    action->repeat_count = std::max<std::uint32_t>(1, parse_number<std::uint32_t>(repeat_edit_, 1));
    action->delay_after = parse_timing_range(after_edit_, action->delay_after);
    switch (type) {
    case ActionType::MouseMove:
        action->payload = MouseMovePayload{parse_number<std::int32_t>(x_edit_, 0),
                                           parse_number<std::int32_t>(y_edit_, 0),
                                           ComboBox_GetCurSel(coordinate_combo_) == 1
                                               ? CoordinateMode::Relative
                                               : CoordinateMode::Absolute};
        break;
    case ActionType::MouseButton:
        action->payload = MouseButtonPayload{
            static_cast<MouseButton>(std::max(0, ComboBox_GetCurSel(button_combo_))),
            ComboBox_GetCurSel(button_action_combo_) == 1
                ? MouseButtonAction::Down
                : ComboBox_GetCurSel(button_action_combo_) == 2 ? MouseButtonAction::Up
                                                                 : MouseButtonAction::Click,
            parse_number<std::uint32_t>(delay_edit_, 0)};
        break;
    case ActionType::MouseWheel:
        action->payload = MouseWheelPayload{parse_number<std::int32_t>(x_edit_, 120)};
        break;
    case ActionType::Key:
        action->payload = KeyPayload{
            parse_number<std::uint16_t>(key_edit_, VK_SPACE),
            ComboBox_GetCurSel(key_action_combo_) == 1
                ? KeyActionKind::Down
                : ComboBox_GetCurSel(key_action_combo_) == 2 ? KeyActionKind::Up : KeyActionKind::Tap,
            parse_modifier_keys(get_text(key_modifiers_edit_))};
        break;
    case ActionType::Text:
        action->payload = TextPayload{wide_to_utf8(get_text(text_edit_))};
        break;
    case ActionType::Delay:
        action->payload = DelayPayload{parse_number<std::uint32_t>(delay_edit_, 100)};
        break;
    case ActionType::ClipboardPaste:
        action->payload = TextPayload{wide_to_utf8(get_text(text_edit_))};
        break;
    }
    refresh_actions();
    set_status(L"動作已套用");
}

void MainWindow::capture_mouse() {
    POINT point{};
    GetCursorPos(&point);
    auto* action = selected_action();
    if (action && action->type == ActionType::MouseMove) {
        action->payload = MouseMovePayload{point.x, point.y, CoordinateMode::Absolute};
    } else if (auto* profile = active_profile()) {
        const auto insert_at = selected_action_index() < 0
                                   ? profile->actions.size()
                                   : static_cast<std::size_t>(selected_action_index());
        profile->actions.insert(profile->actions.begin() + static_cast<std::ptrdiff_t>(insert_at),
                                Action{ActionType::MouseMove,
                                       MouseMovePayload{point.x, point.y, CoordinateMode::Absolute}, 1, {0, 0}});
    }
    refresh_actions();
    refresh_fields();
    set_status(L"已擷取目前游標座標");
}

void MainWindow::capture_key() {
    capture_key_pending_ = true;
    SetFocus(window_);
    set_status(L"請按下要擷取的按鍵，Esc 取消");
}

void MainWindow::save_config() {
    apply_selected_action();
    if (auto* profile = active_profile()) {
        const auto mode = ComboBox_GetCurSel(run_mode_combo_);
        profile->run_policy.mode = mode == 1 ? RunMode::Count : mode == 2 ? RunMode::Infinite : RunMode::Once;
        profile->run_policy.count = std::max<std::uint64_t>(1, parse_number<std::uint64_t>(run_count_edit_, 1));
        profile->run_policy.loop_delay = parse_timing_range(loop_delay_edit_, profile->run_policy.loop_delay);
    }

    GlobalHotkeys hotkeys;
    const auto start = parse_hotkey(get_text(start_hotkey_edit_));
    const auto pause = parse_hotkey(get_text(pause_hotkey_edit_));
    const auto panic = parse_hotkey(get_text(panic_hotkey_edit_));
    if (!start || !pause || !panic) {
        show_error("熱鍵格式錯誤，範例：Ctrl+Alt+F6");
        return;
    }
    hotkeys.start_stop = start.value();
    hotkeys.pause_resume = pause.value();
    hotkeys.panic_stop = panic.value();
    const auto rebind = rebind_hotkeys_(hotkeys);
    if (!rebind) {
        show_error(rebind.error().message);
        return;
    }
    config_.global_hotkeys = hotkeys;
    config_.start_with_windows = Button_GetCheck(startup_check_) == BST_CHECKED;
    config_.minimize_to_tray = true;
    update_startup_setting();
    const auto result = store_.save(config_);
    if (!result) {
        show_error(result.error().message);
        return;
    }
    set_status(L"設定已保存：" + utf8_to_wide(store_.path().string()));
}

void MainWindow::apply_hotkeys() {
    save_config();
}

void MainWindow::export_profile() {
    const auto* profile = active_profile();
    if (!profile) return;
    wchar_t path[MAX_PATH] = L"profile.json";
    OPENFILENAMEW dialog{sizeof(OPENFILENAMEW)};
    dialog.hwndOwner = window_;
    dialog.lpstrFilter = L"JSON (*.json)\0*.json\0All files (*.*)\0*.*\0";
    dialog.lpstrFile = path;
    dialog.nMaxFile = MAX_PATH;
    dialog.Flags = OFN_OVERWRITEPROMPT | OFN_PATHMUSTEXIST;
    if (!GetSaveFileNameW(&dialog)) return;
    const auto result = store_.export_profile(*profile, path);
    if (!result) show_error(result.error().message);
    else set_status(L"設定檔已匯出");
}

void MainWindow::import_profile() {
    wchar_t path[MAX_PATH]{};
    OPENFILENAMEW dialog{sizeof(OPENFILENAMEW)};
    dialog.hwndOwner = window_;
    dialog.lpstrFilter = L"JSON (*.json)\0*.json\0All files (*.*)\0*.*\0";
    dialog.lpstrFile = path;
    dialog.nMaxFile = MAX_PATH;
    dialog.Flags = OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST;
    if (!GetOpenFileNameW(&dialog)) return;
    const auto result = store_.import_profile(path);
    if (!result) {
        show_error(result.error().message);
        return;
    }
    auto profile = result.value();
    profile.id = "profile-" + std::to_string(config_.profiles.size() + 1);
    config_.profiles.push_back(std::move(profile));
    config_.active_profile = config_.profiles.back().id;
    refresh_profiles();
    refresh_actions();
    refresh_fields();
    set_status(L"設定檔已匯入");
}

void MainWindow::start_or_stop() {
    if (engine_.state() == EngineState::Running || engine_.state() == EngineState::Paused) {
        engine_.request_stop();
        return;
    }
    apply_selected_action();
    if (auto* profile = active_profile()) {
        const auto mode = ComboBox_GetCurSel(run_mode_combo_);
        profile->run_policy.mode = mode == 1 ? RunMode::Count : mode == 2 ? RunMode::Infinite : RunMode::Once;
        profile->run_policy.count = std::max<std::uint64_t>(1, parse_number<std::uint64_t>(run_count_edit_, 1));
        profile->run_policy.loop_delay = parse_timing_range(loop_delay_edit_, profile->run_policy.loop_delay);
        const auto result = engine_.start(*profile);
        if (!result) show_error(result.error().message);
    }
}

void MainWindow::minimize_to_tray() {
    install_tray_icon();
    ShowWindow(window_, SW_HIDE);
}

void MainWindow::restore_from_tray() {
    ShowWindow(window_, SW_SHOW);
    ShowWindow(window_, SW_RESTORE);
    SetForegroundWindow(window_);
}

void MainWindow::show_tray_menu() {
    POINT point{};
    GetCursorPos(&point);
    HMENU menu = CreatePopupMenu();
    AppendMenuW(menu, MF_STRING, IDC_TRAY_SHOW, L"顯示主視窗");
    AppendMenuW(menu, MF_STRING, IDC_TRAY_START, L"開始/停止");
    AppendMenuW(menu, MF_STRING, IDC_TRAY_PAUSE, L"暫停/繼續");
    AppendMenuW(menu, MF_STRING, IDC_TRAY_PANIC, L"緊急中止");
    AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(menu, MF_STRING, IDC_TRAY_EXIT, L"退出");
    SetForegroundWindow(window_);
    TrackPopupMenu(menu, TPM_RIGHTBUTTON, point.x, point.y, 0, window_, nullptr);
    DestroyMenu(menu);
}

void MainWindow::install_tray_icon() {
    if (tray_installed_) return;
    tray_icon_.cbSize = sizeof(NOTIFYICONDATAW);
    tray_icon_.hWnd = window_;
    tray_icon_.uID = 1;
    tray_icon_.uFlags = NIF_MESSAGE | NIF_ICON | NIF_TIP;
    tray_icon_.uCallbackMessage = WM_TRAY_EVENT;
    tray_icon_.hIcon = LoadIconW(nullptr, IDI_APPLICATION);
    wcscpy_s(tray_icon_.szTip, L"C++ 可編排連點器");
    tray_installed_ = Shell_NotifyIconW(NIM_ADD, &tray_icon_) == TRUE;
}

void MainWindow::remove_tray_icon() {
    if (tray_installed_) {
        Shell_NotifyIconW(NIM_DELETE, &tray_icon_);
        tray_installed_ = false;
    }
}

void MainWindow::update_startup_setting() {
    const auto result = set_start_with_windows(config_.start_with_windows);
    if (!result) set_status(utf8_to_wide(result.error().message));
}

void MainWindow::set_status(std::wstring text) {
    set_text(status_label_, std::move(text));
}

void MainWindow::show_error(const std::string& text) {
    MessageBoxW(window_, utf8_to_wide(text).c_str(), L"連點器", MB_OK | MB_ICONERROR);
}

void MainWindow::show_feature_catalog() {
    std::ostringstream output;
    output << "schema v2｜100 項可編排功能\n\n";
    for (const auto& feature : v2::kFeatureCatalog) {
        output << feature.id << "  [" << feature.category << "] " << feature.name << '\n';
    }
    MessageBoxW(window_, utf8_to_wide(output.str()).c_str(), L"F01-F100 功能目錄",
                MB_OK | MB_ICONINFORMATION);
}

Profile* MainWindow::active_profile() {
    const auto index = selected_profile_index();
    if (index < 0 || index >= static_cast<int>(config_.profiles.size())) return nullptr;
    return &config_.profiles[index];
}

const Profile* MainWindow::active_profile() const {
    const auto index = selected_profile_index();
    if (index < 0 || index >= static_cast<int>(config_.profiles.size())) return nullptr;
    return &config_.profiles[index];
}

Action* MainWindow::selected_action() {
    auto* profile = active_profile();
    const auto index = selected_action_index();
    if (!profile || index < 0 || index >= static_cast<int>(profile->actions.size())) return nullptr;
    return &profile->actions[index];
}

std::wstring MainWindow::action_summary(const Action& action) const {
    std::wstringstream out;
    if (const auto* mouse_move = std::get_if<MouseMovePayload>(&action.payload)) {
        out << L"(" << mouse_move->x << L", " << mouse_move->y << L")";
    } else if (const auto* mouse_button = std::get_if<MouseButtonPayload>(&action.payload)) {
        out << button_name(mouse_button->button) << L" "
            << (mouse_button->action == MouseButtonAction::Click ? L"Click" :
                mouse_button->action == MouseButtonAction::Down ? L"Down" : L"Up");
    } else if (const auto* mouse_wheel = std::get_if<MouseWheelPayload>(&action.payload)) {
        out << mouse_wheel->delta;
    } else if (const auto* key = std::get_if<KeyPayload>(&action.payload)) {
        out << L"VK_" << key->virtual_key;
    } else if (const auto* text = std::get_if<TextPayload>(&action.payload)) {
        out << utf8_to_wide(text->utf8);
    } else if (const auto* delay = std::get_if<DelayPayload>(&action.payload)) {
        out << delay->ms << L" ms";
    }
    return out.str();
}

std::wstring MainWindow::hotkey_to_string(const Hotkey& hotkey) {
    std::wstring result;
    if (hotkey.modifiers & HotkeyCtrl) result += L"Ctrl+";
    if (hotkey.modifiers & HotkeyAlt) result += L"Alt+";
    if (hotkey.modifiers & HotkeyShift) result += L"Shift+";
    if (hotkey.modifiers & HotkeyWin) result += L"Win+";
    if (hotkey.virtual_key >= VK_F1 && hotkey.virtual_key <= VK_F24) {
        result += L"F" + std::to_wstring(hotkey.virtual_key - VK_F1 + 1);
    } else if (hotkey.virtual_key >= L'A' && hotkey.virtual_key <= L'Z') {
        result += static_cast<wchar_t>(hotkey.virtual_key);
    } else if (hotkey.virtual_key >= L'0' && hotkey.virtual_key <= L'9') {
        result += static_cast<wchar_t>(hotkey.virtual_key);
    } else if (hotkey.virtual_key == VK_SPACE) {
        result += L"Space";
    } else if (hotkey.virtual_key == VK_ESCAPE) {
        result += L"Esc";
    } else {
        result += L"VK_" + std::to_wstring(hotkey.virtual_key);
    }
    return result;
}

Result<Hotkey> MainWindow::parse_hotkey(const std::wstring& text) {
    Hotkey hotkey{};
    std::size_t begin = 0;
    while (begin < text.size()) {
        const auto end = text.find(L'+', begin);
        std::wstring token = text.substr(begin, end == std::wstring::npos ? end : end - begin);
        while (!token.empty() && std::iswspace(token.front())) token.erase(token.begin());
        while (!token.empty() && std::iswspace(token.back())) token.pop_back();
        std::transform(token.begin(), token.end(), token.begin(), [](wchar_t c) { return std::towupper(c); });
        if (token == L"CTRL" || token == L"CONTROL") hotkey.modifiers |= HotkeyCtrl;
        else if (token == L"ALT") hotkey.modifiers |= HotkeyAlt;
        else if (token == L"SHIFT") hotkey.modifiers |= HotkeyShift;
        else if (token == L"WIN" || token == L"WINDOWS") hotkey.modifiers |= HotkeyWin;
        else if (token == L"SPACE") hotkey.virtual_key = VK_SPACE;
        else if (token == L"ESC" || token == L"ESCAPE") hotkey.virtual_key = VK_ESCAPE;
        else if (token.size() >= 2 && token[0] == L'F') {
            try {
                const auto number = std::stoul(token.substr(1));
                if (number < 1 || number > 24) return Result<Hotkey>::failure("invalid function key");
                hotkey.virtual_key = static_cast<std::uint16_t>(VK_F1 + number - 1);
            } catch (...) {
                return Result<Hotkey>::failure("invalid function key");
            }
        } else {
            try {
                std::wstring numeric = token;
                if (numeric.rfind(L"VK_", 0) == 0) numeric = numeric.substr(3);
                int base = numeric.rfind(L"0X", 0) == 0 ? 16 : 10;
                hotkey.virtual_key = static_cast<std::uint16_t>(std::stoul(numeric, nullptr, base));
            } catch (...) {
                if (token.size() == 1 && std::iswalnum(token[0])) {
                    hotkey.virtual_key = static_cast<std::uint16_t>(token[0]);
                } else {
                    return Result<Hotkey>::failure("unknown hotkey token");
                }
            }
        }
        if (end == std::wstring::npos) break;
        begin = end + 1;
    }
    return hotkey.virtual_key == 0 ? Result<Hotkey>::failure("virtual key is required")
                                   : Result<Hotkey>::success(hotkey);
}

std::vector<std::uint16_t> MainWindow::parse_modifier_keys(const std::wstring& text) {
    std::vector<std::uint16_t> modifiers;
    std::size_t begin = 0;
    while (begin < text.size()) {
        const auto end = text.find_first_of(L"+,", begin);
        std::wstring token = text.substr(begin, end == std::wstring::npos ? end : end - begin);
        while (!token.empty() && std::iswspace(token.front())) token.erase(token.begin());
        while (!token.empty() && std::iswspace(token.back())) token.pop_back();
        std::transform(token.begin(), token.end(), token.begin(), [](wchar_t c) { return std::towupper(c); });
        std::uint16_t key = 0;
        if (token == L"CTRL" || token == L"CONTROL") key = VK_CONTROL;
        else if (token == L"ALT") key = VK_MENU;
        else if (token == L"SHIFT") key = VK_SHIFT;
        else if (token == L"WIN" || token == L"WINDOWS") key = VK_LWIN;
        if (key != 0 && std::find(modifiers.begin(), modifiers.end(), key) == modifiers.end()) {
            modifiers.push_back(key);
        }
        if (end == std::wstring::npos) break;
        begin = end + 1;
    }
    return modifiers;
}

std::wstring MainWindow::modifier_keys_to_string(const std::vector<std::uint16_t>& modifiers) {
    std::wstring result;
    for (const auto key : modifiers) {
        std::wstring name;
        if (key == VK_CONTROL) name = L"Ctrl";
        else if (key == VK_MENU) name = L"Alt";
        else if (key == VK_SHIFT) name = L"Shift";
        else if (key == VK_LWIN || key == VK_RWIN) name = L"Win";
        else continue;
        if (!result.empty()) result += L"+";
        result += name;
    }
    return result;
}

TimingRange MainWindow::parse_timing_range(HWND control, TimingRange fallback) {
    const auto text = get_text(control);
    if (text.empty()) return fallback;
    const auto separator = text.find(L'-');
    try {
        if (separator == std::wstring::npos) {
            const auto value = static_cast<std::uint32_t>(std::stoull(text));
            return {value, value};
        }
        const auto minimum = static_cast<std::uint32_t>(std::stoull(text.substr(0, separator)));
        const auto maximum = static_cast<std::uint32_t>(std::stoull(text.substr(separator + 1)));
        return {minimum, maximum};
    } catch (...) {
        return fallback;
    }
}

std::wstring MainWindow::timing_range_to_string(const TimingRange& range) {
    if (range.min_ms == range.max_ms) return std::to_wstring(range.min_ms);
    return std::to_wstring(range.min_ms) + L"-" + std::to_wstring(range.max_ms);
}

std::wstring MainWindow::utf8_to_wide(const std::string& text) {
    if (text.empty()) return {};
    const int length = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, text.data(),
                                          static_cast<int>(text.size()), nullptr, 0);
    if (length <= 0) return {};
    std::wstring result(static_cast<std::size_t>(length), L'\0');
    MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, text.data(), static_cast<int>(text.size()),
                        result.data(), length);
    return result;
}

std::string MainWindow::wide_to_utf8(const std::wstring& text) {
    if (text.empty()) return {};
    const int length = WideCharToMultiByte(CP_UTF8, 0, text.data(), static_cast<int>(text.size()),
                                          nullptr, 0, nullptr, nullptr);
    if (length <= 0) return {};
    std::string result(static_cast<std::size_t>(length), '\0');
    WideCharToMultiByte(CP_UTF8, 0, text.data(), static_cast<int>(text.size()), result.data(), length,
                        nullptr, nullptr);
    return result;
}

int MainWindow::selected_profile_index() const {
    const auto index = ComboBox_GetCurSel(profile_combo_);
    if (index != CB_ERR) return index;
    for (std::size_t i = 0; i < config_.profiles.size(); ++i) {
        if (config_.profiles[i].id == config_.active_profile) return static_cast<int>(i);
    }
    return config_.profiles.empty() ? -1 : 0;
}

int MainWindow::selected_action_index() const {
    return ListView_GetNextItem(action_list_, -1, LVNI_SELECTED);
}

void MainWindow::notify_engine_event(const EngineEvent& event) {
    if (!window_) return;
    auto* copy = new EngineEvent(event);
    if (!PostMessageW(window_, WM_ENGINE_EVENT, 0, reinterpret_cast<LPARAM>(copy))) {
        delete copy;
    }
}

void MainWindow::handle_hotkey(int id) {
    switch (id) {
    case HotkeyManager::StartStopId: start_or_stop(); break;
    case HotkeyManager::PauseResumeId: engine_.toggle_pause(); break;
    case HotkeyManager::PanicStopId: engine_.panic_stop(); break;
    default:
        if (const auto* trigger = hotkeys_.profile_trigger(id); trigger && !trigger->profile_id.empty()) {
            config_.active_profile = trigger->profile_id;
            refresh_profiles();
            refresh_actions();
            refresh_fields();
            if (trigger->hotkey_mode == v2::HotkeyMode::Toggle ||
                trigger->hotkey_mode == v2::HotkeyMode::OneShot ||
                trigger->hotkey_mode == v2::HotkeyMode::Hold) {
                start_or_stop();
            }
        }
        break;
    }
}

LRESULT CALLBACK MainWindow::window_proc(HWND window, UINT message, WPARAM wparam, LPARAM lparam) {
    MainWindow* self = reinterpret_cast<MainWindow*>(GetWindowLongPtrW(window, GWLP_USERDATA));
    if (message == WM_NCCREATE) {
        const auto* create = reinterpret_cast<CREATESTRUCTW*>(lparam);
        self = static_cast<MainWindow*>(create->lpCreateParams);
        SetWindowLongPtrW(window, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(self));
        self->window_ = window;
    }
    return self ? self->handle_message(message, wparam, lparam)
                : DefWindowProcW(window, message, wparam, lparam);
}

LRESULT MainWindow::handle_message(UINT message, WPARAM wparam, LPARAM lparam) {
    switch (message) {
    case WM_APP + 100:
        engine_.request_stop();
        set_status(L"已收到命令列停止要求");
        return 0;
    case WM_SIZE:
        if (wparam == SIZE_MINIMIZED && config_.minimize_to_tray) {
            minimize_to_tray();
        } else {
            RECT rect{};
            GetClientRect(window_, &rect);
            layout_controls(rect.right - rect.left, rect.bottom - rect.top);
        }
        return 0;
    case WM_COMMAND: {
        const auto id = LOWORD(wparam);
        const auto notification = HIWORD(wparam);
        if (id == IDC_PROFILE && notification == CBN_SELCHANGE) {
            const auto index = selected_profile_index();
            if (index >= 0 && index < static_cast<int>(config_.profiles.size())) {
                config_.active_profile = config_.profiles[index].id;
                refresh_actions();
                refresh_fields();
            }
        } else if (id == IDC_ACTIONS && notification == LBN_SELCHANGE) {
            refresh_fields();
        } else {
            switch (id) {
            case IDC_PROFILE_ADD: add_profile(); break;
            case IDC_PROFILE_DUPLICATE: duplicate_profile(); break;
            case IDC_PROFILE_DELETE: delete_profile(); break;
            case IDC_PROFILE_EXPORT: export_profile(); break;
            case IDC_PROFILE_IMPORT: import_profile(); break;
            case IDC_ADD_CLICK: add_click_action(); break;
            case IDC_ADD_KEY: add_key_action(); break;
            case IDC_ADD_DELAY: add_delay_action(); break;
            case IDC_ACTION_DELETE: delete_action(); break;
            case IDC_ACTION_UP: move_action(-1); break;
            case IDC_ACTION_DOWN: move_action(1); break;
            case IDC_ACTION_APPLY: apply_selected_action(); break;
            case IDC_CAPTURE_MOUSE: capture_mouse(); break;
            case IDC_CAPTURE_KEY: capture_key(); break;
            case IDC_HOTKEY_APPLY: apply_hotkeys(); break;
            case IDC_SAVE: save_config(); break;
            case IDC_FEATURES: show_feature_catalog(); break;
            case IDC_START: start_or_stop(); break;
            case IDC_PAUSE: engine_.toggle_pause(); break;
            case IDC_PANIC: engine_.panic_stop(); break;
            case IDC_TRAY_SHOW: restore_from_tray(); break;
            case IDC_TRAY_START: start_or_stop(); break;
            case IDC_TRAY_PAUSE: engine_.toggle_pause(); break;
            case IDC_TRAY_PANIC: engine_.panic_stop(); break;
            case IDC_TRAY_EXIT: DestroyWindow(window_); break;
            default: break;
            }
        }
        return 0;
    }
    case WM_NOTIFY:
        if (reinterpret_cast<NMHDR*>(lparam)->idFrom == IDC_ACTIONS &&
            reinterpret_cast<NMHDR*>(lparam)->code == LVN_ITEMCHANGED) {
            refresh_fields();
        }
        return 0;
    case WM_HOTKEY:
        handle_hotkey(static_cast<int>(wparam));
        return 0;
    case WM_KEYDOWN:
        if (capture_key_pending_) {
            if (wparam == VK_ESCAPE) {
                capture_key_pending_ = false;
                set_status(L"已取消按鍵擷取");
            } else if (auto* action = selected_action(); action && action->type == ActionType::Key) {
                auto payload = std::get<KeyPayload>(action->payload);
                payload.virtual_key = static_cast<std::uint16_t>(wparam);
                action->payload = payload;
                capture_key_pending_ = false;
                refresh_actions();
                refresh_fields();
                set_status(L"已擷取按鍵");
            }
            return 0;
        }
        break;
    case WM_CLOSE:
        if (config_.minimize_to_tray) {
            minimize_to_tray();
            return 0;
        }
        DestroyWindow(window_);
        return 0;
    case WM_DESTROY:
        remove_tray_icon();
        PostQuitMessage(0);
        return 0;
    case WM_ENGINE_EVENT: {
        std::unique_ptr<EngineEvent> event(reinterpret_cast<EngineEvent*>(lparam));
        if (event) refresh_status(*event);
        return 0;
    }
    case WM_TRAY_EVENT:
        if (lparam == WM_LBUTTONDBLCLK) restore_from_tray();
        else if (lparam == WM_RBUTTONUP) show_tray_menu();
        return 0;
    }
    return DefWindowProcW(window_, message, wparam, lparam);
}

} // namespace autoclicker
