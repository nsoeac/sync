#include "config.hpp"

static constexpr size_t EXPECTED_CONFIG_LINE_COUNT = 1;

[[nodiscard]] static std::vector<std::span<const char>> read_lines(std::span<const char> buffer) {
    auto it = buffer.begin();
    std::vector<std::span<const char>> lines;

    while (it != buffer.end()) {
        auto line_beginning = it;

        while ((it != buffer.end()) && !((*it == '\r') || (*it == '\n'))) {
            ++it;
        }

        auto line_ending = it;

        if ((it != buffer.end()) && (*it == '\r')) {
            ++it;

            if ((it != buffer.end()) && (*it == '\n')) {
                ++it;
            }
        } else if ((it != buffer.end()) && (*it == '\n')) {
            ++it;
        }

        std::span<const char> line(line_beginning, line_ending);
        lines.push_back(line);
    }

    return lines;
}

static uint16_t read_port(std::span<const char> string) {
    char *string_end = nullptr;
    long port = std::strtol(string.data(), &string_end, 10);
    ptrdiff_t characters_read = string_end - string.data();

    if (characters_read != static_cast<ptrdiff_t>(string.size())) {
        throw std::runtime_error(std::format("strtol read a different number of characters for the port than expected (expected {} and got {})", string.size(), characters_read));
    }

    if ((port <= 0) || (port > std::numeric_limits<uint16_t>::max())) {
        throw std::runtime_error(std::format("Invalid port: {}", port));
    }

    return static_cast<uint16_t>(port);
}

Config::Config(uint16_t port) : port(port) {}

Config parse_config(std::span<const char> buffer) {
    std::vector<std::span<const char>> lines = read_lines(buffer);

    if (lines.size() != EXPECTED_CONFIG_LINE_COUNT) {
        throw std::runtime_error(std::format("Expected {} config lines; got {} lines", EXPECTED_CONFIG_LINE_COUNT, lines.size()));
    }

    uint16_t port = read_port(lines[0]);
    Config config{ port };
    return config;
}