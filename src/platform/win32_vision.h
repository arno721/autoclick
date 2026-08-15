#pragma once

#include "core/target_services.h"

namespace autoclicker::v2 {

class Win32VisionProvider final : public VisionProvider {
public:
    Result<Screenshot> capture(const Rect& region) override;
    Result<void> save(const Screenshot& screenshot, const std::filesystem::path& path) override;
    Result<Color> sample_color(const Screenshot& screenshot, std::int32_t x, std::int32_t y) override;
    Result<Color> average_color(const Screenshot& screenshot) override;
    Result<bool> color_in_range(const Screenshot& screenshot, Color low, Color high,
                                double ratio = 1.0) override;
    Result<TemplateMatch> match_template(const Screenshot& image,
                                          const Screenshot& templ,
                                          double threshold) override;
};

} // namespace autoclicker::v2
