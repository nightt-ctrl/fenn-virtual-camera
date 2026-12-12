#include <iostream>
#include <string>
#include <filesystem>
#include <windows.h>

#include <nlohmann/json.hpp>

namespace {
using nlohmann::json;

constexpr const char* button_id = "connect";

void send(const json& message)
{
    std::cout << message.dump() << std::endl;
}

void draw_ready_tile()
{
    send({
        {"type", "tile"},
        {"view", {
            {"type", "button"},
            {"id", button_id},
            {"label", "Ready"},
        }},
    });
}

void draw_connected_tile()
{
    send({
        {"type", "tile"},
        {"view", {{"type", "text"}, {"text", "Connected"}, {"size", "title"}}},
    });
}

bool matches(const json& message, const char* key, const char* expected)
{
    const auto field = message.find(key);
    return field != message.end() && *field == expected;
}

void open_editor(HANDLE& editor)
{
    if (editor && WaitForSingleObject(editor, 0) == WAIT_OBJECT_0) {
        CloseHandle(editor);
        editor = nullptr;
    }
    if (editor) {
        return;
    }

    wchar_t module[32768]{};
    const auto length = GetModuleFileNameW(nullptr, module, 32768);
    const auto path = std::filesystem::path(module).parent_path() / L"fenn-editor-check.exe";
    STARTUPINFOW startup{};
    startup.cb = sizeof(startup);
    PROCESS_INFORMATION process{};
    if (length && length < 32768 &&
        CreateProcessW(path.c_str(), nullptr, nullptr, nullptr, FALSE,
                       CREATE_NEW_PROCESS_GROUP, nullptr, nullptr, &startup, &process)) {
        editor = process.hProcess;
        CloseHandle(process.hThread);
    } else {
        send({{"type", "log"}, {"level", "error"},
              {"message", "Could not open the editor. Win32 error " + std::to_string(GetLastError())}});
    }
}
}

int main()
{
    HANDLE editor = nullptr;
    bool connected = false;
    send({{"type", "close_page"}});
    draw_ready_tile();

    for (std::string line; std::getline(std::cin, line);) {
        const auto message = json::parse(line, nullptr, false);
        if (!message.is_object()) {
            continue;
        }
        if (matches(message, "type", "shutdown")) {
            break;
        }
        if (connected && matches(message, "type", "tile_click")) {
            open_editor(editor);
            send({{"type", "log"}, {"level", "info"},
                  {"message", "Native launcher received a tile click; opening the editor."}});
        }
        if (matches(message, "type", "event") &&
            matches(message, "id", button_id) &&
            matches(message, "kind", "click")) {
            connected = true;
            draw_connected_tile();
            send({
                {"type", "log"},
                {"level", "info"},
                {"message", "Ready selected; Fenn connection confirmed."},
            });
            open_editor(editor);
        }
    }
    if (editor) {
        CloseHandle(editor);
    }
}
