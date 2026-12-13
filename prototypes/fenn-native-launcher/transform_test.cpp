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
}
