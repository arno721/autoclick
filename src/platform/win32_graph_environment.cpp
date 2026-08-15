#include "platform/win32_graph_environment.h"

#include <chrono>
#include <fstream>
#include <sstream>
#include <windows.h>

namespace autoclicker::v2 {
namespace {

WindowOperation parse_operation(const std::string& value) {
    if (value == "restore") return WindowOperation::Restore;
    if (value == "minimize") return WindowOperation::Minimize;
    if (value == "maximize") return WindowOperation::Maximize;
    if (value == "move") return WindowOperation::Move;
    if (value == "resize") return WindowOperation::Resize;
    if (value == "always_on_top") return WindowOperation::AlwaysOnTop;
    return WindowOperation::Activate;
}

} // namespace

Win32GraphEnvironment::Win32GraphEnvironment(std::filesystem::path output_directory)
    : output_directory_(output_directory.empty() ? std::filesystem::current_path() : std::move(output_directory)),
      conditions_(&target_, &vision_) {}

Result<bool> Win32GraphEnvironment::evaluate_condition(const std::string& expression,
                                                       const VariableTable& variables) {
    NodePayload payload;
    payload.condition = expression;
    return conditions_.evaluate(payload, variables);
}

Result<void> Win32GraphEnvironment::window_operation(const TargetSelector& target,
                                                     const NodePayload& payload) {
    const auto window = target.reacquire ? target_.reacquire(target) : target_.resolve(target);
    if (!window) return Result<void>::failure(window.error().message);
    if (target.activate && !target_.activate(window.value())) return Result<void>::failure("target activation failed");
    const auto operation = parse_operation(payload.operation.empty() ? payload.parameters.contains("operation")
                                                                          ? payload.parameters.at("operation")
                                                                          : "activate"
                                                                      : payload.operation);
    const auto first = payload.parameters.contains("first") ? std::stoi(payload.parameters.at("first"))
                                                              : static_cast<std::int32_t>(payload.integer);
    const auto second = payload.parameters.contains("second") ? std::stoi(payload.parameters.at("second"))
                                                                 : static_cast<std::int32_t>(payload.number);
    return target_.set_operation(window.value(), operation, first, second);
}

Result<void> Win32GraphEnvironment::capture_screenshot(const TargetSelector& target,
                                                       const NodePayload& payload) {
    Rect region;
    if (target.mode == TargetMode::Client || target.mode == TargetMode::Attached ||
        !target.title_pattern.empty() || target.window_handle != 0) {
        const auto window = target_.resolve(target);
        if (window) region = target.mode == TargetMode::Client ? window.value().client_rect
                                                                : window.value().window_rect;
    }
    if (payload.parameters.contains("left")) region.left = std::stoi(payload.parameters.at("left"));
    if (payload.parameters.contains("top")) region.top = std::stoi(payload.parameters.at("top"));
    if (payload.parameters.contains("right")) region.right = std::stoi(payload.parameters.at("right"));
    if (payload.parameters.contains("bottom")) region.bottom = std::stoi(payload.parameters.at("bottom"));
    const auto image = vision_.capture(region);
    if (!image) return Result<void>::failure(image.error().message);
    const auto path = payload.path.empty() ? output_directory_ / "screenshots" / "capture.bmp"
                                           : std::filesystem::path(payload.path);
    return vision_.save(image.value(), path.is_relative() ? output_directory_ / path : path);
}

void Win32GraphEnvironment::notify(std::string_view title, std::string_view message) {
    MessageBeep(MB_ICONINFORMATION);
    std::string text(title);
    text += ": ";
    text += message;
    OutputDebugStringA((text + "\n").c_str());
}

void Win32GraphEnvironment::log(std::string_view message) {
    try {
        std::filesystem::create_directories(output_directory_);
        std::ofstream output(output_directory_ / "events.log", std::ios::app);
        output << message << '\n';
    } catch (...) {
        OutputDebugStringA((std::string(message) + "\n").c_str());
    }
}

} // namespace autoclicker::v2
