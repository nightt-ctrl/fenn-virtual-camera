#include <iostream>
#include <string>
#include <filesystem>
#include <fstream>
#include <windows.h>
#include <nlohmann/json.hpp>
#include <optional>
#include <chrono>
#include "tile_controls.hpp"
#include "tile_preview.hpp"

namespace {
using nlohmann::json;

struct SceneSummary {
    std::string name = "Scene 1";
    size_t sources = 0, visible = 0, images = 0, texts = 0, live = 0;
    bool available = true;
    bool camera_started = false;
    size_t visible_live = 0;
    size_t selected = 0;
    std::vector<std::string> names{"Scene 1"};
};

void send(const json& message) { std::cout << message.dump() << std::endl; }

std::filesystem::path scene_path()
{
    if (const auto directory = _wgetenv(L"FENN_DATA_DIR"); directory && *directory)
        return std::filesystem::path(directory) / L"scenes.json";
    if (const auto directory = _wgetenv(L"APPDATA"); directory && *directory)
        return std::filesystem::path(directory) / L"Fenn/plugin-data/fenn-native-launcher-check/scenes.json";
    throw std::runtime_error("Scene folder unavailable.");
}

SceneSummary read_summary()
{
    SceneSummary summary;
    try {
        const auto path = scene_path();
        if (!std::filesystem::exists(path)) return summary;
        if (std::filesystem::file_size(path) > 1024 * 1024) throw std::runtime_error("Scene file too large.");
        const auto saved = json::parse(std::ifstream(path));
        if (!saved.at("version").is_number_integer()) throw std::runtime_error("Invalid scene version.");
        const int version = saved.at("version").get<int>();
        if (version < 1 || version > 6) throw std::runtime_error("Unsupported scene version.");
        const auto& scenes = saved.at("scenes");
        const auto selected = saved.at("selected_scene").get<size_t>();
        if (!scenes.is_array() || selected >= scenes.size()) throw std::runtime_error("Invalid scene selection.");
        summary.selected = selected;
        summary.camera_started = saved.value("camera_started", false);
        summary.names.clear();
        for (const auto& item : scenes) {
            const auto name = item.at("name").get<std::string>();
            if (name.empty() || name.size() > 255 || name.find('\0') != std::string::npos) throw std::runtime_error("Invalid scene name.");
            summary.names.push_back(name);
        }
        const auto& scene = scenes.at(selected);
        summary.name = scene.at("name").get<std::string>();
        if (summary.name.size() > 255 || summary.name.find('\0') != std::string::npos ||
            summary.name.find_first_not_of(" \t\r\n") == std::string::npos)
            throw std::runtime_error("Invalid scene name.");
        if (version == 1) {
            if (!scene.at("image_path").get<std::string>().empty()) {
                summary.sources = summary.images = 1;
                summary.visible = scene.at("visible").get<bool>() ? 1 : 0;
            }
        } else {
            const auto& sources = scene.at("sources");
            if (!sources.is_array()) throw std::runtime_error("Invalid source list.");
            summary.sources = sources.size();
            for (const auto& source : sources) {
                summary.visible += source.at("visible").get<bool>() ? 1 : 0;
                const auto type = version >= 5 ? source.at("type").get<std::string>() : "image";
                if (type == "text") ++summary.texts;
                else if (type == "image") ++summary.images;
                else if (type == "video" || type == "webcam" || type == "screen" || type == "window") {
                    ++summary.live;
                    if (source.at("visible").get<bool>()) ++summary.visible_live;
                }
                else throw std::runtime_error("Unknown source type.");
            }
        }
    } catch (const std::exception&) {
        summary = SceneSummary{};
        summary.name = "Scene details unavailable";
        summary.available = false;
    }
    return summary;
}

json text(const std::string& value, const char* size = "body", const char* color = "text")
{
    return {{"type", "text"}, {"text", value}, {"size", size}, {"color", color}};
}

json icon(const char* name, int size, const char* color = "accent")
{
    return {{"type", "icon"}, {"icon", name}, {"size", size}, {"color", color}};
}

std::string count_label(size_t count, const char* singular, const char* plural)
{
    return std::to_string(count) + " " + (count == 1 ? singular : plural);
}

void draw_dashboard(const SceneSummary& summary, const std::string& launch_error, const std::string& tile_size, const TilePreview& preview, const std::filesystem::path& preview_path)
{
    json tile = icon("video-camera", 24);
    if (tile_size != "small") {
        tile = {{"type", "row"}, {"align", "center"}, {"gap", 8}, {"children", json::array({
            icon("video-camera", 24), text("Camera", "small"),
        })}};
    }
    tile["tooltip"] = "Virtual Camera";
    send({{"type", "tile"}, {"view", tile}});
    json details = json::array({text("ACTIVE SCENE", "small", "dim"), text(summary.name, "title")});
    if (summary.available) {
        details.push_back(text(count_label(summary.sources, "source", "sources") + "  /  " +
                               std::to_string(summary.visible) + " visible", "small", "dim"));
        if (summary.sources) details.push_back(text(
            count_label(summary.images, "image", "images") + "  /  " +
            count_label(summary.texts, "text source", "text sources") + "  /  " +
            count_label(summary.live, "live input", "live inputs"), "small", "dim"));
        else details.push_back(text("Add sources in the editor to build a camera scene.", "small", "dim"));
    } else {
        auto warning = text("Open the editor to review your saved scenes.", "small", "dim");
        warning["wrap"] = true;
        details.push_back(warning);
    }
    json children = json::array();
    children.push_back(text(summary.camera_started ? "Live camera output" : "Camera output stopped", "body"));
    if (preview.ready) {
        const auto encoded = preview_path.u8string();
        children.push_back({{"type", "image"}, {"path", std::string(encoded.begin(), encoded.end())}, {"width", 400}, {"rounding", 10}});
    } else {
        auto hint = text(summary.camera_started
            ? (preview.error.empty() ? "Connecting to Fenn Virtual Camera..." : preview.error)
            : "Start virtual camera in the editor to preview its output here.", "small", "dim");
        hint["wrap"] = true;
        children.push_back(hint);
    }
    if (summary.available) {
        children.push_back({{"type", "chips"}, {"id", "scene_select"}, {"options", summary.names},
                            {"selected", summary.selected}, {"tooltip", "Switch the active camera scene"}});
    }
    children.push_back({{"type", "card"}, {"padding", 10}, {"gap", 4}, {"children", details}});
    children.push_back({{"type", "button"}, {"id", "open_editor"}, {"label", "Open Editor"},
                        {"icon", "arrow-square-out"}, {"primary", true}, {"width", 0}});
    if (!launch_error.empty()) {
        auto error = text(launch_error, "small", "red");
        error["wrap"] = true;
        children.push_back(error);
    }
    send({{"type", "page"},
          {"actions", json::array({{{"id", "refresh"}, {"icon", "arrow-clockwise"}, {"tooltip", "Refresh scene details"}}})},
          {"view", {{"type", "column"}, {"gap", 10}, {"scroll", true}, {"children", children}}}});
}

bool matches(const json& message, const char* key, const char* expected)
{
    const auto field = message.find(key);
    return field != message.end() && *field == expected;
}

bool open_editor(HANDLE& editor)
{
    if (editor && WaitForSingleObject(editor, 0) == WAIT_OBJECT_0) {
        CloseHandle(editor);
        editor = nullptr;
    }
    if (const auto window = FindWindowW(L"FennEditorPrototype", nullptr)) {
        ShowWindow(window, SW_RESTORE);
        SetForegroundWindow(window);
        return true;
    }
    if (editor) return true;
    wchar_t module[32768]{};
    const auto length = GetModuleFileNameW(nullptr, module, 32768);
    const auto path = std::filesystem::path(module).parent_path() / L"fenn-editor-0.0.17.exe";
    STARTUPINFOW startup{};
    startup.cb = sizeof(startup);
    PROCESS_INFORMATION process{};
    if (length && length < 32768 &&
        CreateProcessW(path.c_str(), nullptr, nullptr, nullptr, FALSE,
                       CREATE_NEW_PROCESS_GROUP, nullptr, nullptr, &startup, &process)) {
        editor = process.hProcess;
        CloseHandle(process.hThread);
        return true;
    }
    send({{"type", "log"}, {"level", "error"},
          {"message", "Could not open the editor. Win32 error " + std::to_string(GetLastError())}});
    return false;
}
}

// Bounded stdin reader: block completely when closed, poll only on the open page.
class ProtocolInput {
    HANDLE input = GetStdHandle(STD_INPUT_HANDLE);
    std::string pending;
public:
    bool eof = false;
    std::optional<std::string> line(bool page_open) {
        const auto deadline = GetTickCount64() + 150;
        for (;;) {
            const auto newline = pending.find('\n');
            if (newline != std::string::npos) {
                auto value = pending.substr(0, newline); pending.erase(0, newline + 1); return value;
            }
            if (eof) {
                if (pending.empty()) return {};
                auto value = std::move(pending); pending.clear(); return value;
            }
            if (page_open && GetFileType(input) == FILE_TYPE_PIPE) {
                DWORD available = 0;
                if (!PeekNamedPipe(input, nullptr, 0, nullptr, &available, nullptr)) { eof = true; continue; }
                if (!available) {
                    if (GetTickCount64() >= deadline) return {};
                    Sleep(10); continue;
                }
            }
            char bytes[4096]; DWORD count = 0;
            if (!ReadFile(input, bytes, sizeof(bytes), &count, nullptr) || !count) { eof = true; continue; }
            pending.append(bytes, count);
            if (pending.size() > 65536 && pending.find('\n') == std::string::npos) pending.clear();
        }
    }
};

bool switch_scene(size_t index, const std::string& expected_name)
{
    const auto path = scene_path();
    if (!std::filesystem::exists(path) || std::filesystem::file_size(path) > 1024 * 1024)
        throw std::runtime_error("Open the editor to create or repair your scenes first.");
    auto saved = json::parse(std::ifstream(path));
    if (index >= saved.at("scenes").size() || saved.at("scenes").at(index).at("name") != expected_name)
        throw std::runtime_error("The scene list changed. Refresh and choose again.");
    if (const auto editor_window = FindWindowW(L"FennEditorPrototype", nullptr)) {
        if (!IsWindowEnabled(editor_window)) throw std::runtime_error("Finish the open editor dialog before switching scenes.");
        TileSceneRequest request{};
        request.index = static_cast<unsigned>(index);
        if (expected_name.size() >= sizeof(request.name)) throw std::runtime_error("Invalid scene name.");
        std::memcpy(request.name, expected_name.data(), expected_name.size());
        COPYDATASTRUCT command{tile_scene_command, sizeof(request), &request};
        DWORD_PTR accepted = 0;
        if (!SendMessageTimeoutW(editor_window, WM_COPYDATA, 0, reinterpret_cast<LPARAM>(&command),
                                 SMTO_ABORTIFHUNG | SMTO_BLOCK, 1000, &accepted) || !accepted)
            throw std::runtime_error("The editor could not switch scenes. Try again after saving your edits.");
        return true;
    }
    SceneFileGuard guard;
    if (FindWindowW(L"FennEditorPrototype", nullptr)) throw std::runtime_error("The editor is opening. Choose the scene again.");
    saved = json::parse(std::ifstream(path));
    if (index >= saved.at("scenes").size() || saved.at("scenes").at(index).at("name") != expected_name)
        throw std::runtime_error("The scene list changed. Refresh and choose again.");
    saved["selected_scene"] = index;
    const auto serialized = saved.dump(2);
    if (serialized.size() > 1024 * 1024) throw std::runtime_error("Scene file is too large.");
    auto temporary = path; temporary += L".tile.tmp";
    { std::ofstream output(temporary, std::ios::binary); output.exceptions(std::ios::badbit | std::ios::failbit); output << serialized; }
    if (!MoveFileExW(temporary.c_str(), path.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH))
        throw std::runtime_error("Could not save the selected scene. Try again.");
    return true;
}

void start_capture_helper_if_needed(const SceneSummary& summary)
{
    if (!summary.camera_started || !summary.visible_live) return;
    wchar_t executable[32768]{};
    const auto length = GetModuleFileNameW(nullptr, executable, 32768);
    if (!length || length >= 32768) return;
    const auto path = std::filesystem::path(executable).parent_path() / L"camera-engine/FennCaptureHost-0.0.17.exe";
    STARTUPINFOW startup{}; startup.cb = sizeof(startup); startup.dwFlags = STARTF_USESHOWWINDOW; startup.wShowWindow = SW_HIDE;
    PROCESS_INFORMATION process{};
    const DWORD flags = CREATE_NO_WINDOW | CREATE_NEW_PROCESS_GROUP;
    BOOL started = CreateProcessW(path.c_str(), nullptr, nullptr, nullptr, FALSE, flags | CREATE_BREAKAWAY_FROM_JOB,
                                  nullptr, nullptr, &startup, &process);
    if (!started) started = CreateProcessW(path.c_str(), nullptr, nullptr, nullptr, FALSE, flags,
                                          nullptr, nullptr, &startup, &process);
    if (started) { CloseHandle(process.hThread); CloseHandle(process.hProcess); }
}

int main()
{
    const HRESULT com = CoInitializeEx(nullptr, COINIT_MULTITHREADED);
    HANDLE editor = nullptr;
    {
        TilePreview preview;
        ProtocolInput input;
        bool page_open = false;
        std::string launch_error, tile_size = "wide";
        auto preview_path = scene_path().parent_path() / L"tile-preview.png";
        auto summary = read_summary();
        auto redraw = [&] { draw_dashboard(summary, launch_error, tile_size, preview, preview_path); };
        redraw();
        ULONGLONG next_tick = 0;
        for (;;) {
            const auto line = input.line(page_open);
            if (!line && input.eof) break;
            bool refresh = false;
            if (line) {
                const auto message = json::parse(*line, nullptr, false);
                if (!message.is_object()) continue;
                if (matches(message, "type", "shutdown")) break;
                if (matches(message, "type", "page_open")) { page_open = true; preview.error.clear(); refresh = true; }
                else if (matches(message, "type", "page_close")) {
                    page_open = false; preview.stop(); DeleteFileW(preview_path.c_str()); refresh = true;
                } else if (matches(message, "type", "hello")) refresh = true;
                else if (matches(message, "type", "layout") && matches(message, "target", "tile")) {
                    if (matches(message, "size", "small") || matches(message, "size", "wide") || matches(message, "size", "large")) {
                        tile_size = message.at("size").get<std::string>(); refresh = true;
                    }
                } else if (matches(message, "type", "event")) {
                    if (matches(message, "id", "scene_select") && matches(message, "kind", "change")) {
                        try {
                            const auto& value = message.at("value");
                            const auto index = value.at("index").get<size_t>();
                            if (!summary.available || index >= summary.names.size() || (value.contains("label") && value.at("label") != summary.names[index]))
                                throw std::runtime_error("The scene list changed. Refresh and choose again.");
                            switch_scene(index, summary.names[index]);
                            launch_error.clear(); summary = read_summary();
                        } catch (const std::exception& error) { launch_error = error.what(); }
                        refresh = true;
                    } else if (matches(message, "kind", "click")) {
                        if (matches(message, "id", "open_editor") || matches(message, "id", "connect")) {
                            launch_error = open_editor(editor) ? "" : "Could not open the editor. Please try again."; refresh = true;
                        } else if (matches(message, "id", "refresh")) {
                            preview.stop(); preview.error.clear(); launch_error.clear(); refresh = true;
                        }
                    }
                }
            }
            if (refresh || (page_open && GetTickCount64() >= next_tick)) {
                next_tick = GetTickCount64() + 150;
                const auto previous = summary.names;
                const auto old_selection = summary.selected;
                const auto old_started = summary.camera_started;
                const auto old_sources = summary.sources;
                const auto old_visible = summary.visible;
                const auto old_available = summary.available;
                summary = read_summary();
                if (refresh && page_open && summary.available) start_capture_helper_if_needed(summary);
                if (page_open && summary.available && summary.camera_started) {
                    if (!preview.running() && preview.error.empty()) preview.start();
                    const bool was_ready = preview.ready;
                    const auto old_error = preview.error;
                    if (preview.write_frame(preview_path) && !was_ready) refresh = true;
                    if (old_error != preview.error) refresh = true;
                    if (!preview.error.empty()) preview.stop();
                } else if (preview.running()) { preview.stop(); DeleteFileW(preview_path.c_str()); refresh = true; }
                if (previous != summary.names || old_selection != summary.selected || old_started != summary.camera_started ||
                    old_sources != summary.sources || old_visible != summary.visible || old_available != summary.available) refresh = true;
                if (refresh) redraw();
            }
        }
        preview.stop(); DeleteFileW(preview_path.c_str());
    }
    if (editor) CloseHandle(editor);
    if (SUCCEEDED(com)) CoUninitialize();
}
