#include "image_transform.hpp"
#include <cassert>
#include <limits>

int main()
{
    const auto portrait = fit_image_to_canvas(240, 360);
    assert(portrait.width == 720 && portrait.height == 1080);
    assert(portrait.x == 600 && portrait.y == 0 && portrait.opacity == 1);
    const auto landscape = fit_image_to_canvas(480, 240);
    assert(landscape.width == 1920 && landscape.height == 960);
    assert(landscape.x == 0 && landscape.y == 60);
    const auto narrow = fit_image_to_canvas(1, 40000);
    assert(narrow.width == 1 && narrow.height == 1080);
    auto value = portrait;
    value.x = -transform_limit;
    value.y = transform_limit;
    value.opacity = 0;
    assert(valid_transform(value));
    value.width = 0;
    assert(!valid_transform(value));
    value.width = transform_limit + 1;
    assert(!valid_transform(value));
    value = portrait;
    value.opacity = std::numeric_limits<float>::quiet_NaN();
    assert(!valid_transform(value));
    value.opacity = 1.01f;
    assert(!valid_transform(value));
    bool rejected = false;
    try {
        fit_image_to_canvas(0, 360);
    } catch (const std::invalid_argument&) {
        rejected = true;
    }
    assert(rejected);

    const ImageTransform start{100, 200, 800, 400, 0.5f};
    const auto moved = move_image(start, -150, 75);
    assert(moved.x == -50 && moved.y == 275 && moved.width == 800 && moved.opacity == 0.5f);
    const auto bounded = move_image(start, 1e10, -1e10);
    assert(bounded.x == transform_limit && bounded.y == -transform_limit);
    for (int corner = 0; corner < 4; ++corner) {
        const bool left = corner == 0 || corner == 3;
        const bool top = corner == 0 || corner == 1;
        const auto larger = resize_image(start, corner, left ? -400 : 400, top ? -200 : 200);
        assert(larger.width == 1200 && larger.height == 600 && larger.opacity == 0.5f);
        assert(left ? larger.x + larger.width == start.x + start.width : larger.x == start.x);
        assert(top ? larger.y + larger.height == start.y + start.height : larger.y == start.y);
        for (double delta : {-1e8, 1e8}) {
            const auto extreme = resize_image(start, corner, delta, delta);
            assert(valid_transform(extreme));
            assert(std::abs(extreme.width - extreme.height * 2) <= 1);
        }
    }
    for (int edge : {-transform_limit, transform_limit}) {
        auto offset = start;
        offset.x = offset.y = edge;
        for (int corner = 0; corner < 4; ++corner) {
            for (double delta : {-1e8, 1e8}) {
                assert(valid_transform(resize_image(offset, corner, delta, delta)));
            }
        }
    }
    auto rotated = start;
    rotated.rotation = 90;
    const auto corners = image_corners(rotated);
    assert(std::abs(corners[0].x - 700) < 1e-6 && std::abs(corners[0].y) < 1e-6);
    assert(image_contains(rotated, 500, 400));
    assert(!image_contains(rotated, 150, 250));
    for (float degrees : {-180.0f, -90.0f, -30.0f, 0.0f, 45.0f, 90.0f, 180.0f}) {
        rotated.rotation = degrees;
        for (int corner = 0; corner < 4; ++corner) {
            const auto delta = rotate_vector({corner == 0 || corner == 3 ? -400.0 : 400.0,
                                              corner == 0 || corner == 1 ? -200.0 : 200.0}, degrees);
            const auto resized = resize_image(rotated, corner, delta.x, delta.y);
            assert(valid_transform(resized) && resized.rotation == degrees);
            assert(resized.width == 1200 && resized.height == 600);
            const auto before = image_corners(rotated)[(corner + 2) % 4];
            const auto after = image_corners(resized)[(corner + 2) % 4];
            assert(std::hypot(before.x - after.x, before.y - after.y) <= 0.71);
            for (int edge : {-transform_limit, transform_limit}) {
                auto offset = rotated;
                offset.x = offset.y = edge;
                for (double extreme : {-1e8, 1e8}) {
                    assert(valid_transform(resize_image(offset, corner, extreme, extreme)));
                }
            }
        }
    }
    rotated.rotation = std::numeric_limits<float>::quiet_NaN();
    assert(!valid_transform(rotated));
    rotated.rotation = 181;
    assert(!valid_transform(rotated));
    assert(fit_image_to_canvas(480, 240).rotation == 0);
}
