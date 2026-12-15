#define NOMINMAX
#include <windows.h>
#include <TlHelp32.h>
#include <shellapi.h>
#include <winreg.h>
#include <d3d11.h>
#include <dwmapi.h>
#include <commdlg.h>
#include <wincodec.h>
#include <wrl/client.h>
#include <algorithm>
#include <array>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <nlohmann/json.hpp>
#include <stdexcept>
#include <string>
#include <set>
#include <optional>
#include <vector>
#include <utility>
#include <unordered_map>
#include <memory>
#include "imgui.h"
#include "imgui_impl_win32.h"
#include "imgui_impl_dx11.h"
#include "image_transform.hpp"
#include "text_source.hpp"
#include "tile_controls.hpp"
#include "camera-engine/source_capture.h"

extern IMGUI_IMPL_API LRESULT ImGui_ImplWin32_WndProcHandler(HWND, UINT, WPARAM, LPARAM);

namespace {
using Microsoft::WRL::ComPtr;
constexpr wchar_t window_class[] = L"FennEditorPrototype";
constexpr wchar_t camera_clsid_key[] = L"SOFTWARE\\Classes\\CLSID\\{7B89B92E-FE71-42D0-8A41-E137D06EA184}\\InprocServer32";
UINT resize_width = 0;
UINT resize_height = 0;
float ui_scale = 1.0f;
ImFont* heading_font = nullptr;

bool camera_is_installed()
{
    HKEY key = nullptr;
    const auto result = RegOpenKeyExW(HKEY_LOCAL_MACHINE, camera_clsid_key, 0, KEY_READ, &key);
    if (result != ERROR_SUCCESS) return false;
    wchar_t dll_path[32768]{};
    DWORD bytes = sizeof(dll_path);
    const auto value_result = RegQueryValueExW(key, nullptr, nullptr, nullptr,
        reinterpret_cast<BYTE*>(dll_path), &bytes);
    RegCloseKey(key);
    return value_result == ERROR_SUCCESS && dll_path[0] != L'\0' && GetFileAttributesW(dll_path) != INVALID_FILE_ATTRIBUTES;
}

HANDLE begin_camera_install(const std::filesystem::path& sceneDirectory)
{
    wchar_t executable[32768]{};
    const auto length = GetModuleFileNameW(nullptr, executable, static_cast<DWORD>(std::size(executable)));
    if (length == 0 || length >= std::size(executable)) return nullptr;
    const auto script = std::filesystem::path(executable).parent_path() / L"camera-engine/install-camera.ps1";
    if (!std::filesystem::is_regular_file(script)) {
        SetLastError(ERROR_FILE_NOT_FOUND);
        return nullptr;
    }
    const auto parameters = L"-NoProfile -ExecutionPolicy Bypass -WindowStyle Hidden -File \"" + script.wstring() +
        L"\" -SceneDirectory \"" + sceneDirectory.wstring() + L"\"";
    SHELLEXECUTEINFOW launch{};
    launch.cbSize = sizeof(launch);
    launch.fMask = SEE_MASK_NOCLOSEPROCESS;
    launch.lpVerb = L"runas";
    launch.lpFile = L"powershell.exe";
    launch.lpParameters = parameters.c_str();
    launch.nShow = SW_HIDE;
    if (!ShellExecuteExW(&launch)) return nullptr;
    return launch.hProcess;
}

enum class Tool { Add, Edit, Remove, Up, Down, Eye };

bool tool_button(const char* id, Tool tool, const char* tooltip)
{
    ImGui::PushID(id);
    const bool clicked = ImGui::Button("##tool", ImVec2(36 * ui_scale, 36 * ui_scale));
    const auto low = ImGui::GetItemRectMin();
    const auto high = ImGui::GetItemRectMax();
    const ImVec2 center((low.x + high.x) * 0.5f, (low.y + high.y) * 0.5f);
    const float unit = ui_scale;
    const auto color = ImGui::GetColorU32(ImGuiCol_Text);
    auto* draw = ImGui::GetWindowDrawList();
    auto line = [&](float x1, float y1, float x2, float y2) {
        draw->AddLine(ImVec2(center.x + x1 * unit, center.y + y1 * unit),
                      ImVec2(center.x + x2 * unit, center.y + y2 * unit), color, 1.5f * unit);
    };
    switch (tool) {
    case Tool::Add:
        line(-6, 0, 6, 0);
        line(0, -6, 0, 6);
        break;
    case Tool::Edit:
        line(-5, 5, 5, -5);
        line(-5, 5, -6, 7);
        line(-6, 7, -3, 6);
        line(3, -6, 6, -3);
        break;
    case Tool::Remove:
        line(-6, -4, 6, -4);
        line(-2, -7, 2, -7);
        line(-4, -4, -4, 6);
        line(-4, 6, 4, 6);
        line(4, 6, 4, -4);
        line(-1, -1, -1, 3);
        line(1, -1, 1, 3);
        break;
    case Tool::Up:
        line(0, 6, 0, -6);
        line(-5, -1, 0, -6);
        line(5, -1, 0, -6);
        break;
    case Tool::Down:
        line(0, -6, 0, 6);
        line(-5, 1, 0, 6);
        line(5, 1, 0, 6);
        break;
    case Tool::Eye:
        draw->AddBezierCubic(ImVec2(center.x - 7 * unit, center.y),
            ImVec2(center.x - 3 * unit, center.y - 6 * unit),
            ImVec2(center.x + 3 * unit, center.y - 6 * unit),
            ImVec2(center.x + 7 * unit, center.y), color, 1.5f * unit);
        draw->AddBezierCubic(ImVec2(center.x - 7 * unit, center.y),
            ImVec2(center.x - 3 * unit, center.y + 6 * unit),
            ImVec2(center.x + 3 * unit, center.y + 6 * unit),
            ImVec2(center.x + 7 * unit, center.y), color, 1.5f * unit);
        draw->AddCircle(center, 2 * unit, color, 12, 1.5f * unit);
        break;
    }
    if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled)) {
        ImGui::SetTooltip("%s", tooltip);
    }
    ImGui::PopID();
    return clicked;
}

bool list_row(const char* label, bool selected, float width = 0)
{
    ImGui::PushStyleColor(ImGuiCol_Button, ImGui::GetStyleColorVec4(
        selected ? ImGuiCol_Header : ImGuiCol_ChildBg));
    ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImGui::GetStyleColorVec4(ImGuiCol_HeaderHovered));
    ImGui::PushStyleColor(ImGuiCol_ButtonActive, ImGui::GetStyleColorVec4(ImGuiCol_HeaderActive));
    ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, 10 * ui_scale);
    ImGui::PushStyleVar(ImGuiStyleVar_FrameBorderSize, 0);
    const float row_width = width > 0 ? width : ImGui::GetContentRegionAvail().x;
    const bool clicked = ImGui::Button("##row", ImVec2(row_width, 40 * ui_scale));
    ImGui::PopStyleVar(2);
    ImGui::PopStyleColor(3);
    const auto low = ImGui::GetItemRectMin();
    const auto high = ImGui::GetItemRectMax();
    auto* draw = ImGui::GetWindowDrawList();
    const float inset = 14 * ui_scale;
    draw->PushClipRect(ImVec2(low.x + inset, low.y), ImVec2(high.x - inset, high.y), true);
    draw->AddText(ImVec2(low.x + inset, low.y + (40 * ui_scale - ImGui::GetFontSize()) * 0.5f),
                  ImGui::GetColorU32(ImGuiCol_Text), label);
    draw->PopClipRect();
    if (ImGui::IsItemHovered() && ImGui::CalcTextSize(label).x > row_width - 2 * inset) {
        ImGui::SetTooltip("%s", label);
    }
    return clicked;
}

void check(HRESULT result)
{
    if (FAILED(result)) {
        throw std::runtime_error("Direct3D could not initialize or render the preview.");
    }
}

std::string new_source_id()
{
    GUID guid{};
    check(CoCreateGuid(&guid));
    wchar_t text[40]{};
    StringFromGUID2(guid, text, 40);
    const std::wstring wide(text);
    const int bytes = WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS, wide.data(),
        static_cast<int>(wide.size()), nullptr, 0, nullptr, nullptr);
    if (bytes <= 0) throw std::runtime_error("Could not create a source identifier.");
    std::string result(static_cast<size_t>(bytes), '\0');
    if (WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS, wide.data(),
            static_cast<int>(wide.size()), result.data(), bytes, nullptr, nullptr) != bytes) {
        throw std::runtime_error("Could not create a source identifier.");
    }
    return result;
}

std::string text_source_name(const std::string& content)
{
    const auto line = content.substr(0, content.find_first_of("\r\n"));
    return line.empty() ? "Text (empty)" : "Text: " + line;
}

std::string wide_to_utf8(const std::wstring& value)
{
    if (value.empty()) return {};
    const int size = WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS, value.data(),
        static_cast<int>(value.size()), nullptr, 0, nullptr, nullptr);
    if (size <= 0) return {};
    std::string result(size, '\0');
    WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS, value.data(),
        static_cast<int>(value.size()), result.data(), size, nullptr, nullptr);
    return result;
}

std::wstring utf8_to_wide(const std::string& value)
{
    if (value.empty()) return {};
    const int size = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, value.data(),
        static_cast<int>(value.size()), nullptr, 0);
    if (size <= 0) return {};
    std::wstring result(size, L'\0');
    MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, value.data(),
        static_cast<int>(value.size()), result.data(), size);
    return result;
}

struct WindowChoice { std::wstring title; std::string utf8_title; };

BOOL CALLBACK enumerate_windows(HWND hwnd, LPARAM parameter)
{
    if (!IsWindowVisible(hwnd) || GetWindow(hwnd, GW_OWNER)) return TRUE;
    wchar_t class_name[128]{};
    GetClassNameW(hwnd, class_name, static_cast<int>(std::size(class_name)));
    if (wcscmp(class_name, L"FennEditorPrototype") == 0) return TRUE;
    const int length = GetWindowTextLengthW(hwnd);
    if (length <= 0 || length > 512) return TRUE;
    std::wstring title(static_cast<size_t>(length) + 1, L'\0');
    const int written = GetWindowTextW(hwnd, title.data(), length + 1);
    if (written <= 0) return TRUE;
    title.resize(written);
    auto* windows = reinterpret_cast<std::vector<WindowChoice>*>(parameter);
    windows->push_back({title, wide_to_utf8(title)});
    return TRUE;
}

struct EditorSource {
    std::string id;
    std::string type = "image";
    std::string window_title;
    std::string webcam_device;
    ComPtr<ID3D11ShaderResourceView> image;
    UINT image_width = 0;
    UINT image_height = 0;
    bool image_visible = true;
    std::string image_name;
    std::filesystem::path image_path;
    std::string image_error;
    std::optional<ImageTransform> transform;
    bool is_text = false;
    TextContent text;
    bool text_dirty = false;
    std::chrono::steady_clock::time_point text_render_due;
};

struct Scene {
    std::string name;
    std::vector<EditorSource> sources;
    size_t selected_source = 0;
    std::string source_message;
    std::string source_error;
    int selected_input = 0;
};

struct Preview {
    struct LivePreview {
        std::unique_ptr<SourceCapture> capture;
        std::shared_ptr<const SourceCapture::Frame> frame;
        ComPtr<ID3D11Texture2D> surface;
        ComPtr<ID3D11ShaderResourceView> texture;
    };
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
    bool transform_dirty = false;
    int preview_drag_mode = 0; // 0: none, 1: move, 2..5: corner resize.
    ImageTransform preview_drag_start;
    ImVec2 preview_drag_mouse;
    std::chrono::steady_clock::time_point transform_save_due;
    HANDLE camera_install_process = nullptr;
    bool camera_installed = camera_is_installed();
    std::string camera_setup_message;
    bool window_picker_requested = false;
    std::vector<WindowChoice> window_choices;
    std::unordered_map<std::string, LivePreview> live_previews;
    bool preview_started = false;
    bool camera_output_started = false;
    std::chrono::steady_clock::time_point preview_started_at;
    std::string preview_error;
    std::vector<SourceCapture::WebcamDevice> webcam_choices;
    bool webcam_picker_requested = false;
    bool webcam_choices_loaded = false;

    void ensure_capture_host()
    {
        if (selected_scene >= scenes.size()) return;
        const auto& current = scenes[selected_scene];
        const bool hasLiveSource = std::any_of(current.sources.begin(), current.sources.end(), [](const auto& source) {
            return source.image_visible && (source.type == "video" || source.type == "webcam" ||
                source.type == "screen" || source.type == "window");
        });
        if (!hasLiveSource) return;
        wchar_t executable[32768]{};
        const auto length = GetModuleFileNameW(nullptr, executable, static_cast<DWORD>(std::size(executable)));
        if (length == 0 || length >= std::size(executable)) return;
        const auto host = std::filesystem::path(executable).parent_path() / L"camera-engine/FennCaptureHost-0.0.15.exe";
        if (!std::filesystem::is_regular_file(host)) {
            camera_setup_message = "Capture helper missing. Reinstall the bundled Fenn plugin.";
            return;
        }
        std::wstring command = L"\"" + host.wstring() + L"\"";
        HANDLE snapshot = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
        if (snapshot != INVALID_HANDLE_VALUE) {
            PROCESSENTRY32W entry{};
            entry.dwSize = sizeof(entry);
            if (Process32FirstW(snapshot, &entry)) {
                do {
                    if (_wcsnicmp(entry.szExeFile, L"FennCaptureHost", 15) != 0) continue;
                    HANDLE oldProcess = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION | PROCESS_TERMINATE,
                        FALSE, entry.th32ProcessID);
                    if (!oldProcess) continue;
                    wchar_t oldPath[32768]{};
                    DWORD oldPathLength = static_cast<DWORD>(std::size(oldPath));
                    if (QueryFullProcessImageNameW(oldProcess, 0, oldPath, &oldPathLength)) {
                        const auto oldImage = std::filesystem::path(oldPath);
                        const bool sameDirectory = _wcsicmp(oldImage.parent_path().c_str(), host.parent_path().c_str()) == 0;
                        const bool sameImage = _wcsicmp(oldImage.c_str(), host.c_str()) == 0;
                        if (sameDirectory && !sameImage) {
                            TerminateProcess(oldProcess, ERROR_CANCELLED);
                            WaitForSingleObject(oldProcess, 1000);
                        }
                    }
                    CloseHandle(oldProcess);
                } while (Process32NextW(snapshot, &entry));
            }
            CloseHandle(snapshot);
        }
        STARTUPINFOW startup{};
        startup.cb = sizeof(startup);
        PROCESS_INFORMATION process{};
        const DWORD flags = DETACHED_PROCESS | CREATE_NEW_PROCESS_GROUP | CREATE_NO_WINDOW;
        BOOL started = CreateProcessW(host.c_str(), command.data(), nullptr, nullptr, FALSE,
            flags | CREATE_BREAKAWAY_FROM_JOB, nullptr, nullptr, &startup, &process);
        if (!started) started = CreateProcessW(host.c_str(), command.data(), nullptr, nullptr, FALSE,
            flags, nullptr, nullptr, &startup, &process);
        if (started) {
            CloseHandle(process.hThread);
            CloseHandle(process.hProcess);
            camera_setup_message.clear();
        } else {
            camera_setup_message = "Could not start the live capture helper.";
        }
    }

    static bool is_live(const EditorSource& source)
    {
        return source.type == "video" || source.type == "webcam" || source.type == "screen" || source.type == "window";
    }

    void update_live_preview_captures()
    {
        std::set<std::string> wanted;
        if (preview_started && selected_scene < scenes.size()) {
            auto& current = scenes[selected_scene];
            size_t count = 0;
            for (const auto& source : current.sources) {
                if (!source.image_visible || !is_live(source) || count++ >= 2) continue;
                wanted.insert(source.id);
                if (live_previews.contains(source.id)) continue;
                try {
                    SourceCapture::Kind kind = SourceCapture::Kind::Video;
                    if (source.type == "webcam") kind = SourceCapture::Kind::Webcam;
                    else if (source.type == "screen") kind = SourceCapture::Kind::Screen;
                    else if (source.type == "window") kind = SourceCapture::Kind::Window;
                    LivePreview preview;
                    preview.capture = std::make_unique<SourceCapture>(kind, source.image_path,
                        utf8_to_wide(source.window_title), source.id, utf8_to_wide(source.webcam_device));
                    live_previews.emplace(source.id, std::move(preview));
                } catch (...) {
                    preview_error = "Could not start preview capture.";
                }
            }
        }
        for (auto item = live_previews.begin(); item != live_previews.end();) {
            if (!wanted.contains(item->first)) item = live_previews.erase(item);
            else ++item;
        }
        for (auto& [id, preview] : live_previews) {
            const auto frame = preview.capture->LatestFrame();
            if (!frame || frame == preview.frame || !frame->width || !frame->height) continue;
            if (frame->rgba.size() != static_cast<size_t>(frame->width) * frame->height * 4) continue;
            D3D11_TEXTURE2D_DESC description{};
            description.Width = frame->width;
            description.Height = frame->height;
            description.MipLevels = 1;
            description.ArraySize = 1;
            description.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
            description.SampleDesc.Count = 1;
            description.Usage = D3D11_USAGE_DEFAULT;
            description.BindFlags = D3D11_BIND_SHADER_RESOURCE;
            if (!preview.surface || preview.frame->width != frame->width || preview.frame->height != frame->height) {
                D3D11_SUBRESOURCE_DATA initial{};
                initial.pSysMem = frame->rgba.data();
                initial.SysMemPitch = frame->width * 4;
                ComPtr<ID3D11Texture2D> surface;
                ComPtr<ID3D11ShaderResourceView> view;
                if (FAILED(device->CreateTexture2D(&description, &initial, &surface)) ||
                    FAILED(device->CreateShaderResourceView(surface.Get(), nullptr, &view))) continue;
                preview.surface = std::move(surface);
                preview.texture = std::move(view);
            } else {
                context->UpdateSubresource(preview.surface.Get(), 0, nullptr, frame->rgba.data(), frame->width * 4, 0);
            }
            preview.frame = frame;
            preview_error.clear();
        }
    }

    void update_camera_setup()
    {
        if (!camera_install_process || WaitForSingleObject(camera_install_process, 0) != WAIT_OBJECT_0) return;
        DWORD exit_code = ERROR_GEN_FAILURE;
        GetExitCodeProcess(camera_install_process, &exit_code);
        CloseHandle(camera_install_process);
        camera_install_process = nullptr;
        camera_installed = camera_is_installed();
        if (exit_code == 0 && camera_installed) {
            camera_setup_message = "Select Fenn Virtual Camera in your video app.";
        } else {
            camera_setup_message = "Camera setup failed. Check Windows permissions and try again.";
        }
    }

    void request_transform_save()
    {
        transform_dirty = true;
        transform_save_due = std::chrono::steady_clock::now() + std::chrono::milliseconds(250);
    }

    void save_pending_changes()
    {
        // Flush pending text edits before storing their final native dimensions.
        for (auto& scene : scenes)
            for (auto& source : scene.sources)
                if (source.is_text && source.text_dirty) load_text(source);
        if (save_requested || transform_dirty) {
            save_requested = false;
            transform_dirty = false;
            save_scenes();
        }
    }

    void load_scenes()
    {
        try {
            SceneFileGuard scene_guard;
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
            camera_output_started = document.value("camera_started", false);
            if ((document.at("version") != 1 && document.at("version") != 2 &&
                 document.at("version") != 3 && document.at("version") != 4 &&
                 document.at("version") != 5 && document.at("version") != 6) || !document.at("scenes").is_array() ||
                document.at("scenes").empty()) {
                throw std::runtime_error("Unsupported scene file.");
            }
            std::vector<Scene> restored;
            std::set<std::string> source_ids;
            for (const auto& item : document.at("scenes")) {
                Scene scene{item.at("name").get<std::string>()};
                if (scene.name.size() > 255 ||
                    scene.name.find_first_not_of(" \t\r\n") == std::string::npos ||
                    scene.name.find('\0') != std::string::npos) {
                    throw std::runtime_error("Invalid scene name.");
                }
                auto source_items = nlohmann::json::array();
                if (document.at("version") == 1) {
                    if (!item.at("image_path").get<std::string>().empty()) {
                        source_items.push_back({
                            {"id", new_source_id()}, {"visible", item.at("visible")},
                            {"image_path", item.at("image_path")},
                        });
                    }
                } else {
                    source_items = item.at("sources");
                    scene.selected_source = item.at("selected_source").get<size_t>();
                }
                if (!source_items.is_array()) {
                    throw std::runtime_error("Invalid source list.");
                }
                for (const auto& entry : source_items) {
                    EditorSource source;
                    source.id = entry.at("id").get<std::string>();
                    if (source.id.empty() || source.id.size() > 64 || source.id.find('\0') != std::string::npos ||
                        !source_ids.insert(source.id).second) {
                        throw std::runtime_error("Invalid source identifier.");
                    }
                    source.image_visible = entry.at("visible").get<bool>();
                    if (document.at("version") >= 5) {
                        const auto type = entry.at("type").get<std::string>();
                        if (type != "image" && type != "text" && type != "video" &&
                            type != "webcam" && type != "screen" && type != "window")
                            throw std::runtime_error("Invalid source type.");
                        source.type = type;
                        source.is_text = type == "text";
                    }
                    if (source.is_text) {
                        const auto& text = entry.at("text");
                        source.text.content = text.at("content").get<std::string>();
                        source.text.font_size = text.at("font_size").get<float>();
                        const auto& color = text.at("color");
                        if (!color.is_array() || color.size() != 4) throw std::runtime_error("Invalid text color.");
                        source.text.color = color.get<std::array<float, 4>>();
                        text_to_wide(source.text.content);
                        if (!valid_text_style(source.text)) throw std::runtime_error("Invalid text style.");
                        source.image_name = text_source_name(source.text.content);
                    } else if (source.type == "image" || source.type == "video") {
                        const auto field = source.type == "video" ? "file_path" : "image_path";
                        const auto path = entry.at(field).get<std::string>();
                        source.image_path = std::filesystem::path(utf8_to_wide(path));
                        if (path.empty() || !source.image_path.is_absolute() || path.find('\0') != std::string::npos) {
                            throw std::runtime_error("Invalid source file path.");
                        }
                        const auto name = source.image_path.filename().u8string();
                        source.image_name.assign(name.begin(), name.end());
                        if (source.type == "video") {
                            source.image_width = 640;
                            source.image_height = 360;
                            if (!source.transform) source.transform = fit_image_to_canvas(640, 360);
                        }
                    } else if (source.type == "window") {
                        source.window_title = entry.at("window_title").get<std::string>();
                        if (source.window_title.empty() || source.window_title.size() > 512 ||
                            source.window_title.find('\0') != std::string::npos || utf8_to_wide(source.window_title).empty())
                            throw std::runtime_error("Invalid window title.");
                        source.image_name = "Window: " + source.window_title;
                        source.image_width = 640;
                        source.image_height = 360;
                        if (!source.transform) source.transform = fit_image_to_canvas(640, 360);
                    } else if (source.type == "webcam" || source.type == "screen") {
                        if (source.type == "webcam" && entry.contains("webcam_device")) {
                            source.webcam_device = entry.at("webcam_device").get<std::string>();
                            if (source.webcam_device.size() > 2048 ||
                                (!source.webcam_device.empty() && utf8_to_wide(source.webcam_device).empty()))
                                throw std::runtime_error("Invalid webcam device.");
                        }
                        source.image_name = source.type == "webcam" ? "Webcam" : "Screen capture";
                        source.image_width = 1920;
                        source.image_height = 1080;
                        if (!source.transform) source.transform = fit_image_to_canvas(source.image_width, source.image_height);
                    } else {
                        const auto path = entry.at("image_path").get<std::string>();
                        source.image_path = std::filesystem::path(utf8_to_wide(path));
                        if (path.empty() || !source.image_path.is_absolute()) throw std::runtime_error("Invalid image path.");
                    }
                    if ((document.at("version") >= 3) && !entry.at("transform").is_null()) {
                        const auto& saved = entry.at("transform");
                        ImageTransform transform;
                        int* fields[] = {&transform.x, &transform.y, &transform.width, &transform.height};
                        const char* keys[] = {"x", "y", "width", "height"};
                        for (int index = 0; index < 4; ++index) {
                            const auto& field = saved.at(keys[index]);
                            if (!field.is_number_integer()) {
                                throw std::runtime_error("Invalid transform coordinate.");
                            }
                            if (field.is_number_unsigned() && field.get<std::uint64_t>() > transform_limit) {
                                throw std::runtime_error("Transform coordinate is out of range.");
                            }
                            const auto number = field.get<std::int64_t>();
                            if (number < -transform_limit || number > transform_limit) {
                                throw std::runtime_error("Transform coordinate is out of range.");
                            }
                            *fields[index] = static_cast<int>(number);
                        }
                        transform.opacity = saved.at("opacity").get<float>();
                        if (document.at("version") >= 4)
                            transform.rotation = saved.at("rotation").get<float>();
                        if (!valid_transform(transform)) {
                            throw std::runtime_error("Invalid source transform.");
                        }
                        source.transform = transform;
                    }
                    scene.sources.push_back(std::move(source));
                }
                if (scene.sources.empty() ? scene.selected_source != 0 :
                    scene.selected_source >= scene.sources.size()) {
                    throw std::runtime_error("Invalid source selection.");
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
            SceneFileGuard scene_guard;
            nlohmann::json items = nlohmann::json::array();
            for (const auto& scene : scenes) {
                nlohmann::json sources = nlohmann::json::array();
                for (const auto& source : scene.sources) {
                    nlohmann::json transform = nullptr;
                    if (source.transform) {
                        const auto& value = *source.transform;
                        transform = {{"x", value.x}, {"y", value.y}, {"width", value.width},
                                     {"height", value.height}, {"opacity", value.opacity}, {"rotation", value.rotation}};
                    }
                    nlohmann::json entry = {
                        {"id", source.id}, {"visible", source.image_visible},
                        {"type", source.type},
                        {"transform", transform},
                    };
                    if (source.is_text) {
                        entry["text"] = {{"content", source.text.content}, {"font_size", source.text.font_size},
                                         {"color", source.text.color}};
                    } else if (source.type == "video") {
                        const auto utf8_path = wide_to_utf8(source.image_path.wstring());
                        entry["file_path"] = utf8_path;
                    } else if (source.type == "window") {
                        entry["window_title"] = source.window_title;
                    } else if (source.type == "webcam") {
                        entry["webcam_device"] = source.webcam_device;
                    } else if (source.type == "image") {
                        const auto utf8_path = wide_to_utf8(source.image_path.wstring());
                        entry["image_path"] = utf8_path;
                    }
                    sources.push_back(std::move(entry));
                }
                items.push_back({
                    {"name", scene.name}, {"sources", sources},
                    {"selected_source", scene.selected_source},
                });
            }
            const nlohmann::json document = {
                {"version", 6}, {"selected_scene", selected_scene},
                {"next_scene_number", next_scene_number}, {"camera_started", camera_output_started},
                {"scenes", items},
            };
            const auto serialized = document.dump(2);
            if (serialized.size() > 1024 * 1024) {
                throw std::runtime_error("Scene file is too large.");
            }
            std::filesystem::create_directories(scenes_file.parent_path());
            auto temporary = scenes_file;
            temporary += L".tmp";
            {
                std::ofstream output(temporary, std::ios::binary | std::ios::trunc);
                output.exceptions(std::ios::failbit | std::ios::badbit);
                output << serialized;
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

        load_scenes();
        ensure_capture_host();
    }

    void upload_image(EditorSource& source, UINT width, UINT height, const void* pixels)
    {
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
        source.image = std::move(replacement);
        source.image_width = width;
        source.image_height = height;
    }

    bool load_text(EditorSource& source)
    {
        try {
            const auto pixels = render_text_pixels(source.text);
            const UINT old_width = source.image_width, old_height = source.image_height;
            upload_image(source, pixels.width, pixels.height, pixels.rgba.data());
            if (!source.transform) {
                ImageTransform initial;
                initial.width = pixels.width;
                initial.height = pixels.height;
                initial.x = (preview_canvas_width - initial.width) / 2;
                initial.y = (preview_canvas_height - initial.height) / 2;
                source.transform = initial;
                save_requested = true;
            } else if (old_width && old_height && source.text_dirty) {
                // Retain the user's scale while font size or content changes its natural extent.
                source.transform->width = std::clamp(static_cast<int>(std::lround(
                    source.transform->width * static_cast<double>(pixels.width) / old_width)), 1, transform_limit);
                source.transform->height = std::clamp(static_cast<int>(std::lround(
                    source.transform->height * static_cast<double>(pixels.height) / old_height)), 1, transform_limit);
                request_transform_save();
            }
            source.text_dirty = false;
            source.image_error.clear();
            return true;
        } catch (const std::exception& error) {
            source.image.Reset();
            source.text_dirty = false;
            source.image_error = error.what();
            return false;
        }
    }

    void ensure_source_loaded(EditorSource& source)
    {
        if (source.is_text) {
            if ((source.text_dirty && std::chrono::steady_clock::now() >= source.text_render_due) ||
                (!source.image && source.image_error.empty() && !source.text_dirty)) load_text(source);
        } else if (source.type == "image" && !source.image && source.image_error.empty()) {
            const bool visible = source.image_visible;
            load_image(source, source.image_path);
            source.image_visible = visible;
        }
    }

    void add_live_source(const std::string& type, const std::string& name,
                         const std::string& windowTitle = {})
    {
        const auto& current = scenes[selected_scene];
        const auto liveSources = std::count_if(current.sources.begin(), current.sources.end(), [](const auto& item) {
            return item.type == "video" || item.type == "webcam" || item.type == "screen" || item.type == "window";
        });
        if (liveSources >= 2) {
            scenes[selected_scene].source_error = "A scene can use up to two live inputs at once.";
            return;
        }
        EditorSource source;
        source.id = new_source_id();
        source.type = type;
        source.image_name = name;
        source.window_title = windowTitle;
        source.image_width = 1920;
        source.image_height = 1080;
        if (type == "window" || type == "video") {
            source.image_width = 640;
            source.image_height = 360;
        }
        source.transform = fit_image_to_canvas(source.image_width, source.image_height);
        auto& scene = scenes[selected_scene];
        scene.sources.push_back(std::move(source));
        scene.selected_source = scene.sources.size() - 1;
        scene.source_error.clear();
        scene.source_message.clear();
        save_requested = true;
        ensure_capture_host();
    }

    void open_video(HWND window, bool replace = false)
    {
        auto& scene = scenes[selected_scene];
        if (!replace) {
            const auto liveSources = std::count_if(scene.sources.begin(), scene.sources.end(), [](const auto& item) {
                return item.type == "video" || item.type == "webcam" || item.type == "screen" || item.type == "window";
            });
            if (liveSources >= 2) {
                scene.source_error = "A scene can use up to two live inputs at once.";
                return;
            }
        }
        wchar_t filename[32768]{};
        OPENFILENAMEW dialog{};
        dialog.lStructSize = sizeof(dialog);
        dialog.hwndOwner = window;
        dialog.lpstrFilter = L"Video files (MP4, MOV, WMV, AVI)\0*.mp4;*.mov;*.wmv;*.avi\0All files\0*.*\0\0";
        dialog.lpstrFile = filename;
        dialog.nMaxFile = static_cast<DWORD>(std::size(filename));
        dialog.Flags = OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST | OFN_NOCHANGEDIR;
        if (!GetOpenFileNameW(&dialog)) {
            if (CommDlgExtendedError()) scene.source_error = "The video picker could not open. Try again.";
            return;
        }
        EditorSource source;
        source.id = replace ? scene.sources[scene.selected_source].id : new_source_id();
        source.type = "video";
        source.image_path = stage_media_file(filename, source.id);
        if (source.image_path.empty()) {
            scene.source_error = "Could not copy the video into Fenn's camera media folder.";
            return;
        }
        source.image_width = 640;
        source.image_height = 360;
        const auto filename_utf8 = wide_to_utf8(std::filesystem::path(filename).filename().wstring());
        source.image_name = "Video: " + filename_utf8;
        source.transform = replace && scene.sources[scene.selected_source].transform
            ? scene.sources[scene.selected_source].transform : std::optional<ImageTransform>(fit_image_to_canvas(640, 360));
        if (replace) scene.sources[scene.selected_source] = std::move(source);
        else {
            scene.sources.push_back(std::move(source));
            scene.selected_source = scene.sources.size() - 1;
        }
        scene.source_error.clear();
        save_requested = true;
        ensure_capture_host();
    }

    void open_window_picker()
    {
        window_choices.clear();
        EnumWindows(enumerate_windows, reinterpret_cast<LPARAM>(&window_choices));
        std::sort(window_choices.begin(), window_choices.end(), [](const auto& left, const auto& right) {
            return left.utf8_title < right.utf8_title;
        });
        window_picker_requested = true;
    }

    std::filesystem::path stage_media_file(const std::filesystem::path& selected, const std::string& id)
    {
        (void)id;
        std::error_code ec;
        const auto mediaDirectory = scenes_file.parent_path() / L"media";
        std::filesystem::create_directories(mediaDirectory, ec);
        if (ec) return {};
        const auto destination = mediaDirectory / (utf8_to_wide(new_source_id()) + selected.extension().wstring());
        if (!CopyFileW(selected.c_str(), destination.c_str(), TRUE)) return {};
        return destination;
    }

    void add_text()
    {
        EditorSource source;
        source.id = new_source_id();
        source.type = "text";
        source.is_text = true;
        source.image_name = text_source_name(source.text.content);
        load_text(source);
        auto& scene = scenes[selected_scene];
        scene.sources.push_back(std::move(source));
        scene.selected_source = scene.sources.size() - 1;
        scene.source_error.clear();
        scene.source_message.clear();
        save_requested = true;
    }

    void open_image(HWND window, bool replace = false)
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
                scene.source_error = "The image picker could not open. Try again.";
            }
            return;
        }
        EditorSource candidate;
        candidate.id = replace ? scene.sources[scene.selected_source].id : new_source_id();
        if (replace) {
            candidate.transform = scene.sources[scene.selected_source].transform;
        }
        const auto stagedPath = stage_media_file(filename, candidate.id);
        if (stagedPath.empty()) {
            scene.source_error = "Could not copy the image into Fenn's camera media folder.";
            return;
        }
        if (load_image(candidate, stagedPath)) {
            candidate.image_name = wide_to_utf8(std::filesystem::path(filename).filename().wstring());
            if (replace) {
                scene.sources[scene.selected_source] = std::move(candidate);
            } else {
                scene.sources.push_back(std::move(candidate));
                scene.selected_source = scene.sources.size() - 1;
            }
            scene.source_error.clear();
            save_requested = true;
        } else {
            scene.source_error = candidate.image_error;
            std::error_code ec;
            std::filesystem::remove(stagedPath, ec);
        }
    }

    bool load_image(EditorSource& source, const std::filesystem::path& filename)
    {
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
            upload_image(source, width, height, pixels.data());
            source.image_name = std::move(name);
            source.image_path = filename;
            if (!source.transform) {
                source.transform = fit_image_to_canvas(width, height);
                save_requested = true;
            }
            source.image_visible = true;
            source.image_error.clear();
            return true;
        } catch (const std::exception& error) {
            source.image_error = error.what();
            return false;
        }
    }

    void select_scene(size_t index)
    {
        selected_scene = index;
        std::snprintf(rename_buffer, sizeof(rename_buffer), "%s", scenes[index].name.c_str());
        save_requested = true;
        ensure_capture_host();
    }

    void draw_scenes()
    {
        ImGui::PushFont(heading_font);
        ImGui::AlignTextToFramePadding();
        ImGui::TextUnformatted("Scenes");
        ImGui::PopFont();
        ImGui::SameLine(ImGui::GetWindowContentRegionMax().x - 124 * ui_scale);
        if (tool_button("New scene", Tool::Add, "New scene")) {
            scenes.push_back(Scene{"Scene " + std::to_string(next_scene_number++)});
            select_scene(scenes.size() - 1);
        }
        ImGui::SameLine();
        if (tool_button("Rename scene", Tool::Edit, "Rename scene")) {
            std::snprintf(rename_buffer, sizeof(rename_buffer), "%s", scenes[selected_scene].name.c_str());
            ImGui::OpenPopup("Rename scene");
        }
        ImGui::SameLine();
        ImGui::BeginDisabled(scenes.size() == 1);
        if (tool_button("Delete scene", Tool::Remove, "Delete scene")) {
            scenes.erase(scenes.begin() + selected_scene);
            select_scene(std::min(selected_scene, scenes.size() - 1));
        }
        ImGui::EndDisabled();
        if (ImGui::BeginPopup("Rename scene")) {
            ImGui::TextUnformatted("Scene name");
            ImGui::SetNextItemWidth(220 * ui_scale);
            ImGui::InputText("##name", rename_buffer, sizeof(rename_buffer));
            ImGui::BeginDisabled(std::string(rename_buffer).find_first_not_of(" \t\r\n") == std::string::npos);
            if (ImGui::Button("Save name")) {
                scenes[selected_scene].name = rename_buffer;
                save_requested = true;
                ImGui::CloseCurrentPopup();
            }
            ImGui::EndDisabled();
            ImGui::EndPopup();
        }
        ImGui::Spacing();
        ImGui::BeginChild("Scene list", ImVec2(0, 0));
        for (size_t index = 0; index < scenes.size(); ++index) {
            ImGui::PushID(static_cast<int>(index));
            if (list_row(scenes[index].name.c_str(), index == selected_scene)) {
                select_scene(index);
            }
            ImGui::PopID();
        }
        ImGui::EndChild();
    }

    void draw_sources(HWND window)
    {
        auto& scene = scenes[selected_scene];
        ImGui::PushFont(heading_font);
        ImGui::AlignTextToFramePadding();
        ImGui::TextUnformatted("Sources");
        ImGui::PopFont();
        ImGui::SameLine(ImGui::GetWindowContentRegionMax().x - 168 * ui_scale);
        if (tool_button("Add source", Tool::Add, "Add source")) {
            ImGui::OpenPopup("Add source");
        }
        ImGui::SameLine();
        ImGui::BeginDisabled(scene.sources.empty());
        if (tool_button("Remove source", Tool::Remove, "Remove selected source")) {
            scene.sources.erase(scene.sources.begin() + scene.selected_source);
            scene.selected_source = scene.sources.empty() ? 0 :
                std::min(scene.selected_source, scene.sources.size() - 1);
            scene.source_error.clear();
            save_requested = true;
            ensure_capture_host();
        }
        ImGui::EndDisabled();
        ImGui::SameLine();
        ImGui::BeginDisabled(scene.sources.empty() || scene.selected_source == 0);
        if (tool_button("Move up", Tool::Up, "Move source up")) {
            std::swap(scene.sources[scene.selected_source], scene.sources[scene.selected_source - 1]);
            --scene.selected_source;
            save_requested = true;
        }
        ImGui::EndDisabled();
        ImGui::SameLine();
        ImGui::BeginDisabled(scene.sources.empty() || scene.selected_source + 1 == scene.sources.size());
        if (tool_button("Move down", Tool::Down, "Move source down")) {
            std::swap(scene.sources[scene.selected_source], scene.sources[scene.selected_source + 1]);
            ++scene.selected_source;
            save_requested = true;
        }
        ImGui::EndDisabled();
        if (ImGui::BeginPopup("Add source")) {
            constexpr const char* types[] = {"Image", "Text", "Webcam", "Video file", "Screen capture", "Window capture"};
            ImGui::SetNextItemWidth(220 * ui_scale);
            ImGui::Combo("##type", &scene.selected_input, types, IM_ARRAYSIZE(types));
            if (ImGui::Button("Add source")) {
                ImGui::CloseCurrentPopup();
                if (scene.selected_input == 0) {
                    open_image(window);
                    scene.source_message.clear();
                } else if (scene.selected_input == 1) {
                    add_text();
                } else if (scene.selected_input == 2) {
                    add_live_source("webcam", "Webcam (default)");
                } else if (scene.selected_input == 3) {
                    open_video(window);
                } else if (scene.selected_input == 4) {
                    add_live_source("screen", "Screen capture");
                } else {
                    ImGui::OpenPopup("Choose window to capture");
                    open_window_picker();
                }
            }
            ImGui::EndPopup();
        }
        if (window_picker_requested) {
            ImGui::OpenPopup("Choose window to capture");
            window_picker_requested = false;
        }
        if (ImGui::BeginPopupModal("Choose window to capture", nullptr, ImGuiWindowFlags_AlwaysAutoResize)) {
            ImGui::TextWrapped("Choose a visible window. Keep the window open while the camera uses it.");
            ImGui::BeginChild("Capture window list", ImVec2(420 * ui_scale, 260 * ui_scale), ImGuiChildFlags_Borders);
            if (window_choices.empty()) ImGui::TextDisabled("No visible windows were found.");
            for (const auto& choice : window_choices) {
                if (ImGui::Selectable(choice.utf8_title.c_str())) {
                    add_live_source("window", "Window: " + choice.utf8_title, choice.utf8_title);
                    ImGui::CloseCurrentPopup();
                }
            }
            ImGui::EndChild();
            if (ImGui::Button("Refresh windows")) open_window_picker();
            ImGui::SameLine();
            if (ImGui::Button("Cancel")) ImGui::CloseCurrentPopup();
            ImGui::EndPopup();
        }
        ImGui::Spacing();
        ImGui::BeginChild("Source list", ImVec2(0, 0));
        if (scene.sources.empty()) {
            ImGui::TextDisabled("Add a source with +");
        }
        for (size_t index = 0; index < scene.sources.size(); ++index) {
            auto& source = scene.sources[index];
            ImGui::PushID(source.id.c_str());
            const float width = std::max(40 * ui_scale, ImGui::GetContentRegionAvail().x - 44 * ui_scale);
            if (list_row(source.image_name.c_str(), index == scene.selected_source, width)) {
                scene.selected_source = index;
                scene.source_error.clear();
                save_requested = true;
            }
            ImGui::SameLine();
            ImGui::SetCursorPosY(ImGui::GetCursorPosY() + 2 * ui_scale);
            ImGui::PushStyleColor(ImGuiCol_Text, ImGui::GetStyleColorVec4(
                source.image_visible ? ImGuiCol_Text : ImGuiCol_TextDisabled));
            if (tool_button("Visibility", Tool::Eye, source.image_visible ? "Hide source" : "Show source")) {
                source.image_visible = !source.image_visible;
                save_requested = true;
                ensure_capture_host();
            }
            ImGui::PopStyleColor();
            ImGui::PopID();
        }
        ImGui::EndChild();
    }

    void draw_properties(HWND window, std::vector<ComPtr<ID3D11ShaderResourceView>>& retained)
    {
        auto& scene = scenes[selected_scene];
        ImGui::PushFont(heading_font);
        ImGui::TextUnformatted("Properties");
        ImGui::PopFont();
        ImGui::Spacing();
        if (!scene.source_error.empty()) {
            ImGui::Spacing();
            ImGui::TextWrapped("%s", scene.source_error.c_str());
        }
        if (!scene.source_message.empty()) {
            ImGui::Spacing();
            ImGui::TextWrapped("%s", scene.source_message.c_str());
        }

        if (scene.sources.empty()) {
            ImGui::TextWrapped("Select a source to view its properties");
            return;
        }
        auto& source = scene.sources[scene.selected_source];
        ensure_source_loaded(source);
        ImGui::PushID(source.id.c_str());
        if (source.is_text) {
            ImGui::TextUnformatted("Text source");
            ImGui::TextDisabled("Segoe UI");
            char content[4097]{};
            std::copy(source.text.content.begin(), source.text.content.end(), content);
            bool edited = ImGui::InputTextMultiline("##text", content, sizeof(content), ImVec2(-1, 100 * ui_scale));
            if (edited) source.text.content = content;
            ImGui::TextUnformatted("Font size");
            ImGui::SetNextItemWidth(-1);
            const float old_size = source.text.font_size;
            if (ImGui::DragFloat("##font_size", &source.text.font_size, 0.5f, 8, 256, "%.1f px", ImGuiSliderFlags_AlwaysClamp)) {
                if (!std::isfinite(source.text.font_size)) source.text.font_size = old_size;
                source.text.font_size = std::clamp(source.text.font_size, 8.0f, 256.0f);
                edited = true;
            }
            ImGui::TextUnformatted("Text color");
            ImGui::SetNextItemWidth(-1);
            const auto old_color = source.text.color;
            if (ImGui::ColorEdit4("##color", source.text.color.data(), ImGuiColorEditFlags_NoInputs | ImGuiColorEditFlags_AlphaBar)) {
                if (!valid_text_style(source.text)) source.text.color = old_color;
                edited = true;
            }
            if (edited) {
                source.image_name = text_source_name(source.text.content);
                source.text_dirty = true;
                source.text_render_due = std::chrono::steady_clock::now() + std::chrono::milliseconds(120);
                request_transform_save();
            }
        } else if (source.type == "image") {
            ImGui::TextWrapped("%s", source.image_name.c_str());
            ImGui::Spacing();
            if (source.image) {
                retained.push_back(source.image);
                const float width = ImGui::GetContentRegionAvail().x;
                const float height = std::min(140 * ui_scale, width * source.image_height / source.image_width);
                const float fitted_width = height * source.image_width / source.image_height;
                ImGui::Image(source.image.Get(), ImVec2(fitted_width, height));
            }
            ImGui::Spacing();
            if (ImGui::Button("Replace image", ImVec2(-1, 0))) {
                open_image(window, true);
            }
        } else {
            ImGui::TextWrapped("%s", source.image_name.c_str());
            ImGui::Spacing();
            if (source.type == "video") {
                ImGui::TextWrapped("Video file: %s", wide_to_utf8(source.image_path.wstring()).c_str());
                if (ImGui::Button("Replace video", ImVec2(-1, 0))) open_video(window, true);
                ImGui::TextDisabled("Playback starts when a video app opens Fenn Virtual Camera and loops at the end.");
            } else if (source.type == "webcam") {
                if (!webcam_choices_loaded) {
                    webcam_choices = SourceCapture::EnumerateWebcams();
                    webcam_choices_loaded = true;
                }
                std::string selectedCamera = "Choose a webcam";
                const auto selectedLink = utf8_to_wide(source.webcam_device);
                for (const auto& choice : webcam_choices) {
                    if (choice.second == selectedLink) selectedCamera = wide_to_utf8(choice.first);
                }
                if (ImGui::BeginCombo("Webcam", selectedCamera.c_str())) {
                    if (webcam_choices.empty()) ImGui::TextDisabled("No webcam was found.");
                    for (size_t index = 0; index < webcam_choices.size(); ++index) {
                        const auto& choice = webcam_choices[index];
                        const auto label = wide_to_utf8(choice.first) + "##camera" + std::to_string(index);
                        if (ImGui::Selectable(label.c_str(), choice.second == selectedLink)) {
                            source.webcam_device = wide_to_utf8(choice.second);
                            source.image_name = wide_to_utf8(choice.first);
                            save_requested = true;
                            live_previews.erase(source.id);
                        }
                    }
                    ImGui::EndCombo();
                }
                if (ImGui::Button("Refresh webcams")) {
                    webcam_choices = SourceCapture::EnumerateWebcams();
                    webcam_choices_loaded = true;
                }
                if (webcam_choices.empty()) ImGui::TextDisabled("Connect a webcam and refresh the list.");
                ImGui::TextDisabled("Camera privacy permission must be enabled in Windows Settings.");
            } else if (source.type == "screen") {
                ImGui::TextWrapped("Captures the full virtual desktop.");
            } else if (source.type == "window") {
                char title[513]{};
                std::copy(source.window_title.begin(), source.window_title.end(), title);
                if (ImGui::InputText("Window title", title, sizeof(title))) {
                    source.window_title = title;
                    source.image_name = "Window: " + source.window_title;
                    save_requested = true;
                }
                ImGui::TextDisabled("The selected window must remain open and visible to Windows.");
            }
        }
        if (ImGui::Checkbox("Visible in scene", &source.image_visible)) {
            save_requested = true;
        }
        ImGui::Spacing();
        ImGui::Separator();
        ImGui::Spacing();
        ImGui::PushFont(heading_font);
        ImGui::TextUnformatted("Transform");
        ImGui::PopFont();
        ImGui::TextDisabled("1920 x 1080 canvas pixels");
        ImGui::Spacing();
        ImGui::BeginDisabled(!source.transform.has_value());
        auto transform = source.transform.value_or(ImageTransform{});
        int position[] = {transform.x, transform.y};
        int dimensions[] = {transform.width, transform.height};
        float opacity = transform.opacity * 100;
        bool changed = false;
        ImGui::TextUnformatted("Position (X, Y)");
        ImGui::SetNextItemWidth(-1);
        if (ImGui::DragInt2("##position", position, 1.0f, -transform_limit, transform_limit,
                            "%d", ImGuiSliderFlags_AlwaysClamp)) {
            transform.x = std::clamp(position[0], -transform_limit, transform_limit);
            transform.y = std::clamp(position[1], -transform_limit, transform_limit);
            changed = true;
        }
        ImGui::SetItemTooltip("Drag left to decrease, right to increase.\nDouble-click or Ctrl+click to type a value.");
        ImGui::TextUnformatted("Size (W, H)");
        ImGui::SetNextItemWidth(-1);
        if (ImGui::DragInt2("##dimensions", dimensions, 1.0f, 1, transform_limit,
                            "%d", ImGuiSliderFlags_AlwaysClamp)) {
            transform.width = std::clamp(dimensions[0], 1, transform_limit);
            transform.height = std::clamp(dimensions[1], 1, transform_limit);
            changed = true;
        }
        ImGui::SetItemTooltip("Drag left to decrease, right to increase.\nDouble-click or Ctrl+click to type a value.");
        ImGui::TextUnformatted("Rotation");
        ImGui::SetNextItemWidth(-1);
        if (ImGui::DragFloat("##rotation", &transform.rotation, 0.5f, -180, 180,
                             "%.1f deg", ImGuiSliderFlags_AlwaysClamp)) {
            if (!std::isfinite(transform.rotation)) transform.rotation = source.transform->rotation;
            transform.rotation = std::clamp(transform.rotation, -180.0f, 180.0f);
            changed = true;
        }
        ImGui::SetItemTooltip("Drag to rotate around the image center.\nPositive angles rotate clockwise. Double-click to type.");
        ImGui::TextUnformatted("Opacity");
        ImGui::SetNextItemWidth(-1);
        if (ImGui::SliderFloat("##opacity", &opacity, 0, 100, "%.0f%%", ImGuiSliderFlags_AlwaysClamp)) {
            if (std::isfinite(opacity)) {
                transform.opacity = std::clamp(opacity, 0.0f, 100.0f) / 100;
            }
            changed = true;
        }
        ImGui::Spacing();
        ImGui::BeginDisabled(!source.image && source.type == "image");
        if (ImGui::Button("Reset transform", ImVec2(-1, 0))) {
            if (source.is_text) {
                transform = ImageTransform{};
                transform.width = source.image_width;
                transform.height = source.image_height;
                transform.x = (preview_canvas_width - transform.width) / 2;
                transform.y = (preview_canvas_height - transform.height) / 2;
            } else transform = fit_image_to_canvas(source.image_width, source.image_height);
            changed = true;
        }
        ImGui::EndDisabled();
        ImGui::EndDisabled();
        if (changed) {
            source.transform = transform;
            request_transform_save();
        }
        if (!source.image_error.empty()) {
            ImGui::Spacing();
            ImGui::TextWrapped("%s", source.image_error.c_str());
            if (source.is_text && ImGui::Button("Retry text rendering")) load_text(source);
        }
        ImGui::PopID();
    }

    void draw_preview(std::vector<ComPtr<ID3D11ShaderResourceView>>& retained)
    {
        ImGui::TextDisabled("Scene preview");
        ImGui::SameLine();
        if (ImGui::Button(preview_started ? "Stop preview" : "Start preview", ImVec2(140 * ui_scale, 30 * ui_scale))) {
            preview_started = !preview_started;
            preview_error.clear();
            if (preview_started) {
                preview_started_at = std::chrono::steady_clock::now();
                ensure_capture_host();
            }
            else live_previews.clear();
        }
        ImGui::SetItemTooltip(preview_started
            ? "Stop live playback and capture in this editor preview.\nVirtual camera output continues if it is enabled."
            : "Start live playback and capture in this editor preview.\nUse this to check webcams, video, screen or window sources.\nImages and text are already visible.");
        ImGui::SameLine();
        if (ImGui::Button(camera_output_started ? "Stop virtual camera" : "Start virtual camera",
                ImVec2(180 * ui_scale, 30 * ui_scale))) {
            camera_output_started = !camera_output_started;
            save_requested = true;
            if (camera_output_started) ensure_capture_host();
        }
        ImGui::SetItemTooltip(camera_output_started
            ? "Stop sending the scene to video apps.\nFenn Virtual Camera will output black frames.\nThe editor preview stays available."
            : "Send the selected scene to Fenn Virtual Camera.\nChoose Fenn Virtual Camera in your video app to see it.\nThe editor can be closed while output is enabled.");
        auto& scene = scenes[selected_scene];
        if (scene.sources.empty()) {
            ImGui::TextUnformatted("Add a source to begin");
            return;
        }
        auto& source = scene.sources[scene.selected_source];
        update_live_preview_captures();
        for (auto& layer : scene.sources) ensure_source_loaded(layer);
        const bool hasLiveSource = std::any_of(scene.sources.begin(), scene.sources.end(), [&](const auto& item) {
            return item.image_visible && is_live(item);
        });
        const bool hasLiveFrame = std::any_of(live_previews.begin(), live_previews.end(), [](const auto& item) {
            return static_cast<bool>(item.second.frame);
        });
        if (preview_started && hasLiveSource && !hasLiveFrame && preview_error.empty() &&
            std::chrono::steady_clock::now() - preview_started_at > std::chrono::seconds(5)) {
            preview_error = "No live frames arrived. Check the webcam selection, video file, and Windows camera privacy settings.";
        }
        auto texture_for = [&](EditorSource& item) -> ID3D11ShaderResourceView* {
            if (item.image) return item.image.Get();
            const auto live = live_previews.find(item.id);
            return live == live_previews.end() ? nullptr : live->second.texture.Get();
        };
        const float footer = 28 * ui_scale;
        const auto available = ImGui::GetContentRegionAvail();
        const float height = std::max(1.0f, available.y - footer);
        const auto position = ImGui::GetCursorScreenPos();
        const float canvas_width = std::max(1.0f, std::min(
            available.x, height * preview_canvas_width / preview_canvas_height));
        const float scale = canvas_width / preview_canvas_width;
        const float canvas_height = preview_canvas_height * scale;
        const ImVec2 origin(position.x + (available.x - canvas_width) * 0.5f,
                            position.y + (height - canvas_height) * 0.5f);
        const ImVec2 end(origin.x + canvas_width, origin.y + canvas_height);
        auto* draw = ImGui::GetWindowDrawList();
        draw->AddRectFilled(origin, end, IM_COL32(24, 27, 29, 255));
        for (auto layerIterator = scene.sources.rbegin(); layerIterator != scene.sources.rend(); ++layerIterator) {
            auto& layer = *layerIterator;
            if (!layer.image_visible || !layer.transform) continue;
            auto* texture = texture_for(layer);
            const auto points = image_corners(*layer.transform);
            std::array<ImVec2, 4> screenPoints;
            for (int index = 0; index < 4; ++index)
                screenPoints[index] = ImVec2(origin.x + static_cast<float>(points[index].x) * scale,
                    origin.y + static_cast<float>(points[index].y) * scale);
            if (texture) {
                if (layer.image) retained.push_back(layer.image);
                const auto& value = *layer.transform;
                draw->PushClipRect(origin, end, true);
                draw->AddImageQuad(texture, screenPoints[0], screenPoints[1], screenPoints[2], screenPoints[3],
                    ImVec2(0, 0), ImVec2(1, 0), ImVec2(1, 1), ImVec2(0, 1),
                    ImGui::GetColorU32(ImVec4(1, 1, 1, value.opacity)));
                draw->PopClipRect();
            } else if (is_live(layer)) {
                const ImVec2 a = screenPoints[0], b = screenPoints[2];
                draw->PushClipRect(origin, end, true);
                draw->AddRectFilled(a, b, IM_COL32(38, 45, 47, 255));
                draw->AddRect(a, b, IM_COL32(112, 154, 142, 255));
                const std::string message = preview_started ? "Waiting for live frames" : "Press Start to preview";
                const auto textSize = ImGui::CalcTextSize(message.c_str());
                draw->AddText(ImVec2(a.x + std::max(0.0f, (b.x - a.x - textSize.x) * 0.5f),
                    a.y + std::max(0.0f, (b.y - a.y - textSize.y) * 0.5f)),
                    IM_COL32(205, 216, 212, 255), message.c_str());
                draw->PopClipRect();
            }
        }
        auto* selectedTexture = texture_for(source);
        if (selectedTexture && source.image_visible && source.transform) {
            if (source.image) retained.push_back(source.image);
            auto corners_for = [&](const ImageTransform& value) {
                const auto points = image_corners(value);
                std::array<ImVec2, 4> result;
                for (int index = 0; index < 4; ++index)
                    result[index] = ImVec2(origin.x + static_cast<float>(points[index].x) * scale,
                                           origin.y + static_cast<float>(points[index].y) * scale);
                return result;
            };
            const float handle_radius = 5 * ui_scale;
            const float hit_radius = 9 * ui_scale;
            const auto mouse = ImGui::GetMousePos();
            const auto corners = corners_for(*source.transform);
            ImGui::PushID(source.id.c_str());
            ImGui::InvisibleButton("##preview_transform", ImVec2(std::max(1.0f, available.x), height));
            const bool hovered = ImGui::IsItemHovered();
            int hit = 0;
            if (hovered) {
                for (int index = 0; index < 4; ++index) {
                    // Off-canvas handles stay unavailable until the image is moved back.
                    const auto point = corners[index];
                    if (point.x >= origin.x - 1 && point.x <= end.x + 1 &&
                        point.y >= origin.y - 1 && point.y <= end.y + 1 &&
                        std::abs(mouse.x - point.x) <= hit_radius &&
                        std::abs(mouse.y - point.y) <= hit_radius) {
                        hit = index + 2;
                        break;
                    }
                }
                if (!hit && mouse.x >= origin.x && mouse.x <= end.x &&
                    mouse.y >= origin.y && mouse.y <= end.y &&
                    image_contains(*source.transform, (mouse.x - origin.x) / scale,
                                   (mouse.y - origin.y) / scale)) hit = 1;
            }
            if (ImGui::IsItemActivated()) {
                preview_drag_mode = hit;
                preview_drag_start = *source.transform;
                preview_drag_mouse = mouse;
            }
            const bool active = ImGui::IsItemActive();
            if ((active || ImGui::IsItemDeactivated()) && preview_drag_mode &&
                ImGui::IsMouseDragging(ImGuiMouseButton_Left)) {
                const double dx = (mouse.x - preview_drag_mouse.x) / scale;
                const double dy = (mouse.y - preview_drag_mouse.y) / scale;
                const auto next = preview_drag_mode == 1 ? move_image(preview_drag_start, dx, dy) :
                    resize_image(preview_drag_start, preview_drag_mode - 2, dx, dy);
                const auto& old = *source.transform;
                if (next.x != old.x || next.y != old.y || next.width != old.width || next.height != old.height) {
                    source.transform = next;
                    request_transform_save();
                }
            }
            const int cursor_mode = active ? preview_drag_mode : hit;
            if (cursor_mode == 1) ImGui::SetMouseCursor(ImGuiMouseCursor_ResizeAll);
            else if (cursor_mode >= 2) {
                const auto point = image_corners(*source.transform)[cursor_mode - 2];
                const auto& value = *source.transform;
                double angle = std::atan2(point.y - value.y - value.height * 0.5,
                                         point.x - value.x - value.width * 0.5) * 180 / 3.14159265358979323846;
                const int direction = (static_cast<int>(std::lround(angle / 45)) % 4 + 4) % 4;
                const ImGuiMouseCursor cursors[] = {ImGuiMouseCursor_ResizeEW, ImGuiMouseCursor_ResizeNWSE,
                                                   ImGuiMouseCursor_ResizeNS, ImGuiMouseCursor_ResizeNESW};
                ImGui::SetMouseCursor(cursors[direction]);
            }
            ImGui::PopID();
            const auto& transform = *source.transform;
            const auto points = corners_for(transform);
            draw->PushClipRect(origin, end, true);
            draw->AddImageQuad(selectedTexture, points[0], points[1], points[2], points[3],
                           ImVec2(0, 0), ImVec2(1, 0), ImVec2(1, 1), ImVec2(0, 1),
                           ImGui::GetColorU32(ImVec4(1, 1, 1, transform.opacity)));
            draw->AddPolyline(points.data(), 4, ImGui::GetColorU32(ImGuiCol_NavCursor), ImDrawFlags_Closed, 1.0f);
            for (const auto point : points) {
                draw->AddRectFilled(ImVec2(point.x - handle_radius, point.y - handle_radius),
                    ImVec2(point.x + handle_radius, point.y + handle_radius),
                    ImGui::GetColorU32(ImGuiCol_NavCursor), 2 * ui_scale);
            }
            draw->PopClipRect();
        } else if (source.type != "image" && source.image_visible && source.transform && !selectedTexture) {
            const auto corners = image_corners(*source.transform);
            const ImVec2 top_left(origin.x + corners[0].x * scale, origin.y + corners[0].y * scale);
            const ImVec2 bottom_right(origin.x + corners[3].x * scale, origin.y + corners[3].y * scale);
            draw->AddRectFilled(top_left, bottom_right, IM_COL32(44, 53, 57, 255), 6 * ui_scale);
            draw->AddRect(top_left, bottom_right, IM_COL32(112, 154, 142, 255), 6 * ui_scale);
            const char* kind = source.type == "video" ? "VIDEO" : source.type == "webcam" ? "WEBCAM" :
                source.type == "screen" ? "SCREEN" : "WINDOW";
            const auto label = std::string(kind) + "  |  " + source.image_name;
            const ImVec2 text_size = ImGui::CalcTextSize(label.c_str());
            draw->PushClipRect(origin, end, true);
            draw->AddText(ImVec2(top_left.x + std::max(0.0f, (bottom_right.x - top_left.x - text_size.x) * 0.5f),
                top_left.y + std::max(0.0f, (bottom_right.y - top_left.y - text_size.y) * 0.5f)),
                IM_COL32(225, 233, 230, 255), label.c_str());
            draw->PopClipRect();
        } else {
            ImGui::TextDisabled(source.image_visible ? "Source unavailable" : "Source hidden");
        }
        draw->AddRect(origin, end, ImGui::GetColorU32(ImGuiCol_Border));
        ImGui::SetCursorScreenPos(ImVec2(position.x, position.y + height + 8 * ui_scale));
        ImGui::TextDisabled("1920 x 1080  |  Drag to move, corners to resize");
        if (!preview_error.empty()) ImGui::TextWrapped("%s", preview_error.c_str());

    }


    void render(HWND window)
    {
        update_camera_setup();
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
        // Keep any texture submitted this frame alive through list edits and replacement.
        std::vector<ComPtr<ID3D11ShaderResourceView>> retained;
        ImGui::AlignTextToFramePadding();
        ImGui::TextDisabled("Scene");
        ImGui::SameLine();
        ImGui::SetNextItemWidth(240 * ui_scale);
        if (ImGui::BeginCombo("##ActiveScene", scenes[selected_scene].name.c_str())) {
            for (size_t index = 0; index < scenes.size(); ++index) {
                ImGui::PushID(static_cast<int>(index));
                if (list_row(scenes[index].name.c_str(), index == selected_scene)) {
                    select_scene(index);
                }
                ImGui::PopID();
            }
            ImGui::EndCombo();
        }
        ImGui::SameLine(ImGui::GetWindowContentRegionMax().x - 344 * ui_scale);
        ImGui::AlignTextToFramePadding();
        if (camera_install_process) {
            ImGui::TextDisabled("Installing camera…");
        } else if (camera_installed) {
            ImGui::TextDisabled("Camera installed");
        } else {
            ImGui::TextDisabled("Setup needed");
            ImGui::SameLine(0, 20 * ui_scale);
            if (ImGui::Button("Install camera", ImVec2(160 * ui_scale, 36 * ui_scale))) {
                camera_install_process = begin_camera_install(scenes_file.parent_path());
                if (camera_install_process) {
                    camera_setup_message = "Approve the Windows prompt to install the camera.";
                } else if (GetLastError() == ERROR_CANCELLED) {
                    camera_setup_message = "Camera setup was cancelled.";
                } else {
                    camera_setup_message = "Camera installer is missing. Reinstall the Fenn plugin.";
                }
            }
        }
        if (!camera_setup_message.empty()) {
            ImGui::Spacing();
            ImGui::PushTextWrapPos(0);
            ImGui::TextDisabled("%s", camera_setup_message.c_str());
            ImGui::PopTextWrapPos();
        }
        if (!storage_error.empty()) {
            ImGui::TextWrapped("%s", storage_error.c_str());
            if (!load_failed && ImGui::Button("Retry save")) {
                save_requested = true;
            }
        }
        ImGui::Spacing();
        const auto area = ImGui::GetContentRegionAvail();
        const float gap = 12 * ui_scale;
        const float properties_width = std::min(320 * ui_scale, area.x * 0.28f);
        const float workspace_width = area.x - properties_width - gap;
        ImGui::BeginChild("Workspace", ImVec2(workspace_width, 0));
        const float bottom_height = std::clamp(area.y * 0.34f, 224 * ui_scale, 300 * ui_scale);
        ImGui::PushStyleColor(ImGuiCol_ChildBg, ImVec4(0.065f, 0.07f, 0.075f, 1));
        ImGui::BeginChild("Preview", ImVec2(0, std::max(140 * ui_scale, area.y - bottom_height - gap)),
                          ImGuiChildFlags_Borders);
        draw_preview(retained);
        ImGui::EndChild();
        ImGui::PopStyleColor();
        ImGui::Dummy(ImVec2(0, 4 * ui_scale));
        const float scenes_width = (workspace_width - gap) * 0.43f;
        ImGui::BeginChild("Scenes", ImVec2(scenes_width, 0), ImGuiChildFlags_Borders);
        draw_scenes();
        ImGui::EndChild();
        ImGui::SameLine(0, gap);
        ImGui::BeginChild("Sources", ImVec2(0, 0), ImGuiChildFlags_Borders);
        draw_sources(window);
        ImGui::EndChild();
        ImGui::EndChild();
        ImGui::SameLine(0, gap);
        ImGui::BeginChild("Properties", ImVec2(0, 0), ImGuiChildFlags_Borders);
        draw_properties(window, retained);
        ImGui::EndChild();
        ImGui::End();
        if (save_requested || (transform_dirty && std::chrono::steady_clock::now() >= transform_save_due)) {
            save_pending_changes();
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
    case WM_COPYDATA: {
        const auto command = reinterpret_cast<const COPYDATASTRUCT*>(lparam);
        auto* preview = reinterpret_cast<Preview*>(GetWindowLongPtrW(window, GWLP_USERDATA));
        if (!preview || !command || command->dwData != tile_scene_command ||
            command->cbData != sizeof(TileSceneRequest) || !command->lpData) return FALSE;
        const auto& request = *static_cast<const TileSceneRequest*>(command->lpData);
        if (!std::memchr(request.name, 0, sizeof(request.name)) || request.index >= preview->scenes.size() ||
            preview->scenes[request.index].name != request.name || preview->load_failed) return FALSE;
        preview->save_pending_changes();
        if (!preview->storage_error.empty()) return FALSE;
        preview->select_scene(request.index);
        preview->save_pending_changes();
        return preview->storage_error.empty() ? TRUE : FALSE;
    }
    case WM_GETMINMAXINFO: {
        auto* limits = reinterpret_cast<MINMAXINFO*>(lparam);
        limits->ptMinTrackSize = {static_cast<LONG>(960 * ui_scale), static_cast<LONG>(680 * ui_scale)};
        return 0;
    }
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
    RECT work_area{};
    SystemParametersInfoW(SPI_GETWORKAREA, 0, &work_area, 0);
    const int initial_width = std::min(1400L, work_area.right - work_area.left - 48);
    const int initial_height = std::min(900L, work_area.bottom - work_area.top - 48);
    HWND window = CreateWindowExW(
        0, window_class, L"Fenn Virtual Camera",
        WS_OVERLAPPEDWINDOW, CW_USEDEFAULT, CW_USEDEFAULT, initial_width, initial_height,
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
    const BOOL dark_title = TRUE;
    DwmSetWindowAttribute(window, 20, &dark_title, sizeof(dark_title));
    IMGUI_CHECKVERSION();
    ImGui::CreateContext();
    ImGui::GetIO().IniFilename = nullptr;
    ImGui::GetIO().ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard;
    ImGui::StyleColorsDark();
    auto& style = ImGui::GetStyle();
    style.WindowPadding = ImVec2(20, 20);
    style.FramePadding = ImVec2(12, 8);
    style.ItemSpacing = ImVec2(8, 8);
    style.ItemInnerSpacing = ImVec2(8, 4);
    style.WindowRounding = 0;
    style.ChildRounding = 14;
    style.FrameRounding = 10;
    style.PopupRounding = 12;
    style.ScrollbarRounding = 6;
    style.GrabRounding = 8;
    style.ChildBorderSize = 1;
    style.FrameBorderSize = 1;
    style.ScrollbarSize = 12;
    style.Colors[ImGuiCol_WindowBg] = ImVec4(0.075f, 0.08f, 0.085f, 1);
    style.Colors[ImGuiCol_ChildBg] = ImVec4(0.11f, 0.12f, 0.125f, 1);
    style.Colors[ImGuiCol_PopupBg] = ImVec4(0.13f, 0.14f, 0.145f, 1);
    style.Colors[ImGuiCol_Text] = ImVec4(0.92f, 0.93f, 0.92f, 1);
    style.Colors[ImGuiCol_TextDisabled] = ImVec4(0.58f, 0.61f, 0.59f, 1);
    style.Colors[ImGuiCol_Border] = ImVec4(0.23f, 0.25f, 0.24f, 0.7f);
    style.Colors[ImGuiCol_FrameBg] = ImVec4(0.15f, 0.17f, 0.16f, 1);
    style.Colors[ImGuiCol_FrameBgHovered] = ImVec4(0.19f, 0.22f, 0.20f, 1);
    style.Colors[ImGuiCol_FrameBgActive] = ImVec4(0.22f, 0.26f, 0.23f, 1);
    style.Colors[ImGuiCol_Button] = ImVec4(0.16f, 0.18f, 0.17f, 1);
    style.Colors[ImGuiCol_ButtonHovered] = ImVec4(0.24f, 0.28f, 0.25f, 1);
    style.Colors[ImGuiCol_ButtonActive] = ImVec4(0.29f, 0.35f, 0.30f, 1);
    style.Colors[ImGuiCol_Header] = ImVec4(0.27f, 0.34f, 0.28f, 1);
    style.Colors[ImGuiCol_HeaderHovered] = ImVec4(0.19f, 0.23f, 0.20f, 1);
    style.Colors[ImGuiCol_HeaderActive] = ImVec4(0.30f, 0.38f, 0.31f, 1);
    style.Colors[ImGuiCol_CheckMark] = ImVec4(0.67f, 0.78f, 0.63f, 1);
    style.Colors[ImGuiCol_SliderGrab] = ImVec4(0.61f, 0.73f, 0.57f, 1);
    style.Colors[ImGuiCol_SliderGrabActive] = ImVec4(0.72f, 0.83f, 0.68f, 1);
    style.Colors[ImGuiCol_NavCursor] = ImVec4(0.67f, 0.78f, 0.63f, 1);
    style.Colors[ImGuiCol_Separator] = style.Colors[ImGuiCol_Border];
    wchar_t executable[32768]{};
    const auto executable_length = GetModuleFileNameW(nullptr, executable, 32768);
    if (executable_length && executable_length < 32768) {
        const auto fonts = std::filesystem::path(executable).parent_path() / L"fonts";
        const auto regular_path = fonts / L"Inter-Regular.ttf";
        const auto semibold_path = fonts / L"Inter-SemiBold.ttf";
        if (std::filesystem::is_regular_file(regular_path) && std::filesystem::is_regular_file(semibold_path)) {
            const auto regular = regular_path.u8string();
            const auto semibold = semibold_path.u8string();
            ImGui::GetIO().FontDefault = ImGui::GetIO().Fonts->AddFontFromFileTTF(
                std::string(regular.begin(), regular.end()).c_str(), 18);
            heading_font = ImGui::GetIO().Fonts->AddFontFromFileTTF(
                std::string(semibold.begin(), semibold.end()).c_str(), 20);
        } else {
            MessageBoxW(window, L"The Inter fonts are missing. Copy the fonts folder beside the editor.",
                        L"Fenn Virtual Camera", MB_OK | MB_ICONERROR);
            ImGui::DestroyContext();
            DestroyWindow(window);
            UnregisterClassW(window_class, instance);
            CoUninitialize();
            return 1;
        }
    }
    ui_scale = ImGui_ImplWin32_GetDpiScaleForHwnd(window);
    style.ScaleAllSizes(ui_scale);
    style.FontScaleDpi = ui_scale;
    bool platform_initialized = false;
    bool renderer_initialized = false;
    int exit_code = 0;
    try {
        Preview preview;
        preview.initialize(window);
        SetWindowLongPtrW(window, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(&preview));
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
        preview.save_pending_changes();
        SetWindowLongPtrW(window, GWLP_USERDATA, 0);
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
