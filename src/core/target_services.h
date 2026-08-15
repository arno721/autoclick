#pragma once

#include "core/expression.h"
#include "core/result.h"
#include "core/v2_model.h"

#include <cstdint>
#include <filesystem>
#include <string>
#include <vector>

namespace autoclicker::v2 {

struct Rect {
    std::int32_t left{0};
    std::int32_t top{0};
    std::int32_t right{0};
    std::int32_t bottom{0};
    std::int32_t width() const noexcept { return right - left; }
    std::int32_t height() const noexcept { return bottom - top; }
    bool contains(std::int32_t x, std::int32_t y) const noexcept {
        return x >= left && x < right && y >= top && y < bottom;
    }
};

struct ScreenPoint {
    std::int32_t x{0};
    std::int32_t y{0};
    bool operator==(const ScreenPoint&) const = default;
};

struct WindowInfo {
    std::uintptr_t handle{0};
    std::string title;
    std::string class_name;
    std::string process_name;
    std::uint32_t process_id{0};
    Rect window_rect;
    Rect client_rect;
    bool visible{false};
    bool minimized{false};
    bool maximized{false};
    bool foreground{false};
};

struct Color {
    std::uint8_t red{0};
    std::uint8_t green{0};
    std::uint8_t blue{0};
    std::uint8_t alpha{255};
    bool operator==(const Color&) const = default;
};

struct Screenshot {
    std::int32_t width{0};
    std::int32_t height{0};
    std::vector<std::uint8_t> rgba;
    bool empty() const noexcept { return width <= 0 || height <= 0 || rgba.empty(); }
};

struct TemplateMatch {
    bool matched{false};
    double score{0.0};
    std::int32_t x{0};
    std::int32_t y{0};
};

class TargetResolver {
public:
    virtual ~TargetResolver() = default;
    virtual Result<WindowInfo> resolve(const TargetSelector& selector) = 0;
    virtual Result<WindowInfo> reacquire(const TargetSelector& selector) = 0;
    virtual Result<void> activate(const WindowInfo& window) = 0;
    virtual Result<void> set_operation(const WindowInfo& window, WindowOperation operation,
                                       std::int32_t first, std::int32_t second) = 0;
    virtual Result<ScreenPoint> client_to_screen(const WindowInfo& window, ScreenPoint point) = 0;
    virtual Result<ScreenPoint> screen_to_client(const WindowInfo& window, ScreenPoint point) = 0;
};

class VisionProvider {
public:
    virtual ~VisionProvider() = default;
    virtual Result<Screenshot> capture(const Rect& region) = 0;
    virtual Result<void> save(const Screenshot& screenshot, const std::filesystem::path& path) = 0;
    virtual Result<Color> sample_color(const Screenshot& screenshot, std::int32_t x, std::int32_t y) = 0;
    virtual Result<Color> average_color(const Screenshot& screenshot) = 0;
    virtual Result<bool> color_in_range(const Screenshot& screenshot, Color low, Color high,
                                        double ratio = 1.0) = 0;
    virtual Result<TemplateMatch> match_template(const Screenshot& image,
                                                  const Screenshot& templ,
                                                  double threshold) = 0;
};

class ConditionEvaluator {
public:
    ConditionEvaluator(TargetResolver* target = nullptr, VisionProvider* vision = nullptr)
        : target_(target), vision_(vision) {}

    Result<bool> evaluate(const NodePayload& payload, const VariableTable& variables,
                          const TargetSelector& selector = {});

private:
    TargetResolver* target_{nullptr};
    VisionProvider* vision_{nullptr};
};

} // namespace autoclicker::v2
