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
}
