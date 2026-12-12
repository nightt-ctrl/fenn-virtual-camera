#include <iostream>
#include <string>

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
            matches(message, "id", button_id) &&
            matches(message, "kind", "click")) {
            draw_tile("Connected");
            send({
                {"type", "log"},
                {"level", "info"},
                {"message", "Native launcher received a Fenn click."},
            });
        }
    }
}
