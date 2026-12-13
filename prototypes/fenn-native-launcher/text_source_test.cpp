#define NOMINMAX
#include "text_source.hpp"
#include <cassert>
#include <limits>

int main()
{
    assert(SUCCEEDED(CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED)));
    TextContent text;
    text.content = "Fenn";
    text.color = {1, 0, 0, 0.5f};
    const auto red = render_text_pixels(text);
    assert(red.width > 8 && red.height > 8);
    bool ink = false, transparent = false;
    for (size_t index = 0; index < red.rgba.size(); index += 4) {
        const auto alpha = red.rgba[index + 3];
        if (alpha > 100) {
            assert(red.rgba[index] > 245 && red.rgba[index + 1] == 0 && red.rgba[index + 2] == 0);
            ink = true;
        }
        assert(alpha <= 128);
        transparent |= alpha == 0;
    }
    assert(ink && transparent);
    text.content = "Fenn\nCamera";
    assert(render_text_pixels(text).height > red.height);
    text.content = "Fenn";
    text.font_size = 128;
    const auto large = render_text_pixels(text);
    assert(large.width > red.width && large.height > red.height);
    text.content = "";
    const auto empty = render_text_pixels(text);
    for (size_t index = 3; index < empty.rgba.size(); index += 4) assert(empty.rgba[index] == 0);
    assert(!text_to_wide("Caf\xc3\xa9 \xe4\xbd\xa0\xe5\xa5\xbd").empty());
    for (const auto& invalid : {std::string(4097, 'a'), std::string("bad\0text", 8), std::string("\xff")}) {
        bool rejected = false;
        try { text_to_wide(invalid); } catch (const std::exception&) { rejected = true; }
        assert(rejected);
    }
    text.font_size = std::numeric_limits<float>::quiet_NaN();
    assert(!valid_text_style(text));
    text.font_size = 7;
    assert(!valid_text_style(text));
    text.font_size = 64;
    text.color[0] = 2;
    assert(!valid_text_style(text));
    CoUninitialize();
}
