#include "platform/win32_vision.h"

#include <algorithm>
#include <cmath>
#include <fstream>
#include <windows.h>

namespace autoclicker::v2 {
namespace {

std::size_t pixel_offset(const Screenshot& image, std::int32_t x, std::int32_t y) {
    return (static_cast<std::size_t>(y) * static_cast<std::size_t>(image.width) +
            static_cast<std::size_t>(x)) * 4;
}

bool within(Color value, Color low, Color high) {
    return value.red >= low.red && value.red <= high.red &&
           value.green >= low.green && value.green <= high.green &&
           value.blue >= low.blue && value.blue <= high.blue;
}

} // namespace

Result<Screenshot> Win32VisionProvider::capture(const Rect& requested) {
    Rect region = requested;
    if (region.right <= region.left || region.bottom <= region.top) {
        region.left = GetSystemMetrics(SM_XVIRTUALSCREEN);
        region.top = GetSystemMetrics(SM_YVIRTUALSCREEN);
        region.right = region.left + GetSystemMetrics(SM_CXVIRTUALSCREEN);
        region.bottom = region.top + GetSystemMetrics(SM_CYVIRTUALSCREEN);
    }
    const auto width = region.width();
    const auto height = region.height();
    if (width <= 0 || height <= 0) return Result<Screenshot>::failure("invalid capture region");
    const auto screen = GetDC(nullptr);
    if (!screen) return Result<Screenshot>::failure("GetDC failed");
    const auto memory = CreateCompatibleDC(screen);
    const auto bitmap = CreateCompatibleBitmap(screen, width, height);
    if (!memory || !bitmap) {
        if (bitmap) DeleteObject(bitmap);
        if (memory) DeleteDC(memory);
        ReleaseDC(nullptr, screen);
        return Result<Screenshot>::failure("unable to create screenshot bitmap");
    }
    const auto previous = SelectObject(memory, bitmap);
    const auto copied = BitBlt(memory, 0, 0, width, height, screen, region.left, region.top, SRCCOPY | CAPTUREBLT);
    Screenshot result{width, height, std::vector<std::uint8_t>(static_cast<std::size_t>(width) * height * 4)};
    BITMAPINFO info{};
    info.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    info.bmiHeader.biWidth = width;
    info.bmiHeader.biHeight = -height;
    info.bmiHeader.biPlanes = 1;
    info.bmiHeader.biBitCount = 32;
    info.bmiHeader.biCompression = BI_RGB;
    const auto read = copied && GetDIBits(memory, bitmap, 0, static_cast<UINT>(height), result.rgba.data(),
                                           &info, DIB_RGB_COLORS) == height;
    SelectObject(memory, previous);
    DeleteObject(bitmap);
    DeleteDC(memory);
    ReleaseDC(nullptr, screen);
    if (!read) return Result<Screenshot>::failure("GetDIBits failed");
    for (std::size_t index = 0; index + 3 < result.rgba.size(); index += 4) {
        std::swap(result.rgba[index], result.rgba[index + 2]);
    }
    return Result<Screenshot>::success(std::move(result));
}

Result<void> Win32VisionProvider::save(const Screenshot& screenshot, const std::filesystem::path& path) {
    if (screenshot.empty()) return Result<void>::failure("cannot save empty screenshot");
    try {
        if (!path.parent_path().empty()) std::filesystem::create_directories(path.parent_path());
        BITMAPFILEHEADER file{};
        BITMAPINFOHEADER info{};
        info.biSize = sizeof(BITMAPINFOHEADER);
        info.biWidth = screenshot.width;
        info.biHeight = -screenshot.height;
        info.biPlanes = 1;
        info.biBitCount = 32;
        info.biCompression = BI_RGB;
        file.bfType = 0x4D42;
        file.bfOffBits = sizeof(BITMAPFILEHEADER) + sizeof(BITMAPINFOHEADER);
        file.bfSize = file.bfOffBits + static_cast<DWORD>(screenshot.rgba.size());
        std::vector<std::uint8_t> bgra = screenshot.rgba;
        for (std::size_t index = 0; index + 3 < bgra.size(); index += 4) std::swap(bgra[index], bgra[index + 2]);
        std::ofstream output(path, std::ios::binary | std::ios::trunc);
        output.write(reinterpret_cast<const char*>(&file), sizeof(file));
        output.write(reinterpret_cast<const char*>(&info), sizeof(info));
        output.write(reinterpret_cast<const char*>(bgra.data()), static_cast<std::streamsize>(bgra.size()));
        return output ? Result<void>::success() : Result<void>::failure("unable to write screenshot");
    } catch (const std::exception& exception) {
        return Result<void>::failure(std::string("screenshot save failed: ") + exception.what());
    }
}

Result<Color> Win32VisionProvider::sample_color(const Screenshot& screenshot, std::int32_t x, std::int32_t y) {
    if (screenshot.empty() || x < 0 || y < 0 || x >= screenshot.width || y >= screenshot.height) {
        return Result<Color>::failure("sample point is outside screenshot");
    }
    const auto offset = pixel_offset(screenshot, x, y);
    return Result<Color>::success({screenshot.rgba[offset], screenshot.rgba[offset + 1],
                                  screenshot.rgba[offset + 2], screenshot.rgba[offset + 3]});
}

Result<Color> Win32VisionProvider::average_color(const Screenshot& screenshot) {
    if (screenshot.empty()) return Result<Color>::failure("cannot average empty screenshot");
    std::uint64_t red = 0, green = 0, blue = 0, alpha = 0;
    const auto count = static_cast<std::uint64_t>(screenshot.width) * screenshot.height;
    for (std::size_t index = 0; index + 3 < screenshot.rgba.size(); index += 4) {
        red += screenshot.rgba[index]; green += screenshot.rgba[index + 1];
        blue += screenshot.rgba[index + 2]; alpha += screenshot.rgba[index + 3];
    }
    return Result<Color>::success({static_cast<std::uint8_t>(red / count),
                                   static_cast<std::uint8_t>(green / count),
                                   static_cast<std::uint8_t>(blue / count),
                                   static_cast<std::uint8_t>(alpha / count)});
}

Result<bool> Win32VisionProvider::color_in_range(const Screenshot& screenshot, Color low, Color high,
                                                  double ratio) {
    if (screenshot.empty()) return Result<bool>::failure("cannot inspect empty screenshot");
    const auto required = std::clamp(ratio, 0.0, 1.0);
    std::size_t matched = 0;
    const auto count = static_cast<std::size_t>(screenshot.width) * screenshot.height;
    for (std::int32_t y = 0; y < screenshot.height; ++y) {
        for (std::int32_t x = 0; x < screenshot.width; ++x) {
            const auto value = sample_color(screenshot, x, y).value();
            if (within(value, low, high)) ++matched;
        }
    }
    return Result<bool>::success(static_cast<double>(matched) / static_cast<double>(count) >= required);
}

Result<TemplateMatch> Win32VisionProvider::match_template(const Screenshot& image,
                                                            const Screenshot& templ,
                                                            double threshold) {
    if (image.empty() || templ.empty() || templ.width > image.width || templ.height > image.height) {
        return Result<TemplateMatch>::failure("template dimensions are invalid");
    }
    TemplateMatch best;
    best.score = -1.0;
    const auto limit = std::clamp(threshold, 0.0, 1.0);
    for (std::int32_t y = 0; y <= image.height - templ.height; ++y) {
        for (std::int32_t x = 0; x <= image.width - templ.width; ++x) {
            std::uint64_t error = 0;
            for (std::int32_t ty = 0; ty < templ.height; ++ty) {
                for (std::int32_t tx = 0; tx < templ.width; ++tx) {
                    const auto a = pixel_offset(image, x + tx, y + ty);
                    const auto b = pixel_offset(templ, tx, ty);
                    error += static_cast<std::uint64_t>(std::abs(static_cast<int>(image.rgba[a]) - static_cast<int>(templ.rgba[b])));
                    error += static_cast<std::uint64_t>(std::abs(static_cast<int>(image.rgba[a + 1]) - static_cast<int>(templ.rgba[b + 1])));
                    error += static_cast<std::uint64_t>(std::abs(static_cast<int>(image.rgba[a + 2]) - static_cast<int>(templ.rgba[b + 2])));
                }
            }
            const auto maximum = static_cast<double>(templ.width) * templ.height * 3.0 * 255.0;
            const auto score = 1.0 - static_cast<double>(error) / maximum;
            if (score > best.score) best = TemplateMatch{score >= limit, score, x, y};
        }
    }
    return Result<TemplateMatch>::success(best);
}

} // namespace autoclicker::v2
