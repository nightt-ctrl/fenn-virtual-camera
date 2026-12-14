#include <iostream>
#include <string>
#include <filesystem>
#include <fstream>
#include <windows.h>
#include <nlohmann/json.hpp>

namespace {
using nlohmann::json;

struct SceneSummary {
    std::string name = "Scene 1";
    size_t sources = 0, visible = 0, images = 0, texts = 0, live = 0;
    bool available = true;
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
                else if (type == "video" || type == "webcam" || type == "screen" || type == "window") ++summary.live;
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

void draw_dashboard(const SceneSummary& summary, const std::string& launch_error, const std::string& tile_size)
{
    json tile = icon("video-camera", 24);
    if (tile_size != "small") {
        tile = {{"type", "row"}, {"align", "center"}, {"gap", 8}, {"children", json::array({
            icon("video-camera", 24), text("Camera", "small"),
        })}};
    }
    tile["tooltip"] = "Virtual Camera";
    send({{"type", "tile"}, {"view", tile}});
    json details = json::array({text("SAVED SCENE", "small", "dim"), text(summary.name, "title")});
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
    json children = json::array({
        // Keep page headings flat: a row containing a column expands vertically in Fenn.
        text("Your camera workspace", "title"),
        text("Arrange your scene in the editor", "small", "dim"),
        {{"type", "card"}, {"padding", 12}, {"gap", 5}, {"children", details}},
        {{"type", "button"}, {"id", "open_editor"}, {"label", "Open Editor"},
         {"icon", "arrow-square-out"}, {"primary", true}, {"width", 0}},
        text("Choose Fenn Virtual Camera in the camera selector of your video app.", "small", "dim"),
    });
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
    const auto path = std::filesystem::path(module).parent_path() / L"fenn-editor-0.0.10.exe";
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

int main()
{
    HANDLE editor = nullptr;
    std::string launch_error;
    std::string tile_size = "wide";
    draw_dashboard(read_summary(), launch_error, tile_size);
    for (std::string line; std::getline(std::cin, line);) {
        const auto message = json::parse(line, nullptr, false);
        if (!message.is_object()) continue;
        if (matches(message, "type", "shutdown")) break;
        if (matches(message, "type", "event") && matches(message, "kind", "click")) {
            if (matches(message, "id", "open_editor") || matches(message, "id", "connect")) {
                launch_error = open_editor(editor) ? "" : "Could not open the editor. Please try again.";
                draw_dashboard(read_summary(), launch_error, tile_size);
            } else if (matches(message, "id", "refresh")) draw_dashboard(read_summary(), launch_error, tile_size);
        } else if (matches(message, "type", "hello")) {
            draw_dashboard(read_summary(), launch_error, tile_size);
        } else if (matches(message, "type", "page_open")) {
            launch_error = open_editor(editor) ? "" : "Could not open the editor. Please try again.";
            draw_dashboard(read_summary(), launch_error, tile_size);
        } else if (matches(message, "type", "layout") && matches(message, "target", "tile")) {
            if (matches(message, "size", "small") || matches(message, "size", "wide") || matches(message, "size", "large")) {
                tile_size = message.at("size").get<std::string>();
                draw_dashboard(read_summary(), launch_error, tile_size);
            }
        }
    }
    if (editor) CloseHandle(editor);
}
