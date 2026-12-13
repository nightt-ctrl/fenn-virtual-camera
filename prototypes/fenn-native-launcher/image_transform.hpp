#pragma once

#include <algorithm>
#include <array>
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
    float rotation = 0.0f; // Clockwise degrees around the image center.
};

inline bool valid_transform(const ImageTransform& value)
{
    return value.x >= -transform_limit && value.x <= transform_limit &&
        value.y >= -transform_limit && value.y <= transform_limit &&
        value.width >= 1 && value.width <= transform_limit &&
        value.height >= 1 && value.height <= transform_limit &&
        std::isfinite(value.opacity) && value.opacity >= 0 && value.opacity <= 1 &&
        std::isfinite(value.rotation) && value.rotation >= -180 && value.rotation <= 180;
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

struct TransformPoint { double x, y; };

inline TransformPoint rotate_vector(TransformPoint point, double degrees)
{
    const double radians = degrees * 3.14159265358979323846 / 180.0;
    const double cosine = std::cos(radians), sine = std::sin(radians);
    return {point.x * cosine - point.y * sine, point.x * sine + point.y * cosine};
}

// Corner order follows texture coordinates, even when the image is rotated.
inline std::array<TransformPoint, 4> image_corners(const ImageTransform& value)
{
    const double half_width = value.width * 0.5, half_height = value.height * 0.5;
    std::array<TransformPoint, 4> corners{{{-half_width, -half_height}, {half_width, -half_height},
                                         {half_width, half_height}, {-half_width, half_height}}};
    for (auto& point : corners) {
        point = rotate_vector(point, value.rotation);
        point.x += value.x + half_width;
        point.y += value.y + half_height;
    }
    return corners;
}

inline bool image_contains(const ImageTransform& value, double x, double y)
{
    const auto local = rotate_vector({x - value.x - value.width * 0.5,
                                     y - value.y - value.height * 0.5}, -value.rotation);
    return std::abs(local.x) <= value.width * 0.5 && std::abs(local.y) <= value.height * 0.5;
}

// Corner order: top-left, top-right, bottom-right, bottom-left in image space.
// Keep the opposite corner fixed and preserve the starting aspect ratio.
inline ImageTransform resize_image(const ImageTransform& start, int corner, double dx, double dy)
{
    const bool left = corner == 0 || corner == 3;
    const bool top = corner == 0 || corner == 1;
    const double width = start.width;
    const double height = start.height;
    const auto delta = rotate_vector({dx, dy}, -start.rotation);
    const auto anchor_offset = rotate_vector({left ? width * 0.5 : -width * 0.5,
                                              top ? height * 0.5 : -height * 0.5}, start.rotation);
    double min_scale = std::max(1.0 / width, 1.0 / height);
    double max_scale = std::min(transform_limit / width, transform_limit / height);
    auto constrain_position = [&](double position, double coefficient) {
        if (std::abs(coefficient) < 1e-9) return;
        double low = 1 + (position - transform_limit) / coefficient;
        double high = 1 + (position + transform_limit) / coefficient;
        if (low > high) std::swap(low, high);
        min_scale = std::max(min_scale, low);
        max_scale = std::min(max_scale, high);
    };
    constrain_position(start.x, width * 0.5 + anchor_offset.x);
    constrain_position(start.y, height * 0.5 + anchor_offset.y);
    const double factor = std::clamp(1.0 +
        (width * (left ? -delta.x : delta.x) + height * (top ? -delta.y : delta.y)) /
        (width * width + height * height), min_scale, max_scale);
    auto result = start;
    result.width = std::clamp(static_cast<int>(std::lround(width * factor)), 1, transform_limit);
    result.height = std::clamp(static_cast<int>(std::lround(height * factor)), 1, transform_limit);
    const auto new_offset = rotate_vector({left ? result.width * 0.5 : -result.width * 0.5,
                                           top ? result.height * 0.5 : -result.height * 0.5}, start.rotation);
    result = move_image(result, (width - result.width) * 0.5 + anchor_offset.x - new_offset.x,
                                (height - result.height) * 0.5 + anchor_offset.y - new_offset.y);
    return result;
}
