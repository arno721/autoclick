#include "app/command_line.h"

#include "core/diagnostics.h"
#include "core/feature_registry.h"
#include "core/graph_engine.h"
#include "core/graph_tools.h"
#include "core/event_log.h"
#include "core/run_journal.h"
#include "core/run_statistics.h"
#include "core/profile_resolver.h"
#include "core/v2_validation.h"
#include "persistence/v2_config_store.h"
#include "persistence/portable_package.h"
#include "platform/win32_graph_environment.h"
#include "platform/win32_input.h"

#include <shellapi.h>
#include <windows.h>

#include <algorithm>
#include <chrono>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <sstream>
#include <streambuf>
#include <thread>
#include <vector>

namespace autoclicker {
namespace {

std::vector<std::wstring> arguments(const std::wstring& command_line) {
    int count = 0;
    auto values = CommandLineToArgvW(command_line.c_str(), &count);
    std::vector<std::wstring> result;
    if (!values) return result;
    for (int index = 0; index < count; ++index) result.emplace_back(values[index]);
    LocalFree(values);
    return result;
}

bool has(const std::vector<std::wstring>& args, const std::wstring& value) {
    return std::find(args.begin(), args.end(), value) != args.end();
}

std::wstring option(const std::vector<std::wstring>& args, const std::wstring& name,
                    std::wstring fallback = {}) {
    for (std::size_t index = 0; index + 1 < args.size(); ++index) {
        if (args[index] == name) return args[index + 1];
    }
    return fallback;
}

std::string narrow(const std::wstring& value) {
    if (value.empty()) return {};
    const auto length = WideCharToMultiByte(CP_UTF8, 0, value.data(), static_cast<int>(value.size()),
                                           nullptr, 0, nullptr, nullptr);
    if (length <= 0) return {};
    std::string result(static_cast<std::size_t>(length), '\0');
    WideCharToMultiByte(CP_UTF8, 0, value.data(), static_cast<int>(value.size()), result.data(), length,
                        nullptr, nullptr);
    return result;
}

std::uint64_t number(const std::vector<std::wstring>& args, const std::wstring& name,
                     std::uint64_t fallback) {
    try {
        const auto value = option(args, name);
        return value.empty() ? fallback : std::stoull(value);
    } catch (...) {
        return fallback;
    }
}

std::filesystem::path default_config_path() {
    wchar_t module_path[MAX_PATH]{};
    const auto length = GetModuleFileNameW(nullptr, module_path, MAX_PATH);
    return length == 0 || length >= MAX_PATH ? std::filesystem::current_path() / "config.json"
                                             : std::filesystem::path(module_path).parent_path() / "config.json";
}

void attach_console() {
    if (GetConsoleWindow() == nullptr) {
        (void)AttachConsole(ATTACH_PARENT_PROCESS);
        if (GetConsoleWindow() == nullptr) (void)AllocConsole();
    }
    if (GetConsoleWindow() != nullptr) {
        FILE* output = nullptr;
        FILE* error = nullptr;
        freopen_s(&output, "CONOUT$", "w", stdout);
        freopen_s(&error, "CONOUT$", "w", stderr);
    }
}

void print_usage() {
    std::cout << "Autoclicker v2 CLI\n"
              << "  --list-features [--config PATH]\n"
              << "  --validate | --diagnose [--config PATH]\n"
              << "  --start|--simulate [--profile ID] [--duration-ms N] [--seed N]\n"
              << "  --feature F01 [--enable|--disable] [--set key=value]\n"
              << "  --export-profile ID PATH\n"
              << "  --restore PATH | --diff --other PATH | --package PATH\n"
              << "  --import-package PATH | --export-log PATH [--filter TEXT] | --stop\n";
}

class TeeBuffer final : public std::streambuf {
public:
    TeeBuffer(std::streambuf* first, std::streambuf* second) : first_(first), second_(second) {}

protected:
    int_type overflow(int_type value) override {
        if (traits_type::eq_int_type(value, traits_type::eof())) return traits_type::not_eof(value);
        const auto a = first_->sputc(static_cast<char>(value));
        const auto b = second_->sputc(static_cast<char>(value));
        return a == traits_type::eof() || b == traits_type::eof() ? traits_type::eof() : value;
    }
    std::streamsize xsputn(const char* value, std::streamsize count) override {
        const auto first_count = first_->sputn(value, count);
        const auto second_count = second_->sputn(value, count);
        return std::min(first_count, second_count);
    }
    int sync() override { return first_->pubsync() == 0 && second_->pubsync() == 0 ? 0 : -1; }

private:
    std::streambuf* first_;
    std::streambuf* second_;
};

class CliOutputGuard {
public:
    explicit CliOutputGuard(const std::filesystem::path& path)
        : file_(path, std::ios::trunc), old_out_(std::cout.rdbuf()), old_err_(std::cerr.rdbuf()),
          tee_(old_out_, file_.rdbuf()) {
        if (file_) {
            std::cout.rdbuf(&tee_);
            std::cerr.rdbuf(&tee_);
        }
    }
    ~CliOutputGuard() {
        std::cout.flush();
        std::cerr.flush();
        std::cout.rdbuf(old_out_);
        std::cerr.rdbuf(old_err_);
    }

private:
    std::ofstream file_;
    std::streambuf* old_out_;
    std::streambuf* old_err_;
    TeeBuffer tee_;
};

Result<v2::ProfileV2> choose_profile(const v2::ConfigV2& config, const std::wstring& wanted) {
    const auto id = wanted.empty() ? config.active_profile : narrow(wanted);
    return v2::resolve_profile(config, id);
}

} // namespace

bool is_cli_request(const std::wstring& command_line) {
    const auto args = arguments(command_line);
    for (const auto& value : args) {
        if (value == L"--list-features" || value == L"--validate" || value == L"--diagnose" ||
            value == L"--start" || value == L"--simulate" || value == L"--feature" ||
            value == L"--export-profile" || value == L"--restore" || value == L"--diff" ||
            value == L"--package" || value == L"--import-package" || value == L"--export-log" || value == L"--stop" ||
            value == L"--help" || value == L"-h") return true;
    }
    return false;
}

int run_cli(HINSTANCE, const std::wstring& command_line) {
    attach_console();
    const auto args = arguments(command_line);
    if (has(args, L"--help") || has(args, L"-h")) {
        print_usage();
        return 0;
    }
    const auto config_path = std::filesystem::path(option(args, L"--config"));
    const auto path = config_path.empty() ? default_config_path() : config_path;
    const auto report_directory = path.parent_path().empty() ? std::filesystem::current_path() : path.parent_path();
    CliOutputGuard output_guard(report_directory / "cli-output.txt");
    v2::ConfigStore store(path);
    auto loaded = store.load();
    if (!loaded) {
        std::cerr << loaded.error().message << '\n';
        return 2;
    }
    auto config = loaded.value();
    v2::FeatureRegistry::ensure(config);

    if (has(args, L"--list-features")) {
        for (const auto& feature : v2::FeatureRegistry::list(config)) {
            std::cout << feature.id << "\t" << (feature.enabled ? "on" : "off") << "\t"
                      << feature.category << "\t" << feature.name << '\n';
        }
        return 0;
    }
    if (has(args, L"--validate")) {
        const auto issues = v2::validate(config);
        if (issues.empty()) { std::cout << "valid schema_version=2\n"; return 0; }
        for (const auto& issue : issues) std::cout << issue.path << ": " << issue.message << '\n';
        return 1;
    }
    if (has(args, L"--diagnose")) {
        std::cout << v2::run_diagnostics(config, path).to_text();
        return 0;
    }
    if (has(args, L"--package")) {
        const auto result = v2::export_portable_package(config, option(args, L"--package"));
        if (!result) { std::cerr << result.error().message << '\n'; return 1; }
        std::cout << "portable package exported\n";
        return 0;
    }
    if (has(args, L"--import-package")) {
        const auto imported = v2::import_portable_package(option(args, L"--import-package"));
        if (!imported) { std::cerr << imported.error().message << '\n'; return 1; }
        const auto saved = store.save(imported.value());
        if (!saved) { std::cerr << saved.error().message << '\n'; return 1; }
        std::cout << "portable package imported\n";
        return 0;
    }
    if (has(args, L"--export-log")) {
        v2::EventLog log(path.parent_path() / "events.jsonl");
        const auto destination = std::filesystem::path(option(args, L"--export-log"));
        const auto filter = narrow(option(args, L"--filter"));
        const auto result = log.export_json(destination, filter);
        if (!result) { std::cerr << result.error().message << '\n'; return 1; }
        std::cout << destination.string() << '\n';
        return 0;
    }
    if (has(args, L"--feature")) {
        const auto wide_id = option(args, L"--feature");
        const auto id = narrow(wide_id);
        if (has(args, L"--enable") || has(args, L"--disable") || !option(args, L"--set").empty()) {
            if (has(args, L"--enable") || has(args, L"--disable")) {
                const auto result = v2::FeatureRegistry::set_enabled(config, id, has(args, L"--enable"));
                if (!result) { std::cerr << result.error().message << '\n'; return 1; }
            }
            const auto setting = option(args, L"--set");
            if (!setting.empty()) {
                const auto separator = setting.find(L'=');
                if (separator == std::wstring::npos) { std::cerr << "--set requires key=value\n"; return 1; }
                const auto wide_key = setting.substr(0, separator);
                const auto wide_value = setting.substr(separator + 1);
                const auto update = v2::FeatureRegistry::set_setting(config, id,
                    narrow(wide_key), narrow(wide_value));
                if (!update) { std::cerr << update.error().message << '\n'; return 1; }
            }
            const auto saved = store.save(config);
            if (!saved) { std::cerr << saved.error().message << '\n'; return 1; }
        }
        const auto state = v2::FeatureRegistry::get(config, id);
        if (!state) { std::cerr << state.error().message << '\n'; return 1; }
        std::cout << state.value().id << "\t" << (state.value().enabled ? "on" : "off") << "\t"
                  << state.value().name << '\n';
        return 0;
    }
    if (has(args, L"--export-profile")) {
        const auto export_args = option(args, L"--export-profile");
        if (export_args.empty()) { std::cerr << "--export-profile requires profile id and path\n"; return 1; }
        const auto profile_id = narrow(export_args);
        auto export_path_text = option(args, L"--output");
        if (export_path_text.empty()) {
            const auto marker = std::find(args.begin(), args.end(), L"--export-profile");
            if (marker != args.end() && marker + 2 < args.end()) export_path_text = *(marker + 2);
        }
        if (export_path_text.empty()) export_path_text = L"profile-v2.json";
        const auto export_path = std::filesystem::path(export_path_text);
        for (const auto& profile : config.profiles) {
            if (profile.id == profile_id) {
                const auto result = store.export_profile(profile, export_path);
                if (!result) { std::cerr << result.error().message << '\n'; return 1; }
                std::cout << export_path.string() << '\n';
                return 0;
            }
        }
        std::cerr << "profile not found\n";
        return 1;
    }
    if (has(args, L"--restore")) {
        const auto result = store.restore_backup(option(args, L"--restore"));
        if (!result) { std::cerr << result.error().message << '\n'; return 1; }
        std::cout << "restored\n";
        return 0;
    }
    if (has(args, L"--diff")) {
        const auto other_path = option(args, L"--other");
        if (other_path.empty()) { std::cerr << "--diff requires --other PATH\n"; return 1; }
        v2::ConfigStore other(other_path);
        const auto right = other.load();
        if (!right) { std::cerr << right.error().message << '\n'; return 1; }
        std::cout << v2::ConfigStore::diff(config, right.value());
        return 0;
    }
    if (has(args, L"--stop")) {
        const auto window = FindWindowW(L"Autoclicker.MainWindow", nullptr);
        if (!window) { std::cerr << "running application window not found\n"; return 1; }
        PostMessageW(window, WM_APP + 100, 0, 0);
        std::cout << "stop requested\n";
        return 0;
    }
    if (has(args, L"--start") || has(args, L"--simulate")) {
        const auto profile = choose_profile(config, option(args, L"--profile"));
        if (!profile) { std::cerr << profile.error().message << '\n'; return 1; }
        std::cout << "timeline_ms=" << v2::estimate_duration_ms(profile.value().graph)
                  << " nodes=" << v2::flatten_nodes(profile.value().graph).size() << '\n';
        Win32InputSink input;
        v2::Win32GraphEnvironment environment(path.parent_path());
        v2::GraphEngine engine(input, environment);
        v2::RunJournal journal(path.parent_path() / "run-journal.jsonl");
        v2::EventLog log(path.parent_path() / "events.jsonl");
        v2::RunStatistics statistics;
        engine.set_event_callback([&](const v2::RunEvent& event) {
            statistics.observe(event);
            (void)journal.append({event.run_id, event.node_id, event.state, "event", event.message,
                                  event.timestamp_ms, 0});
            (void)log.append({event, profile.value().id});
            std::cout << "event run=" << event.run_id << " node=" << event.node_id
                      << " state=" << v2::RunJournal::state_name(event.state) << " "
                      << event.message << '\n';
        });
        const auto run_options = v2::RunOptions{has(args, L"--simulate"), true, 0, 1,
                                                 number(args, L"--seed", 0)};
        const auto started = engine.start(profile.value(), run_options);
        if (!started) { std::cerr << started.error().message << '\n'; return 1; }
        (void)journal.begin(started.value(), profile.value().id);
        std::cout << "run_id=" << started.value() << '\n';
        const auto duration = number(args, L"--duration-ms", profile.value().run_policy.mode == RunMode::Infinite ? 1000 : 60000);
        const auto deadline = std::chrono::steady_clock::now() + std::chrono::milliseconds(duration);
        while (engine.running() && std::chrono::steady_clock::now() < deadline) std::this_thread::sleep_for(std::chrono::milliseconds(10));
        if (engine.running()) (void)engine.stop(started.value(), "cli duration elapsed");
        while (engine.running()) std::this_thread::sleep_for(std::chrono::milliseconds(10));
        engine.wait();
        (void)journal.finish(started.value(), EngineState::Idle, "cli completed");
        std::cout << "completed\n";
        return 0;
    }
    print_usage();
    return 0;
}

} // namespace autoclicker
