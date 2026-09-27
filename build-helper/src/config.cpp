#include "config.hpp"

static void skip_line_ending(std::span<char> buffer, std::span<char>::iterator &it) {
    if (it != buffer.end()) {
        if (*it == '\n') {
            ++it;
        } else if (*it == '\r') {
            ++it;
            if (it != buffer.end() && *it == '\n') {
                ++it;
            }
        }
    }
}

void Config::parse(std::span<char> line) {
    if (line.empty()) {
        std::println("Ignoring blank line");
        return;
    }

    // Ignore comments.

    if (*line.begin() == '#') {
        return;
    }

    Mapping mapping = get_mapping(line);

    if (map.contains(mapping.key)) {
        auto &value = map[mapping.key];
        if (value.empty()) {
            value = mapping.value;
        } else {
            throw std::runtime_error("Value already set");
        }
    }
}

std::string_view Config::operator[](std::string_view key) {
    if (!map.contains(key)) {
        throw std::runtime_error("Invalid config key");
    }

    if (map[key].empty()) {
        throw std::runtime_error("Missing config value");
    }

    return map[key];
}

Config::Mapping Config::get_mapping(std::span<char> line) {
    auto colon_it = std::ranges::find(line, ':');

    if (colon_it == line.end()) {
        throw std::runtime_error("Invalid config line (missing colon)");
    }

    Mapping mapping;
    mapping.key = to_string_view(trim_whitespace({ line.begin(), colon_it }));

    if (mapping.key.empty()) {
        throw std::runtime_error("Invalid config line (missing key)");
    }

    mapping.value = to_string_view(trim_whitespace({ colon_it + 1, line.end() }));

    if (mapping.value.empty()) {
        throw std::runtime_error("Invalid config line (missing value)");
    }

    return mapping;
}

[[nodiscard]] Config parse_config(std::string_view path) {
    std::vector<std::byte> raw_contents = read_file(path);
    std::span<char> contents{ reinterpret_cast<char *>(raw_contents.data()), raw_contents.size() };

    Config config;

    auto it = contents.begin();

    while (it != contents.end()) {
        auto line_start = it;

        while ((it != contents.end()) && (*it != '\r') && (*it != '\n')) {
            ++it;
        }

        std::span<char> line{ line_start, it };
        config.parse(line);
        skip_line_ending(contents, it);
    }

    if (!std::ranges::all_of(config.map, [](auto &pair) {
            auto &[key, value] = pair;
            return !value.empty();
        })) {
        throw std::runtime_error("Missing config value");
    }

    std::println("Config:");
    for (auto &[key, value] : config.map) {
        std::println("\t{} = {}", key, value);
    }

    return config;
}