#include "config.hpp"

#include "lib/lib.hpp"

Config::Config(uint16_t port) : port(port) {}

static constexpr int EXPECTED_CONFIG_LINE_COUNT = 1;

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

Config read_config(std::string_view config_path) {
    std::vector<std::byte> buffer = read_file(config_path);
    std::span<const char> span{ reinterpret_cast<char *>(buffer.data()), buffer.size() };
    std::vector<std::span<const char>> lines = read_lines(span);

    if (lines.size() != EXPECTED_CONFIG_LINE_COUNT) {
        throw std::runtime_error(std::format("Expected {} config lines; got {} lines", EXPECTED_CONFIG_LINE_COUNT, lines.size()));
    }

    uint16_t port = read_port(lines[0]);
    Config config{ port };
    return config;
}