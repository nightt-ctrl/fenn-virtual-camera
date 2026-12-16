#define NOMINMAX
#include "../virtual-camera/mf-source/pch.h"
#include "scene_compositor.h"

#include <d2d1.h>
#include <d3dcompiler.h>
#include <dwrite.h>
#include <wincodec.h>
#include <winrt/Windows.Data.Json.h>
#include <winrt/Windows.Foundation.Collections.h>
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <string_view>

using Microsoft::WRL::ComPtr;
using namespace winrt::Windows::Data::Json;

namespace {
constexpr UINT kCanvasWidth = 1920;
constexpr UINT kCanvasHeight = 1080;
constexpr size_t kMaxSceneBytes = 1024 * 1024;
constexpr size_t kMaxSources = 32;
constexpr uint64_t kMaxTexturePixels = 8'000'000;
constexpr uint64_t kMaxSceneTexturePixels = 12'000'000;
struct Vertex { float x, y, u, v, opacity; };

HRESULT Utf8ToWide(std::string_view text, std::wstring& output) {
    if (text.size() > 32768 || text.find('\0') != std::string_view::npos) return E_INVALIDARG;
    if (text.empty()) { output.clear(); return S_OK; }
    const int count = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, text.data(), static_cast<int>(text.size()), nullptr, 0);
    if (!count) return HRESULT_FROM_WIN32(GetLastError());
    output.resize(count);
    if (!MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, text.data(), static_cast<int>(text.size()), output.data(), count))
        return HRESULT_FROM_WIN32(GetLastError());
    return S_OK;
}

HRESULT CompileShader(const char* source, const char* entry, const char* target, ComPtr<ID3DBlob>& blob) {
    ComPtr<ID3DBlob> errors;
    return D3DCompile(source, std::strlen(source), nullptr, nullptr, nullptr, entry, target,
                      D3DCOMPILE_OPTIMIZATION_LEVEL3, 0, &blob, &errors);
}

HRESULT DecodeWic(IWICImagingFactory* factory, const wchar_t* filename, UINT& width, UINT& height,
                  std::vector<BYTE>& rgba) {
    ComPtr<IWICBitmapDecoder> decoder;
    HRESULT hr = factory->CreateDecoderFromFilename(filename, nullptr, GENERIC_READ, WICDecodeMetadataCacheOnLoad, &decoder);
    if (FAILED(hr)) return hr;
    ComPtr<IWICBitmapFrameDecode> frame;
    if (FAILED(hr = decoder->GetFrame(0, &frame))) return hr;
    if (FAILED(hr = frame->GetSize(&width, &height))) return hr;
    if (!width || !height || width > 16384 || height > 16384 ||
        static_cast<uint64_t>(width) * height > kMaxTexturePixels) return HRESULT_FROM_WIN32(ERROR_FILE_TOO_LARGE);
    ComPtr<IWICFormatConverter> converter;
    if (FAILED(hr = factory->CreateFormatConverter(&converter))) return hr;
    if (FAILED(hr = converter->Initialize(frame.Get(), GUID_WICPixelFormat32bppRGBA,
        WICBitmapDitherTypeNone, nullptr, 0, WICBitmapPaletteTypeCustom))) return hr;
    const UINT stride = width * 4;
    rgba.resize(static_cast<size_t>(stride) * height);
    return converter->CopyPixels(nullptr, stride, static_cast<UINT>(rgba.size()), rgba.data());
}

std::wstring EnvironmentValue(const wchar_t* name) {
    wchar_t* raw = nullptr;
    size_t length = 0;
    if (_wdupenv_s(&raw, &length, name) != 0 || !raw) return {};
    std::wstring value(raw);
    std::free(raw);
    return value;
}
}

HRESULT SceneCompositor::Initialize(UINT width, UINT height) {
    if (!width || !height || width > 4096 || height > 4096) return E_INVALIDARG;
    m_width = width;
    m_height = height;
    m_sceneFile = SceneFile();
    RETURN_IF_FAILED(CreateDeviceAndPipeline());
    m_initialized = true;
    m_nextRefresh = std::chrono::steady_clock::now();
    return S_OK;
}

std::filesystem::path SceneCompositor::SceneFile() const {
    HKEY key = nullptr;
    if (RegOpenKeyExW(HKEY_LOCAL_MACHINE, L"SOFTWARE\\Fenn\\Virtual Camera", 0,
        KEY_QUERY_VALUE | KEY_WOW64_64KEY, &key) == ERROR_SUCCESS) {
        wchar_t scenePath[32768]{};
        DWORD type = 0, bytes = sizeof(scenePath);
        const LONG result = RegQueryValueExW(key, L"SceneFile", nullptr, &type,
            reinterpret_cast<BYTE*>(scenePath), &bytes);
        RegCloseKey(key);
        if (result == ERROR_SUCCESS && type == REG_SZ && scenePath[0]) return std::filesystem::path(scenePath);
    }
    const auto data = EnvironmentValue(L"FENN_DATA_DIR");
    if (!data.empty()) return std::filesystem::path(data) / L"scenes.json";
    const auto appData = EnvironmentValue(L"APPDATA");
    if (!appData.empty()) return std::filesystem::path(appData) / L"Fenn/plugin-data/fenn-native-launcher-check/scenes.json";
    return {};
}

HRESULT SceneCompositor::CreateDeviceAndPipeline() {
    UINT flags = D3D11_CREATE_DEVICE_BGRA_SUPPORT;
#if defined(_DEBUG)
    flags |= D3D11_CREATE_DEVICE_DEBUG;
#endif
    D3D_FEATURE_LEVEL level{};
    HRESULT hr = D3D11CreateDevice(nullptr, D3D_DRIVER_TYPE_HARDWARE, nullptr, flags, nullptr, 0,
        D3D11_SDK_VERSION, &m_device, &level, &m_context);
#if defined(_DEBUG)
    if (hr == DXGI_ERROR_SDK_COMPONENT_MISSING)
        hr = D3D11CreateDevice(nullptr, D3D_DRIVER_TYPE_HARDWARE, nullptr, flags & ~D3D11_CREATE_DEVICE_DEBUG,
            nullptr, 0, D3D11_SDK_VERSION, &m_device, &level, &m_context);
#endif
    if (FAILED(hr)) hr = D3D11CreateDevice(nullptr, D3D_DRIVER_TYPE_WARP, nullptr,
        flags & ~D3D11_CREATE_DEVICE_DEBUG, nullptr, 0, D3D11_SDK_VERSION, &m_device, &level, &m_context);
    if (FAILED(hr)) return hr;

    static constexpr char vs[] =
        "struct I{float2 p:POSITION;float3 t:TEXCOORD0;};"
        "struct O{float4 p:SV_POSITION;float2 uv:TEXCOORD0;float a:TEXCOORD1;};"
        "O main(I i){O o;o.p=float4(i.p,0,1);o.uv=i.t.xy;o.a=i.t.z;return o;}";
    static constexpr char ps[] =
        "Texture2D image:register(t0);SamplerState smp:register(s0);"
        "struct I{float4 p:SV_POSITION;float2 uv:TEXCOORD0;float a:TEXCOORD1;};"
        "float4 main(I i):SV_TARGET{float4 c=image.Sample(smp,i.uv);c.a*=i.a;return c;}";
    ComPtr<ID3DBlob> vertex, pixel;
    if (FAILED(hr = CompileShader(vs, "main", "vs_4_0", vertex))) return hr;
    if (FAILED(hr = CompileShader(ps, "main", "ps_4_0", pixel))) return hr;
    if (FAILED(hr = m_device->CreateVertexShader(vertex->GetBufferPointer(), vertex->GetBufferSize(), nullptr, &m_vertexShader))) return hr;
    if (FAILED(hr = m_device->CreatePixelShader(pixel->GetBufferPointer(), pixel->GetBufferSize(), nullptr, &m_pixelShader))) return hr;
    const D3D11_INPUT_ELEMENT_DESC layout[] = {
        {"POSITION", 0, DXGI_FORMAT_R32G32_FLOAT, 0, 0, D3D11_INPUT_PER_VERTEX_DATA, 0},
        {"TEXCOORD", 0, DXGI_FORMAT_R32G32B32_FLOAT, 0, 8, D3D11_INPUT_PER_VERTEX_DATA, 0},
    };
    if (FAILED(hr = m_device->CreateInputLayout(layout, 2, vertex->GetBufferPointer(), vertex->GetBufferSize(), &m_inputLayout))) return hr;
    D3D11_BUFFER_DESC buffer{};
    buffer.ByteWidth = sizeof(Vertex) * 4;
    buffer.Usage = D3D11_USAGE_DYNAMIC;
    buffer.BindFlags = D3D11_BIND_VERTEX_BUFFER;
    buffer.CPUAccessFlags = D3D11_CPU_ACCESS_WRITE;
    if (FAILED(hr = m_device->CreateBuffer(&buffer, nullptr, &m_vertexBuffer))) return hr;
    D3D11_SAMPLER_DESC sampler{};
    sampler.Filter = D3D11_FILTER_MIN_MAG_MIP_LINEAR;
    sampler.AddressU = sampler.AddressV = sampler.AddressW = D3D11_TEXTURE_ADDRESS_CLAMP;
    sampler.MaxLOD = D3D11_FLOAT32_MAX;
    if (FAILED(hr = m_device->CreateSamplerState(&sampler, &m_sampler))) return hr;
    D3D11_BLEND_DESC blend{};
    blend.RenderTarget[0].BlendEnable = TRUE;
    blend.RenderTarget[0].SrcBlend = D3D11_BLEND_SRC_ALPHA;
    blend.RenderTarget[0].DestBlend = D3D11_BLEND_INV_SRC_ALPHA;
    blend.RenderTarget[0].BlendOp = D3D11_BLEND_OP_ADD;
    blend.RenderTarget[0].SrcBlendAlpha = D3D11_BLEND_ONE;
    blend.RenderTarget[0].DestBlendAlpha = D3D11_BLEND_INV_SRC_ALPHA;
    blend.RenderTarget[0].BlendOpAlpha = D3D11_BLEND_OP_ADD;
    blend.RenderTarget[0].RenderTargetWriteMask = D3D11_COLOR_WRITE_ENABLE_ALL;
    if (FAILED(hr = m_device->CreateBlendState(&blend, &m_blend))) return hr;
    D3D11_TEXTURE2D_DESC texture{};
    texture.Width = m_width; texture.Height = m_height; texture.MipLevels = 1; texture.ArraySize = 1;
    texture.Format = DXGI_FORMAT_B8G8R8A8_UNORM; texture.SampleDesc.Count = 1;
    texture.Usage = D3D11_USAGE_DEFAULT; texture.BindFlags = D3D11_BIND_RENDER_TARGET;
    if (FAILED(hr = m_device->CreateTexture2D(&texture, nullptr, &m_targetTexture))) return hr;
    if (FAILED(hr = m_device->CreateRenderTargetView(m_targetTexture.Get(), nullptr, &m_targetView))) return hr;
    texture.Usage = D3D11_USAGE_STAGING; texture.BindFlags = 0; texture.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
    return m_device->CreateTexture2D(&texture, nullptr, &m_stagingTexture);
}

HRESULT SceneCompositor::UploadTexture(Layer& layer, const BYTE* rgba, UINT width, UINT height) {
    if (!rgba || !width || !height) return E_INVALIDARG;
    D3D11_TEXTURE2D_DESC desc{};
    desc.Width = width; desc.Height = height; desc.MipLevels = 1; desc.ArraySize = 1;
    desc.Format = DXGI_FORMAT_R8G8B8A8_UNORM; desc.SampleDesc.Count = 1;
    desc.Usage = D3D11_USAGE_DEFAULT; desc.BindFlags = D3D11_BIND_SHADER_RESOURCE;
    D3D11_SUBRESOURCE_DATA initial{rgba, width * 4, 0};
    ComPtr<ID3D11Texture2D> texture;
    HRESULT hr = m_device->CreateTexture2D(&desc, &initial, &texture);
    if (FAILED(hr)) return hr;
    hr = m_device->CreateShaderResourceView(texture.Get(), nullptr, &layer.texture);
    if (SUCCEEDED(hr)) { layer.pixelWidth = width; layer.pixelHeight = height; }
    return hr;
}

HRESULT SceneCompositor::LoadImage(Layer& layer) {
    ComPtr<IWICImagingFactory> wic;
    HRESULT hr = CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&wic));
    if (FAILED(hr)) return hr;
    UINT width = 0, height = 0;
    std::vector<BYTE> pixels;
    if (FAILED(hr = DecodeWic(wic.Get(), layer.imagePath.c_str(), width, height, pixels))) return hr;
    if (layer.width <= 0 || layer.height <= 0) {
        const float scale = std::min(static_cast<float>(kCanvasWidth) / width, static_cast<float>(kCanvasHeight) / height);
        layer.width = std::max(1.0f, std::round(width * scale));
        layer.height = std::max(1.0f, std::round(height * scale));
        layer.x = (kCanvasWidth - layer.width) * 0.5f;
        layer.y = (kCanvasHeight - layer.height) * 0.5f;
    }
    return UploadTexture(layer, pixels.data(), width, height);
}

HRESULT SceneCompositor::RenderText(Layer& layer) {
    if (layer.textContent.size() > 4096 || !std::isfinite(layer.fontSize) || layer.fontSize < 8 || layer.fontSize > 256)
        return E_INVALIDARG;
    std::wstring text;
    HRESULT hr = Utf8ToWide(layer.textContent, text);
    if (FAILED(hr)) return hr;
    ComPtr<IDWriteFactory> dw;
    if (FAILED(hr = DWriteCreateFactory(DWRITE_FACTORY_TYPE_SHARED, __uuidof(IDWriteFactory), reinterpret_cast<IUnknown**>(dw.GetAddressOf())))) return hr;
    ComPtr<IDWriteTextFormat> format;
    if (FAILED(hr = dw->CreateTextFormat(L"Segoe UI", nullptr, DWRITE_FONT_WEIGHT_NORMAL, DWRITE_FONT_STYLE_NORMAL,
        DWRITE_FONT_STRETCH_NORMAL, layer.fontSize, L"en-us", &format))) return hr;
    ComPtr<IDWriteTextLayout> layout;
    if (FAILED(hr = dw->CreateTextLayout(text.data(), static_cast<UINT32>(text.size()), format.Get(), 4096, 4096, &layout))) return hr;
    DWRITE_TEXT_METRICS metrics{};
    if (FAILED(hr = layout->GetMetrics(&metrics))) return hr;
    const UINT width = std::max(1u, static_cast<UINT>(std::ceil(metrics.widthIncludingTrailingWhitespace + 8)));
    const UINT height = std::max(1u, static_cast<UINT>(std::ceil(metrics.height + 8)));
    if (width > 4096 || height > 4096 || static_cast<uint64_t>(width) * height > kMaxTexturePixels) return E_INVALIDARG;
    ComPtr<IWICImagingFactory> wic;
    if (FAILED(hr = CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&wic)))) return hr;
    ComPtr<IWICBitmap> bitmap;
    if (FAILED(hr = wic->CreateBitmap(width, height, GUID_WICPixelFormat32bppPBGRA, WICBitmapCacheOnLoad, &bitmap))) return hr;
    ComPtr<ID2D1Factory> d2d;
    if (FAILED(hr = D2D1CreateFactory(D2D1_FACTORY_TYPE_SINGLE_THREADED, d2d.GetAddressOf()))) return hr;
    ComPtr<ID2D1RenderTarget> target;
    const auto props = D2D1::RenderTargetProperties(D2D1_RENDER_TARGET_TYPE_SOFTWARE,
        D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_PREMULTIPLIED));
    if (FAILED(hr = d2d->CreateWicBitmapRenderTarget(bitmap.Get(), props, &target))) return hr;
    ComPtr<ID2D1SolidColorBrush> brush;
    if (FAILED(hr = target->CreateSolidColorBrush(D2D1::ColorF(layer.color[0], layer.color[1], layer.color[2], layer.color[3]), &brush))) return hr;
    target->BeginDraw();
    target->Clear(D2D1::ColorF(0, 0, 0, 0));
    target->DrawTextLayout(D2D1::Point2F(4, 4), layout.Get(), brush.Get());
    if (FAILED(hr = target->EndDraw())) return hr;
    ComPtr<IWICFormatConverter> converter;
    if (FAILED(hr = wic->CreateFormatConverter(&converter))) return hr;
    if (FAILED(hr = converter->Initialize(bitmap.Get(), GUID_WICPixelFormat32bppRGBA, WICBitmapDitherTypeNone,
        nullptr, 0, WICBitmapPaletteTypeCustom))) return hr;
    std::vector<BYTE> pixels(static_cast<size_t>(width) * height * 4);
    if (FAILED(hr = converter->CopyPixels(nullptr, width * 4, static_cast<UINT>(pixels.size()), pixels.data()))) return hr;
    if (layer.width <= 0 || layer.height <= 0) {
        layer.width = static_cast<float>(width); layer.height = static_cast<float>(height);
        layer.x = (kCanvasWidth - layer.width) * 0.5f; layer.y = (kCanvasHeight - layer.height) * 0.5f;
    }
    return UploadTexture(layer, pixels.data(), width, height);
}

HRESULT SceneCompositor::ReloadScene() {
    if (m_sceneFile.empty()) return S_FALSE;
    std::error_code ec;
    if (!std::filesystem::is_regular_file(m_sceneFile, ec) || ec) return S_FALSE;
    const auto bytes = std::filesystem::file_size(m_sceneFile, ec);
    if (ec || bytes > kMaxSceneBytes) return HRESULT_FROM_WIN32(ERROR_FILE_TOO_LARGE);
    std::ifstream file(m_sceneFile, std::ios::binary);
    if (!file) return HRESULT_FROM_WIN32(ERROR_READ_FAULT);
    std::string utf8(bytes, '\0');
    file.read(utf8.data(), static_cast<std::streamsize>(utf8.size()));
    if (!file && !utf8.empty()) return HRESULT_FROM_WIN32(ERROR_READ_FAULT);
    std::wstring json;
    HRESULT hr = Utf8ToWide(utf8, json);
    if (FAILED(hr)) return hr;
    try {
        const auto root = JsonObject::Parse(winrt::hstring(json));
        const auto version = static_cast<unsigned>(root.GetNamedNumber(L"version"));
        if (version < 1 || version > 6) return HRESULT_FROM_WIN32(ERROR_REVISION_MISMATCH);
        const auto scenes = root.GetNamedArray(L"scenes");
        const auto selected = static_cast<uint32_t>(root.GetNamedNumber(L"selected_scene"));
        if (selected >= scenes.Size()) return HRESULT_FROM_WIN32(ERROR_INVALID_DATA);
        m_outputStarted = root.GetNamedBoolean(L"camera_started", false);
        if (!m_outputStarted) {
            m_layers.clear();
            m_hasScene = true;
            m_lastWrite = std::filesystem::last_write_time(m_sceneFile, ec);
            return S_OK;
        }
        const auto scene = scenes.GetAt(selected).GetObject();
        std::vector<Layer> layers;
        uint64_t pixelsBudget = 0;
        size_t dynamicSourceCount = 0;
        if (version == 1) {
            const auto image = scene.GetNamedString(L"image_path", L"");
            if (!image.empty()) {
                Layer layer;
                layer.imagePath = std::filesystem::path(std::wstring(image.c_str()));
                layer.visible = scene.GetNamedBoolean(L"visible", true);
                if (SUCCEEDED(LoadImage(layer))) layers.push_back(std::move(layer));
            }
        } else {
            const auto sources = scene.GetNamedArray(L"sources");
            if (sources.Size() > kMaxSources) return HRESULT_FROM_WIN32(ERROR_TOO_MANY_NAMES);
            for (uint32_t i = 0; i < sources.Size(); ++i) {
                const auto source = sources.GetAt(i).GetObject();
                Layer layer;
                layer.visible = source.GetNamedBoolean(L"visible", true);
                const auto type = version >= 5 ? source.GetNamedString(L"type", L"image") : winrt::hstring(L"image");
                const auto sourceId = winrt::to_string(source.GetNamedString(L"id", L""));
                if (type == L"text") {
                    layer.text = true;
                    const auto settings = source.GetNamedObject(L"text");
                    const auto content = settings.GetNamedString(L"content", L"");
                    const auto contentUtf8 = winrt::to_string(content);
                    if (contentUtf8.size() > 4096) continue;
                    layer.textContent = contentUtf8;
                    layer.fontSize = static_cast<float>(settings.GetNamedNumber(L"font_size", 64));
                    const auto color = settings.GetNamedArray(L"color");
                    if (color.Size() != 4) continue;
                    bool colorOk = true;
                    for (uint32_t c = 0; c < 4; ++c) {
                        const float value = static_cast<float>(color.GetAt(c).GetNumber());
                        if (!std::isfinite(value) || value < 0 || value > 1) { colorOk = false; break; }
                        layer.color[c] = value;
                    }
                    if (!colorOk || FAILED(RenderText(layer))) continue;
                } else if (type == L"video") {
                    const auto path = source.GetNamedString(L"file_path", L"");
                    const std::filesystem::path videoPath(std::wstring(path.c_str()));
                    if (path.empty() || !videoPath.is_absolute()) continue;
                    layer.dynamic = true;
                    if (layer.visible && ++dynamicSourceCount > 2) return HRESULT_FROM_WIN32(ERROR_TOO_MANY_NAMES);
                    if (layer.visible) layer.capture = std::make_shared<SourceCapture>(SourceCapture::Kind::Pipe,
                        std::filesystem::path{}, std::wstring{}, sourceId);
                } else if (type == L"webcam") {
                    layer.dynamic = true;
                    if (layer.visible && ++dynamicSourceCount > 2) return HRESULT_FROM_WIN32(ERROR_TOO_MANY_NAMES);
                    if (layer.visible) layer.capture = std::make_shared<SourceCapture>(SourceCapture::Kind::Pipe,
                        std::filesystem::path{}, std::wstring{}, sourceId);
                } else if (type == L"screen") {
                    layer.dynamic = true;
                    if (layer.visible && ++dynamicSourceCount > 2) return HRESULT_FROM_WIN32(ERROR_TOO_MANY_NAMES);
                    if (layer.visible) layer.capture = std::make_shared<SourceCapture>(SourceCapture::Kind::Pipe,
                        std::filesystem::path{}, std::wstring{}, sourceId);
                } else if (type == L"window") {
                    const auto title = source.GetNamedString(L"window_title", L"");
                    if (title.empty()) continue;
                    layer.dynamic = true;
                    layer.windowTitle = std::wstring(title.c_str());
                    if (layer.visible && ++dynamicSourceCount > 2) return HRESULT_FROM_WIN32(ERROR_TOO_MANY_NAMES);
                    if (layer.visible) layer.capture = std::make_shared<SourceCapture>(SourceCapture::Kind::Pipe,
                        std::filesystem::path{}, std::wstring{}, sourceId);
                } else {
                    if (type != L"image") continue;
                    const auto path = source.GetNamedString(L"image_path", L"");
                    const std::filesystem::path imagePath(std::wstring(path.c_str()));
                    if (path.empty() || !imagePath.is_absolute()) continue;
                    layer.imagePath = imagePath;
                    if (FAILED(LoadImage(layer))) continue;
                }
                if (layer.pixelWidth && layer.pixelHeight) {
                    const auto area = static_cast<uint64_t>(layer.pixelWidth) * layer.pixelHeight;
                    if (area > kMaxTexturePixels || pixelsBudget + area > kMaxSceneTexturePixels) continue;
                    pixelsBudget += area;
                }
                if (version >= 3) {
                    const auto transformValue = source.GetNamedValue(L"transform", nullptr);
                    if (transformValue && transformValue.ValueType() != JsonValueType::Null) {
                        const auto transform = transformValue.GetObject();
                        const float x = static_cast<float>(transform.GetNamedNumber(L"x"));
                        const float y = static_cast<float>(transform.GetNamedNumber(L"y"));
                        const float w = static_cast<float>(transform.GetNamedNumber(L"width"));
                        const float h = static_cast<float>(transform.GetNamedNumber(L"height"));
                        const float opacity = static_cast<float>(transform.GetNamedNumber(L"opacity"));
                        const float rotation = static_cast<float>(transform.GetNamedNumber(L"rotation", 0));
                        if (std::isfinite(x) && std::isfinite(y) && std::isfinite(w) && std::isfinite(h) &&
                            std::isfinite(opacity) && std::isfinite(rotation) && w >= 1 && h >= 1 &&
                            w <= 16384 && h <= 16384 && opacity >= 0 && opacity <= 1 && rotation >= -180 && rotation <= 180) {
                            layer.x = x; layer.y = y; layer.width = w; layer.height = h;
                            layer.opacity = opacity; layer.rotation = rotation;
                        }
                    }
                }
                layers.push_back(std::move(layer));
            }
        }
        m_layers = std::move(layers);
        m_hasScene = true;
        m_lastWrite = std::filesystem::last_write_time(m_sceneFile, ec);
        return S_OK;
    } catch (const winrt::hresult_error& error) {
        return error.code();
    } catch (...) {
        return HRESULT_FROM_WIN32(ERROR_INVALID_DATA);
    }
}

HRESULT SceneCompositor::DrawLayer(const Layer& layer) {
    const float scale = std::min(static_cast<float>(m_width) / kCanvasWidth, static_cast<float>(m_height) / kCanvasHeight);
    const float offsetX = (m_width - kCanvasWidth * scale) * 0.5f;
    const float offsetY = (m_height - kCanvasHeight * scale) * 0.5f;
    const float halfW = layer.width * 0.5f, halfH = layer.height * 0.5f;
    const float centerX = layer.x + halfW, centerY = layer.y + halfH;
    const float radians = layer.rotation * 0.017453292519943295f;
    const float cs = std::cos(radians), sn = std::sin(radians);
    const std::array<std::array<float, 4>, 4> corners{{
        {-halfW,-halfH,0,0}, {halfW,-halfH,1,0}, {-halfW,halfH,0,1}, {halfW,halfH,1,1}
    }};
    Vertex vertices[4]{};
    for (size_t i = 0; i < corners.size(); ++i) {
        const float localX = corners[i][0], localY = corners[i][1];
        const float px = centerX + localX * cs - localY * sn;
        const float py = centerY + localX * sn + localY * cs;
        const float screenX = offsetX + px * scale, screenY = offsetY + py * scale;
        vertices[i] = {screenX / m_width * 2 - 1, 1 - screenY / m_height * 2,
            corners[i][2], corners[i][3], layer.opacity};
    }
    D3D11_MAPPED_SUBRESOURCE mapped{};
    HRESULT hr = m_context->Map(m_vertexBuffer.Get(), 0, D3D11_MAP_WRITE_DISCARD, 0, &mapped);
    if (FAILED(hr)) return hr;
    std::memcpy(mapped.pData, vertices, sizeof(vertices));
    m_context->Unmap(m_vertexBuffer.Get(), 0);
    const UINT stride = sizeof(Vertex), offset = 0;
    m_context->IASetInputLayout(m_inputLayout.Get());
    m_context->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLESTRIP);
    ID3D11Buffer* vb = m_vertexBuffer.Get();
    m_context->IASetVertexBuffers(0, 1, &vb, &stride, &offset);
    m_context->VSSetShader(m_vertexShader.Get(), nullptr, 0);
    m_context->PSSetShader(m_pixelShader.Get(), nullptr, 0);
    ID3D11ShaderResourceView* view = layer.texture.Get();
    m_context->PSSetShaderResources(0, 1, &view);
    ID3D11SamplerState* sampler = m_sampler.Get();
    m_context->PSSetSamplers(0, 1, &sampler);
    const float factors[4]{0,0,0,0};
    m_context->OMSetBlendState(m_blend.Get(), factors, 0xffffffff);
    m_context->Draw(4, 0);
    view = nullptr;
    m_context->PSSetShaderResources(0, 1, &view);
    return S_OK;
}

HRESULT SceneCompositor::Render(BYTE* destination, DWORD length, LONG pitch) {
    if (!destination || !m_initialized || pitch <= 0 || static_cast<uint64_t>(pitch) * m_height > length) return E_INVALIDARG;
    std::lock_guard lock(m_mutex);
    const auto now = std::chrono::steady_clock::now();
    if (now >= m_nextRefresh) {
        m_nextRefresh = now + std::chrono::milliseconds(500);
        std::error_code ec;
        const auto write = std::filesystem::last_write_time(m_sceneFile, ec);
        if (!m_hasScene || (!ec && write != m_lastWrite)) {
            const HRESULT reload = ReloadScene();
            if (FAILED(reload)) OutputDebugStringW(L"Fenn camera: scene reload failed; retaining last valid scene.\n");
        }
    }
    if (!m_outputStarted) {
        for (UINT row = 0; row < m_height; ++row) {
            auto* pixels = destination + static_cast<size_t>(row) * pitch;
            std::memset(pixels, 0, static_cast<size_t>(m_width) * 4);
            for (UINT column = 0; column < m_width; ++column) pixels[static_cast<size_t>(column) * 4 + 3] = 255;
        }
        return S_OK;
    }
    const float clear[4]{0.035f, 0.04f, 0.045f, 1.0f};
    m_context->OMSetRenderTargets(1, m_targetView.GetAddressOf(), nullptr);
    D3D11_VIEWPORT viewport{0,0,static_cast<float>(m_width),static_cast<float>(m_height),0,1};
    m_context->RSSetViewports(1, &viewport);
    m_context->ClearRenderTargetView(m_targetView.Get(), clear);
    for (auto& layer : m_layers) {
        if (!layer.visible || !layer.dynamic || !layer.capture) continue;
        const auto frame = layer.capture->LatestFrame();
        if (!frame || frame == layer.uploadedFrame) continue;
        const UINT width = frame->width;
        const UINT height = frame->height;
        if (!width || !height || static_cast<uint64_t>(width) * height > 8ull * 1024 * 1024 ||
            frame->rgba.size() != static_cast<size_t>(width) * height * 4) continue;
        bool updateExisting = false;
        if (layer.texture && layer.pixelWidth == width && layer.pixelHeight == height) {
            ComPtr<ID3D11Resource> resource;
            layer.texture->GetResource(&resource);
            ComPtr<ID3D11Texture2D> texture;
            if (SUCCEEDED(resource.As(&texture))) {
                m_context->UpdateSubresource(texture.Get(), 0, nullptr, frame->rgba.data(), width * 4, 0);
                updateExisting = true;
            }
        }
        if (!updateExisting && FAILED(UploadTexture(layer, frame->rgba.data(), width, height))) continue;
        layer.uploadedFrame = frame;
        if (layer.width <= 0 || layer.height <= 0) {
            layer.width = static_cast<float>(width);
            layer.height = static_cast<float>(height);
            layer.x = (kCanvasWidth - layer.width) * 0.5f;
            layer.y = (kCanvasHeight - layer.height) * 0.5f;
        }
    }
    for (auto iter = m_layers.rbegin(); iter != m_layers.rend(); ++iter) {
        if (iter->visible && iter->texture) {
            const HRESULT hr = DrawLayer(*iter);
            if (FAILED(hr)) return hr;
        }
    }
    m_context->CopyResource(m_stagingTexture.Get(), m_targetTexture.Get());
    D3D11_MAPPED_SUBRESOURCE mapped{};
    HRESULT hr = m_context->Map(m_stagingTexture.Get(), 0, D3D11_MAP_READ, 0, &mapped);
    if (FAILED(hr)) return hr;
    for (UINT row = 0; row < m_height; ++row)
        std::memcpy(destination + static_cast<size_t>(row) * pitch,
            static_cast<const BYTE*>(mapped.pData) + static_cast<size_t>(row) * mapped.RowPitch, m_width * 4);
    m_context->Unmap(m_stagingTexture.Get(), 0);
    return S_OK;
}
