#include "core/target_services.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdlib>
#include <fstream>

namespace autoclicker::v2 {

Result<bool> ConditionEvaluator::evaluate(const NodePayload& payload,
                                          const VariableTable& variables,
                                          const TargetSelector& selector) {
    const auto kind = payload.parameters.contains("condition_type")
                          ? payload.parameters.at("condition_type")
                          : std::string{"expression"};
    if (kind == "expression" || kind == "variable" || kind.empty()) {
        return evaluate_condition(payload.condition.empty() ? payload.expression : payload.condition,
                                  variables);
    }
    if (kind == "window_text" || kind == "window_state" || kind == "foreground") {
        if (!target_) return Result<bool>::failure("target resolver is not installed");
        const auto window = target_->resolve(selector);
        if (!window) return Result<bool>::failure(window.error().message);
        if (kind == "window_text") return Result<bool>::success(
            window.value().title.find(payload.text) != std::string::npos);
        if (kind == "foreground") return Result<bool>::success(window.value().foreground);
        const auto state = payload.parameters.contains("state") ? payload.parameters.at("state") : "visible";
        if (state == "minimized") return Result<bool>::success(window.value().minimized);
        if (state == "maximized") return Result<bool>::success(window.value().maximized);
        return Result<bool>::success(window.value().visible);
    }
    if (kind == "pixel_color" || kind == "pixel_range" || kind == "image_match") {
        if (!vision_) return Result<bool>::failure("vision provider is not installed");
        Rect region{0, 0, 0, 0};
        if (payload.parameters.contains("left")) region.left = std::stoi(payload.parameters.at("left"));
        if (payload.parameters.contains("top")) region.top = std::stoi(payload.parameters.at("top"));
        if (payload.parameters.contains("right")) region.right = std::stoi(payload.parameters.at("right"));
        if (payload.parameters.contains("bottom")) region.bottom = std::stoi(payload.parameters.at("bottom"));
        const auto image = vision_->capture(region);
        if (!image) return Result<bool>::failure(image.error().message);
        if (kind == "pixel_color") {
            const auto x = payload.parameters.contains("x") ? std::stoi(payload.parameters.at("x")) : 0;
            const auto y = payload.parameters.contains("y") ? std::stoi(payload.parameters.at("y")) : 0;
            const auto color = vision_->sample_color(image.value(), x, y);
            if (!color) return Result<bool>::failure(color.error().message);
            const auto wanted = Color{static_cast<std::uint8_t>(payload.integer & 0xff),
                                      static_cast<std::uint8_t>((payload.integer >> 8) & 0xff),
                                      static_cast<std::uint8_t>((payload.integer >> 16) & 0xff), 255};
            return Result<bool>::success(color.value() == wanted);
        }
        if (kind == "pixel_range") {
            const Color low{static_cast<std::uint8_t>(payload.integer & 0xff),
                            static_cast<std::uint8_t>((payload.integer >> 8) & 0xff),
                            static_cast<std::uint8_t>((payload.integer >> 16) & 0xff), 255};
            const Color high{static_cast<std::uint8_t>(static_cast<std::uint64_t>(payload.number) & 0xff),
                             static_cast<std::uint8_t>((static_cast<std::uint64_t>(payload.number) >> 8) & 0xff),
                             static_cast<std::uint8_t>((static_cast<std::uint64_t>(payload.number) >> 16) & 0xff), 255};
            return vision_->color_in_range(image.value(), low, high, payload.flag ? payload.number : 1.0);
        }
        return Result<bool>::failure("image template path must be handled by a template node");
    }
    if (kind == "time_range") {
        const auto now = std::chrono::system_clock::to_time_t(std::chrono::system_clock::now());
        std::tm local{};
#ifdef _WIN32
        localtime_s(&local, &now);
#else
        localtime_r(&now, &local);
#endif
        const auto minutes = local.tm_hour * 60 + local.tm_min;
        const auto start = payload.parameters.contains("start") ? std::stoi(payload.parameters.at("start")) : 0;
        const auto end = payload.parameters.contains("end") ? std::stoi(payload.parameters.at("end")) : 1439;
        return Result<bool>::success(minutes >= start && minutes <= end);
    }
    return Result<bool>::failure("unknown condition type: " + kind);
}

} // namespace autoclicker::v2
