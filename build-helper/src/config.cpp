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

    if (mapping.key == WSL_ROOT_KEY) {
        wsl_root = mapping.value;
    } else if (mapping.key == WINDOWS_ROOT_KEY) {
        windows_root = mapping.value;
    } else if (mapping.key == LIB_SOURCE_KEY) {
        lib_source = mapping.value;
    } else if (mapping.key == LIB_DESTINATION_KEY) {
        lib_destination = mapping.value;
    } else if (mapping.key == TO_WSL_KEY) {
        to_wsl.push_back(std::string(mapping.value));
    } else if (mapping.key == TO_WINDOWS_KEY) {
        to_windows.push_back(std::string(mapping.value));
    } else {
        throw std::runtime_error("Invalid mapping");
    }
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

    std::println("Config");
    std::println("WSL root: {}", config.wsl_root);
    std::println("Windows root: {}", config.windows_root);
    std::println("Lib source: {}", config.lib_source);
    std::println("Lib destination: {}", config.lib_destination);
    for (auto &p : config.to_wsl) {
        std::println("To WSL: {}", p);
    }
    for (auto &p : config.to_windows) {
        std::println("To Windows: {}", p);
    }

    return config;
}