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

void draw_tile(const char* label)
{
    send({
        {"type", "tile"},
        {"view", {
            {"type", "button"},
            {"id", button_id},
            {"label", label},
        }},
    });
}

bool matches(const json& message, const char* key, const char* expected)
{
    const auto field = message.find(key);
    return field != message.end() && *field == expected;
}
}

int main()
{
    HANDLE editor = nullptr;
    draw_tile("Ready");

    for (std::string line; std::getline(std::cin, line);) {
        const auto message = json::parse(line, nullptr, false);
        if (!message.is_object()) {
            continue;
        }
        if (matches(message, "type", "shutdown")) {
            break;
        }
        if (matches(message, "type", "event") &&
            matches(message, "id", "open-editor") &&
            matches(message, "kind", "click")) {
            if (editor && WaitForSingleObject(editor, 0) == WAIT_OBJECT_0) {
                CloseHandle(editor);
                editor = nullptr;
            }
            if (!editor) {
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
        if (matches(message, "type", "event") &&
            matches(message, "id", button_id) &&
            matches(message, "kind", "click")) {
            draw_tile("Connected");
            send({
                {"type", "log"},
                {"level", "info"},
                {"message", "Native launcher received a Fenn click."},
            });
            send({
                {"type", "page"},
                {"view", {{"type", "button"}, {"id", "open-editor"}, {"label", "Open Editor"}}},
            });
        }
    }
    if (editor) {
        CloseHandle(editor);
    }
}
