#pragma once

#include <algorithm>
#include <cmath>
#include <stdexcept>

// Editor-only coordinates until the engine transform contract is reviewed.
inline constexpr int preview_canvas_width = 1920;
inline constexpr int preview_canvas_height = 1080;
inline constexpr int transform_limit = 16384;

struct ImageTransform {
    int x = 0;
    int y = 0;
    int width = preview_canvas_width;
    int height = preview_canvas_height;
    float opacity = 1.0f;
};

inline bool valid_transform(const ImageTransform& value)
{
    return value.x >= -transform_limit && value.x <= transform_limit &&
        value.y >= -transform_limit && value.y <= transform_limit &&
        value.width >= 1 && value.width <= transform_limit &&
        value.height >= 1 && value.height <= transform_limit &&
        std::isfinite(value.opacity) && value.opacity >= 0 && value.opacity <= 1;
}

inline ImageTransform fit_image_to_canvas(unsigned width, unsigned height)
{
    if (!width || !height) {
        throw std::invalid_argument("Image dimensions must be positive.");
    }
    const double scale = std::min(static_cast<double>(preview_canvas_width) / width,
                                 static_cast<double>(preview_canvas_height) / height);
    ImageTransform result;
    result.width = std::max(1, static_cast<int>(std::lround(width * scale)));
    result.height = std::max(1, static_cast<int>(std::lround(height * scale)));
    result.x = (preview_canvas_width - result.width) / 2;
    result.y = (preview_canvas_height - result.height) / 2;
    return result;
}

inline ImageTransform move_image(const ImageTransform& start, double dx, double dy)
{
    auto result = start;
    result.x = static_cast<int>(std::lround(std::clamp(start.x + dx,
        -static_cast<double>(transform_limit), static_cast<double>(transform_limit))));
    result.y = static_cast<int>(std::lround(std::clamp(start.y + dy,
        -static_cast<double>(transform_limit), static_cast<double>(transform_limit))));
    return result;
}

// Corner order: top-left, top-right, bottom-right, bottom-left.
// Keep the opposite corner fixed and preserve the starting aspect ratio.
inline ImageTransform resize_image(const ImageTransform& start, int corner, double dx, double dy)
{
    const bool left = corner == 0 || corner == 3;
    const bool top = corner == 0 || corner == 1;
    const int anchor_x = start.x + start.width;
    const int anchor_y = start.y + start.height;
    const int min_width = left ? std::max(1, anchor_x - transform_limit) : 1;
    const int min_height = top ? std::max(1, anchor_y - transform_limit) : 1;
    const int max_width = left ? std::min(transform_limit, anchor_x + transform_limit) : transform_limit;
    const int max_height = top ? std::min(transform_limit, anchor_y + transform_limit) : transform_limit;
    const double min_scale = std::max(static_cast<double>(min_width) / start.width,
                                     static_cast<double>(min_height) / start.height);
    const double max_scale = std::min(static_cast<double>(max_width) / start.width,
                                     static_cast<double>(max_height) / start.height);
    const double width = start.width;
    const double height = start.height;
    const double factor = std::clamp(1.0 +
        (width * (left ? -dx : dx) + height * (top ? -dy : dy)) /
        (width * width + height * height), min_scale, max_scale);
    auto result = start;
    result.width = std::clamp(static_cast<int>(std::lround(width * factor)), min_width, max_width);
    result.height = std::clamp(static_cast<int>(std::lround(height * factor)), min_height, max_height);
    if (left) result.x = anchor_x - result.width;
    if (top) result.y = anchor_y - result.height;
    return result;
}
