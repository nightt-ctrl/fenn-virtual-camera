#pragma once

#include <windows.h>
#include <d2d1.h>
#include <dwrite.h>
#include <wincodec.h>
#include <wrl/client.h>
#include <algorithm>
#include <array>
#include <cmath>
#include <stdexcept>
#include <string>
#include <vector>

struct TextContent {
    std::string content = "Your text";
    float font_size = 64;
    std::array<float, 4> color{1, 1, 1, 1};
};

inline std::wstring text_to_wide(const std::string& text)
{
    if (text.size() > 4096 || text.find('\0') != std::string::npos)
        throw std::runtime_error("Text must be at most 4096 UTF-8 bytes.");
    if (text.empty()) return {};
    const int length = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, text.data(), static_cast<int>(text.size()), nullptr, 0);
    if (!length) throw std::runtime_error("Text contains invalid UTF-8.");
    std::wstring wide(length, L'\0');
    MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, text.data(), static_cast<int>(text.size()), wide.data(), length);
    return wide;
}

inline bool valid_text_style(const TextContent& text)
{
    return std::isfinite(text.font_size) && text.font_size >= 8 && text.font_size <= 256 &&
        std::all_of(text.color.begin(), text.color.end(), [](float value) {
            return std::isfinite(value) && value >= 0 && value <= 1;
        });
}

struct TextPixels {
    UINT width = 0, height = 0;
    std::vector<BYTE> rgba;
};

// Native text rasterization for this editor prototype; no capture or engine IPC.
inline TextPixels render_text_pixels(const TextContent& text)
{
    using Microsoft::WRL::ComPtr;
    auto require = [](HRESULT result) {
        if (FAILED(result)) throw std::runtime_error("Windows could not render this text.");
    };
    if (!valid_text_style(text)) throw std::runtime_error("Invalid text size or color.");
    const auto wide = text_to_wide(text.content);
    ComPtr<IDWriteFactory> write;
    require(DWriteCreateFactory(DWRITE_FACTORY_TYPE_SHARED, __uuidof(IDWriteFactory),
                                reinterpret_cast<IUnknown**>(write.GetAddressOf())));
    ComPtr<IDWriteTextFormat> format;
    require(write->CreateTextFormat(L"Segoe UI", nullptr, DWRITE_FONT_WEIGHT_NORMAL,
        DWRITE_FONT_STYLE_NORMAL, DWRITE_FONT_STRETCH_NORMAL, text.font_size, L"en-us", &format));
    ComPtr<IDWriteTextLayout> layout;
    require(write->CreateTextLayout(wide.data(), static_cast<UINT32>(wide.size()), format.Get(),
                                    1912, 4096, &layout));
    DWRITE_TEXT_METRICS metrics{};
    DWRITE_OVERHANG_METRICS overhang{};
    require(layout->GetMetrics(&metrics));
    require(layout->GetOverhangMetrics(&overhang));
    const float inset_x = 4 + std::max(0.0f, overhang.left);
    const float inset_y = 4 + std::max(0.0f, overhang.top);
    const float width = std::ceil(inset_x + metrics.widthIncludingTrailingWhitespace + std::max(0.0f, overhang.right) + 4);
    const float height = std::ceil(inset_y + metrics.height + std::max(0.0f, overhang.bottom) + 4);
    if (width > 4096 || height > 4096 || width * height > 8'000'000)
        throw std::runtime_error("Text is too large. Reduce the font size or number of lines.");
    TextPixels pixels;
    pixels.width = static_cast<UINT>(std::max(1.0f, width));
    pixels.height = static_cast<UINT>(std::max(1.0f, height));
    ComPtr<IWICImagingFactory> imaging;
    require(CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&imaging)));
    ComPtr<IWICBitmap> bitmap;
    require(imaging->CreateBitmap(pixels.width, pixels.height, GUID_WICPixelFormat32bppPBGRA,
                                  WICBitmapCacheOnLoad, &bitmap));
    ComPtr<ID2D1Factory> drawing;
    require(D2D1CreateFactory(D2D1_FACTORY_TYPE_SINGLE_THREADED, drawing.GetAddressOf()));
    ComPtr<ID2D1RenderTarget> target;
    const auto properties = D2D1::RenderTargetProperties(D2D1_RENDER_TARGET_TYPE_SOFTWARE,
        D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_PREMULTIPLIED), 96, 96);
    require(drawing->CreateWicBitmapRenderTarget(bitmap.Get(), properties, &target));
    target->SetTextAntialiasMode(D2D1_TEXT_ANTIALIAS_MODE_GRAYSCALE);
    ComPtr<ID2D1SolidColorBrush> brush;
    require(target->CreateSolidColorBrush(D2D1::ColorF(text.color[0], text.color[1], text.color[2], text.color[3]), &brush));
    target->BeginDraw();
    target->Clear(D2D1::ColorF(0, 0, 0, 0));
    target->DrawTextLayout(D2D1::Point2F(inset_x, inset_y), layout.Get(), brush.Get());
    require(target->EndDraw());
    // ImGui's texture shader expects straight RGBA rather than premultiplied BGRA.
    ComPtr<IWICFormatConverter> converter;
    require(imaging->CreateFormatConverter(&converter));
    require(converter->Initialize(bitmap.Get(), GUID_WICPixelFormat32bppRGBA,
        WICBitmapDitherTypeNone, nullptr, 0, WICBitmapPaletteTypeCustom));
    pixels.rgba.resize(static_cast<size_t>(pixels.width) * pixels.height * 4);
    require(converter->CopyPixels(nullptr, pixels.width * 4, static_cast<UINT>(pixels.rgba.size()), pixels.rgba.data()));
    return pixels;
}
