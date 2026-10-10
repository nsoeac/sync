#pragma once

#include "misc.hpp"

struct Config {
    std::string wsl_root;
    std::string windows_root;
    std::string lib_source;
    std::string lib_destination;
    std::vector<std::string> to_wsl;
    std::vector<std::string> to_windows;

    void parse(std::span<char> line);
private:
    static constexpr std::string_view WSL_ROOT_KEY = "WSL root";
    static constexpr std::string_view WINDOWS_ROOT_KEY = "Windows root";
    static constexpr std::string_view LIB_SOURCE_KEY = "Lib source";
    static constexpr std::string_view LIB_DESTINATION_KEY = "Lib destination";
    static constexpr std::string_view TO_WSL_KEY = "To WSL";
    static constexpr std::string_view TO_WINDOWS_KEY = "To Windows";

    struct Mapping {
        std::string_view key;
        std::string_view value;
    };

    Mapping get_mapping(std::span<char> line);
};

[[nodiscard]] Config parse_config(std::string_view path);