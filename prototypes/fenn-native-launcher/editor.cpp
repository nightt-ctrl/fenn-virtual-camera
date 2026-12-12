#define NOMINMAX
#include <windows.h>
#include <d3d11.h>
#include <commdlg.h>
#include <wincodec.h>
#include <wrl/client.h>
#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <nlohmann/json.hpp>
#include <stdexcept>
#include <string>
#include <vector>
#include "imgui.h"
#include "imgui_impl_win32.h"
#include "imgui_impl_dx11.h"

extern IMGUI_IMPL_API LRESULT ImGui_ImplWin32_WndProcHandler(HWND, UINT, WPARAM, LPARAM);

namespace {
using Microsoft::WRL::ComPtr;
constexpr wchar_t window_class[] = L"FennEditorPrototype";
UINT resize_width = 0;
UINT resize_height = 0;

void check(HRESULT result)
{
    if (FAILED(result)) {
        throw std::runtime_error("Direct3D could not initialize or render the preview.");
    }
}

struct Scene {
    std::string name;
    ComPtr<ID3D11ShaderResourceView> image;
    UINT image_width = 0;
    UINT image_height = 0;
    bool loaded_image = false;
    bool image_visible = true;
    std::string image_name;
    std::filesystem::path image_path;
    std::string image_error;
    std::string source_message;
    int selected_input = 0;

};

struct Preview {
    ComPtr<ID3D11Device> device;
    ComPtr<ID3D11DeviceContext> context;
    ComPtr<IDXGISwapChain> swap_chain;
    ComPtr<ID3D11RenderTargetView> target;
    std::vector<Scene> scenes{Scene{"Scene 1"}};
    size_t selected_scene = 0;
    unsigned next_scene_number = 2;
    char rename_buffer[256] = "Scene 1";
    std::filesystem::path scenes_file;
    bool save_requested = false;
    bool load_failed = false;
    std::string storage_error;

    void load_scenes()
    {
        try {
            const wchar_t* data_dir = _wgetenv(L"FENN_DATA_DIR");
            if (data_dir && *data_dir) {
                scenes_file = std::filesystem::path(data_dir) / L"scenes.json";
            } else {
                const wchar_t* app_data = _wgetenv(L"APPDATA");
                if (!app_data || !*app_data) {
                    throw std::runtime_error("Scene storage folder is unavailable.");
                }
                scenes_file = std::filesystem::path(app_data) /
                    L"Fenn/plugin-data/fenn-native-launcher-check/scenes.json";
            }
            if (!std::filesystem::exists(scenes_file)) {
                return;
            }
            if (std::filesystem::file_size(scenes_file) > 1024 * 1024) {
                throw std::runtime_error("Scene file is too large.");
            }
            std::ifstream input(scenes_file);
            const auto document = nlohmann::json::parse(input);
            if (document.at("version") != 1 || !document.at("scenes").is_array() ||
                document.at("scenes").empty()) {
                throw std::runtime_error("Unsupported scene file.");
            }
            std::vector<Scene> restored;
            for (const auto& item : document.at("scenes")) {
                Scene scene{item.at("name").get<std::string>()};
                if (scene.name.size() > 255 ||
                    scene.name.find_first_not_of(" \t\r\n") == std::string::npos ||
                    scene.name.find('\0') != std::string::npos) {
                    throw std::runtime_error("Invalid scene name.");
                }
                scene.image_visible = item.at("visible").get<bool>();
                const auto path = item.at("image_path").get<std::string>();
                if (!path.empty()) {
                    scene.image_path = std::filesystem::u8path(path);
                    if (!scene.image_path.is_absolute() || path.find('\0') != std::string::npos) {
                        throw std::runtime_error("Invalid image path.");
                    }
                    const auto name = scene.image_path.filename().u8string();
                    scene.image_name.assign(name.begin(), name.end());
                    scene.loaded_image = true;
                }
                restored.push_back(std::move(scene));
            }
            const auto selected = document.at("selected_scene").get<size_t>();
            const auto next_number = document.at("next_scene_number").get<unsigned>();
            if (selected >= restored.size() || !next_number) {
                throw std::runtime_error("Invalid scene selection.");
            }
            scenes = std::move(restored);
            selected_scene = selected;
            next_scene_number = next_number;
            std::snprintf(rename_buffer, sizeof(rename_buffer), "%s", scenes[selected_scene].name.c_str());
        } catch (const std::exception&) {
            load_failed = true;
            storage_error = "Saved scenes could not be loaded. Autosave is paused to preserve the existing file.";
        }
    }

    void save_scenes()
    {
        if (load_failed) {
            return;
        }
        try {
            nlohmann::json items = nlohmann::json::array();
            for (const auto& scene : scenes) {
                const auto path = scene.image_path.u8string();
                items.push_back({
                    {"name", scene.name},
                    {"visible", scene.image_visible},
                    {"image_path", std::string(path.begin(), path.end())},
                });
            }
            const nlohmann::json document = {
                {"version", 1}, {"selected_scene", selected_scene},
                {"next_scene_number", next_scene_number}, {"scenes", items},
            };
            std::filesystem::create_directories(scenes_file.parent_path());
            auto temporary = scenes_file;
            temporary += L".tmp";
            {
                std::ofstream output(temporary, std::ios::binary | std::ios::trunc);
                output.exceptions(std::ios::failbit | std::ios::badbit);
                output << document.dump(2);
                output.close();
            }
            if (!MoveFileExW(temporary.c_str(), scenes_file.c_str(),
                             MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) {
                throw std::runtime_error("Could not publish saved scenes.");
            }
            storage_error.clear();
        } catch (const std::exception&) {
            storage_error = "Scenes could not be saved. Check the storage folder and use Retry Save.";
        }
    }

    void create_target()
    {
        ComPtr<ID3D11Texture2D> buffer;
        check(swap_chain->GetBuffer(0, IID_PPV_ARGS(&buffer)));
        check(device->CreateRenderTargetView(buffer.Get(), nullptr, &target));
    }

    void initialize(HWND window)
    {
        DXGI_SWAP_CHAIN_DESC description{};
        description.BufferCount = 2;
        description.BufferDesc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
        description.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
        description.OutputWindow = window;
        description.SampleDesc.Count = 1;
        description.Windowed = TRUE;
        description.SwapEffect = DXGI_SWAP_EFFECT_DISCARD;
        check(D3D11CreateDeviceAndSwapChain(
            nullptr, D3D_DRIVER_TYPE_HARDWARE, nullptr, D3D11_CREATE_DEVICE_BGRA_SUPPORT,
            nullptr, 0, D3D11_SDK_VERSION, &description, &swap_chain,
            &device, nullptr, &context));
        create_target();

        constexpr UINT width = 1280;
        constexpr UINT height = 720;
        constexpr std::uint32_t colors[] = {
            0xffdcdcdc, 0xff3dcae0, 0xffc3c444, 0xff63b145,
            0xffab57b0, 0xff514dd3, 0xffbe6740,
        };
        std::vector<std::uint32_t> pixels(width * height);
        for (UINT y = 0; y < height; ++y) {
            for (UINT x = 0; x < width; ++x) {
                pixels[y * width + x] = colors[x * 7 / width];
            }
        }
        upload_image(width, height, pixels.data());
        load_scenes();
    }

    void upload_image(UINT width, UINT height, const void* pixels)
    {
        auto& scene = scenes[selected_scene];
        D3D11_TEXTURE2D_DESC texture{};
        texture.Width = width;
        texture.Height = height;
        texture.MipLevels = 1;
        texture.ArraySize = 1;
        texture.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
        texture.SampleDesc.Count = 1;
        texture.Usage = D3D11_USAGE_IMMUTABLE;
        texture.BindFlags = D3D11_BIND_SHADER_RESOURCE;
        D3D11_SUBRESOURCE_DATA data{pixels, width * 4, 0};
        ComPtr<ID3D11Texture2D> resource;
        check(device->CreateTexture2D(&texture, &data, &resource));
        ComPtr<ID3D11ShaderResourceView> replacement;
        check(device->CreateShaderResourceView(resource.Get(), nullptr, &replacement));
        scene.image = std::move(replacement);
        scene.image_width = width;
        scene.image_height = height;
    }

    void open_image(HWND window)
    {
        auto& scene = scenes[selected_scene];
        wchar_t filename[32768]{};
        OPENFILENAMEW dialog{};
        dialog.lStructSize = sizeof(dialog);
        dialog.hwndOwner = window;
        dialog.lpstrFilter = L"Images (PNG, JPEG, BMP)\0*.png;*.jpg;*.jpeg;*.bmp\0\0";
        dialog.lpstrFile = filename;
        dialog.nMaxFile = 32768;
        dialog.Flags = OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST | OFN_NOCHANGEDIR;
        if (!GetOpenFileNameW(&dialog)) {
            if (CommDlgExtendedError()) {
                scene.image_error = "The image picker could not open. Try again.";
            }
            return;
        }
        if (load_image(filename)) {
            save_requested = true;
        }
    }

    bool load_image(const std::filesystem::path& filename)
    {
        auto& scene = scenes[selected_scene];
        try {
            ComPtr<IWICImagingFactory> factory;
            if (FAILED(CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER,
                                        IID_PPV_ARGS(&factory)))) {
                throw std::runtime_error("Windows image decoding is unavailable.");
            }
            ComPtr<IWICBitmapDecoder> decoder;
            if (FAILED(factory->CreateDecoderFromFilename(
                    filename.c_str(), nullptr, GENERIC_READ, WICDecodeMetadataCacheOnLoad, &decoder))) {
                throw std::runtime_error("Cannot read this image. Choose a PNG, JPEG, or BMP file.");
            }
            GUID format{};
            check(decoder->GetContainerFormat(&format));
            if (format != GUID_ContainerFormatPng && format != GUID_ContainerFormatJpeg &&
                format != GUID_ContainerFormatBmp) {
                throw std::runtime_error("Choose a PNG, JPEG, or BMP file.");
            }
            ComPtr<IWICBitmapFrameDecode> frame;
            check(decoder->GetFrame(0, &frame));
            UINT width = 0;
            UINT height = 0;
            check(frame->GetSize(&width, &height));
            if (!width || !height || width > 16384 || height > 16384 ||
                static_cast<std::uint64_t>(width) * height > 40'000'000) {
                throw std::runtime_error("Choose an image up to 40 megapixels and 16384 pixels per side.");
            }
            ComPtr<IWICFormatConverter> converter;
            check(factory->CreateFormatConverter(&converter));
            check(converter->Initialize(frame.Get(), GUID_WICPixelFormat32bppRGBA,
                WICBitmapDitherTypeNone, nullptr, 0, WICBitmapPaletteTypeCustom));
            const UINT stride = width * 4;
            std::vector<BYTE> pixels(static_cast<size_t>(stride) * height);
            if (FAILED(converter->CopyPixels(nullptr, stride, static_cast<UINT>(pixels.size()), pixels.data()))) {
                throw std::runtime_error("Could not decode this image.");
            }
            const auto encoded_name = std::filesystem::path(filename).filename().u8string();
            std::string name(encoded_name.begin(), encoded_name.end());
            upload_image(width, height, pixels.data());
            scene.image_name = std::move(name);
            scene.image_path = filename;
            scene.loaded_image = true;
            scene.image_visible = true;
            scene.image_error.clear();
            return true;
        } catch (const std::exception& error) {
            scene.image_error = error.what();
            return false;
        }
    }

    void render(HWND window)
    {
        if (resize_width && resize_height) {
            context->OMSetRenderTargets(0, nullptr, nullptr);
            target.Reset();
            check(swap_chain->ResizeBuffers(0, resize_width, resize_height, DXGI_FORMAT_UNKNOWN, 0));
            resize_width = resize_height = 0;
            create_target();
        }
        ImGui_ImplDX11_NewFrame();
        ImGui_ImplWin32_NewFrame();
        ImGui::NewFrame();
        const auto* viewport = ImGui::GetMainViewport();
        ImGui::SetNextWindowPos(viewport->WorkPos);
        ImGui::SetNextWindowSize(viewport->WorkSize);
        ImGui::Begin("Editor", nullptr, ImGuiWindowFlags_NoDecoration |
            ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings);
        ImGui::TextUnformatted("Fenn Virtual Camera");
        ImGui::SameLine();
        ImGui::TextDisabled("Virtual Camera: stopped");
        if (!storage_error.empty()) {
            ImGui::TextWrapped("%s", storage_error.c_str());
            if (!load_failed && ImGui::Button("Retry Save")) {
                save_requested = true;
            }
        }
        ImGui::Separator();
        const float panel_width = std::min(220.0f, ImGui::GetContentRegionAvail().x * 0.25f);
        ImGui::BeginChild("Scenes", ImVec2(panel_width, 0), ImGuiChildFlags_Borders);
        ImGui::TextUnformatted("Scenes");
        if (ImGui::Button("New Scene")) {
            scenes.push_back(Scene{"Scene " + std::to_string(next_scene_number++)});
            selected_scene = scenes.size() - 1;
            save_requested = true;
            std::snprintf(rename_buffer, sizeof(rename_buffer), "%s", scenes[selected_scene].name.c_str());
        }
        ImGui::Separator();
        for (size_t index = 0; index < scenes.size(); ++index) {
            ImGui::PushID(static_cast<int>(index));
            const auto position = ImGui::GetCursorScreenPos();
            if (ImGui::Selectable("##Scene", index == selected_scene)) {
                selected_scene = index;
                save_requested = true;
                std::snprintf(rename_buffer, sizeof(rename_buffer), "%s", scenes[index].name.c_str());
            }
            ImGui::GetWindowDrawList()->AddText(position, ImGui::GetColorU32(ImGuiCol_Text), scenes[index].name.c_str());
            ImGui::PopID();
        }
        ImGui::Separator();
        ImGui::SetNextItemWidth(-1.0f);
        ImGui::InputText("##SceneName", rename_buffer, sizeof(rename_buffer));
        ImGui::BeginDisabled(std::string(rename_buffer).find_first_not_of(" \t\r\n") == std::string::npos);
        if (ImGui::Button("Rename")) {
            scenes[selected_scene].name = rename_buffer;
            save_requested = true;
        }
        ImGui::EndDisabled();
        ImGui::BeginDisabled(scenes.size() == 1);
        if (ImGui::Button("Delete Scene")) {
            scenes.erase(scenes.begin() + selected_scene);
            save_requested = true;
            selected_scene = std::min(selected_scene, scenes.size() - 1);
            std::snprintf(rename_buffer, sizeof(rename_buffer), "%s", scenes[selected_scene].name.c_str());
        }
        ImGui::EndDisabled();
        ImGui::EndChild();
        ImGui::SameLine();
        auto& scene = scenes[selected_scene];
        if (scene.loaded_image && !scene.image && scene.image_error.empty()) {
            const bool visible = scene.image_visible;
            load_image(scene.image_path);
            scene.image_visible = visible;
        }
        ImGui::BeginChild("Sources", ImVec2(panel_width, 0), ImGuiChildFlags_Borders);
        ImGui::TextUnformatted("Sources");
        constexpr const char* input_types[] = {
            "Image", "Webcam", "Video file", "Screen capture", "Window capture",
        };
        ImGui::SetNextItemWidth(-1.0f);
        ImGui::Combo("##InputType", &scene.selected_input, input_types, IM_ARRAYSIZE(input_types));
        if (ImGui::Button("Add Source", ImVec2(-1.0f, 0.0f))) {
            if (scene.selected_input == 0) {
                open_image(window);
                scene.source_message.clear();
            } else {
                scene.source_message = std::string(input_types[scene.selected_input]) + " input is not connected yet.";
            }
        }
        ImGui::Separator();
        ImGui::TextUnformatted("Virtual Camera");
        ImGui::TextDisabled("Camera engine is not connected");
        ImGui::BeginDisabled();
        ImGui::Button("Start Virtual Camera", ImVec2(-1.0f, 0.0f));
        ImGui::EndDisabled();
        ImGui::Separator();
        if (scene.loaded_image) {
            ImGui::TextWrapped("%s", scene.image_name.c_str());
            if (ImGui::Checkbox("Visible", &scene.image_visible)) {
                save_requested = true;
            }
            if (ImGui::Button("Remove")) {
                scene.image.Reset();
                scene.image_name.clear();
                scene.image_path.clear();
                save_requested = true;
                scene.loaded_image = false;
                scene.image_visible = true;
                scene.image_width = scene.image_height = 0;
                scene.image_error.clear();
            }
        } else {
            ImGui::TextDisabled("No image loaded");
        }
        if (!scene.image_error.empty()) {
            ImGui::TextWrapped("%s", scene.image_error.c_str());
        }
        if (!scene.source_message.empty()) {
            ImGui::TextWrapped("%s", scene.source_message.c_str());
        }
        ImGui::EndChild();
        ImGui::SameLine();
        ImGui::BeginChild("Preview", ImVec2(0, 0));
        ImGui::TextUnformatted("Preview");
        ImGui::Separator();
        if (scene.image && scene.image_visible) {
            ImGui::TextDisabled("%s - %u x %u", scene.loaded_image ? "Image" : "Test texture",
                                scene.image_width, scene.image_height);
            const auto available = ImGui::GetContentRegionAvail();
            const float ratio = static_cast<float>(scene.image_width) / scene.image_height;
            const float width = std::max(1.0f, std::min(available.x, available.y * ratio));
            ImGui::SetCursorPosX(ImGui::GetCursorPosX() + (available.x - width) * 0.5f);
            ImGui::Image(scene.image.Get(), ImVec2(width, width / ratio));
        } else {
            ImGui::TextDisabled(scene.loaded_image ? "Image hidden" : "Open an image to preview it.");
        }
        ImGui::EndChild();
        ImGui::End();
        if (save_requested) {
            save_requested = false;
            save_scenes();
        }
        ImGui::Render();
        auto* view = target.Get();
        context->OMSetRenderTargets(1, &view, nullptr);
        constexpr float clear[] = {0.08f, 0.09f, 0.11f, 1.0f};
        context->ClearRenderTargetView(view, clear);
        ImGui_ImplDX11_RenderDrawData(ImGui::GetDrawData());
        const HRESULT presented = swap_chain->Present(1, 0);
        check(presented);
        if (presented == DXGI_STATUS_OCCLUDED) {
            Sleep(100);
        }
    }
};

LRESULT CALLBACK window_proc(HWND window, UINT message, WPARAM wparam, LPARAM lparam)
{
    if (ImGui_ImplWin32_WndProcHandler(window, message, wparam, lparam)) {
        return 1;
    }
    switch (message) {
    case WM_SIZE:
        if (wparam != SIZE_MINIMIZED) {
            resize_width = LOWORD(lparam);
            resize_height = HIWORD(lparam);
        }
        return 0;
    case WM_DESTROY:
        PostQuitMessage(0);
        return 0;
    default:
        return DefWindowProcW(window, message, wparam, lparam);
    }
}
}

int WINAPI wWinMain(HINSTANCE instance, HINSTANCE, PWSTR, int show)
{
    if (HWND existing = FindWindowW(window_class, nullptr)) {
        ShowWindow(existing, SW_RESTORE);
        SetForegroundWindow(existing);
        return 0;
    }
    ImGui_ImplWin32_EnableDpiAwareness();
    WNDCLASSW type{};
    type.lpfnWndProc = window_proc;
    type.hInstance = instance;
    type.lpszClassName = window_class;
    type.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    if (!RegisterClassW(&type)) {
        return 1;
    }
    HWND window = CreateWindowExW(
        0, window_class, L"Fenn Virtual Camera - Editor Prototype",
        WS_OVERLAPPEDWINDOW, CW_USEDEFAULT, CW_USEDEFAULT, 1000, 700,
        nullptr, nullptr, instance, nullptr);
    if (!window) {
        UnregisterClassW(window_class, instance);
        return 1;
    }
    if (FAILED(CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED))) {
        DestroyWindow(window);
        UnregisterClassW(window_class, instance);
        return 1;
    }
    IMGUI_CHECKVERSION();
    ImGui::CreateContext();
    ImGui::GetIO().IniFilename = nullptr;
    ImGui::GetIO().ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard;
    ImGui::StyleColorsDark();
    ImGui::GetStyle().WindowPadding = ImVec2(20, 20);
    const float scale = ImGui_ImplWin32_GetDpiScaleForHwnd(window);
    ImGui::GetStyle().ScaleAllSizes(scale);
    ImGui::GetStyle().FontScaleDpi = scale;
    bool platform_initialized = false;
    bool renderer_initialized = false;
    int exit_code = 0;
    try {
        Preview preview;
        preview.initialize(window);
        platform_initialized = ImGui_ImplWin32_Init(window);
        renderer_initialized = ImGui_ImplDX11_Init(preview.device.Get(), preview.context.Get());
        if (!platform_initialized || !renderer_initialized) {
            throw std::runtime_error("Could not initialize the editor interface.");
        }
        ShowWindow(window, show);
        bool done = false;
        while (!done) {
            MSG message{};
            while (PeekMessageW(&message, nullptr, 0, 0, PM_REMOVE)) {
                if (message.message == WM_QUIT) {
                    done = true;
                }
                TranslateMessage(&message);
                DispatchMessageW(&message);
            }
            if (done) {
                break;
            }
            if (IsIconic(window)) {
                WaitMessage();
                continue;
            }
            preview.render(window);
        }
    } catch (const std::exception& error) {
        MessageBoxA(window, error.what(), "Fenn editor error", MB_OK | MB_ICONERROR);
        exit_code = 1;
    }
    if (renderer_initialized) {
        ImGui_ImplDX11_Shutdown();
    }
    if (platform_initialized) {
        ImGui_ImplWin32_Shutdown();
    }
    ImGui::DestroyContext();
    if (IsWindow(window)) {
        DestroyWindow(window);
    }
    UnregisterClassW(window_class, instance);
    CoUninitialize();
    return exit_code;
}
