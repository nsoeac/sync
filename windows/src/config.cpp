#include "config.hpp"

#include "lib/lib.hpp"

static constexpr int expected_config_line_count = 2;
constexpr bool PRINT_DEBUG_STRINGS = false;

Config read_config(std::string_view config_path) {
    if (PRINT_DEBUG_STRINGS) {
        std::println("Reading config");
    }

    std::vector<std::byte> buffer = read_file(config_path);
    std::span<const char> span{ reinterpret_cast<char *>(buffer.data()), buffer.size() };
    std::vector<std::span<const char>> lines = read_lines(span);

    if (lines.size() != expected_config_line_count) {
        throw std::runtime_error(std::format("Expected {} config lines; got {} lines", expected_config_line_count, lines.size()));
    }

    Config config;
    config.port = std::string(lines[0].begin(), lines[0].end());
    config.address = std::string(lines[1].begin(), lines[1].end());
    return config;
}