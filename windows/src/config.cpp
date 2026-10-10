#include "config.hpp"

#include "lib/lib.hpp"

static constexpr int expected_config_line_count = 2;
constexpr bool print_debug_strings = false;

Config read_config(std::string_view config_path) {
    if (print_debug_strings) {
        std::println("Reading config");
    }

    std::vector<char> buffer = read_file(config_path);
    std::vector<std::span<char>> lines = read_lines(buffer);

    if (lines.size() != expected_config_line_count) {
        throw std::runtime_error(std::format("Expected {} config lines; got {} lines", expected_config_line_count, lines.size()));
    }

    Config config;
    config.port = std::string(lines[0].begin(), lines[0].end());
    config.address = std::string(lines[1].begin(), lines[1].end());
    return config;
}