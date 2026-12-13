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
