#pragma once

#include "misc.hpp"

constexpr std::string_view LINUX_PROJECT_PATH_KEY = "Path to project under WSL";
constexpr std::string_view WINDOWS_PROJECT_PATH_KEY = "Path to project on Windows";
constexpr std::string_view LINUX_SHARED_LIB_SUBPATH_KEY = "Subpath to shared lib under WSL";
constexpr std::string_view WINDOWS_SHARED_LIB_SUBPATH_KEY = "Subpath to shared lib on Windows";
constexpr std::string_view ANDROID_NATIVE_SUBPATH_KEY = "Subpath to Android native subdirectory";
constexpr std::string_view MESSAGE_MANAGER_ORIGIN_KEY = "Subpath to Message Manager origin";
constexpr std::string_view MESSAGE_MANAGER_WINDOWS_SUBPATH_KEY = "Subpath to Message Manager Windows destination";
constexpr std::string_view MESSAGE_MANAGER_ANDROID_SUBPATH_KEY = "Subpath to Message Manager Android destination";
constexpr std::string_view SERIALISER_WINDOWS_SUBPATH_KEY = "Subpath to Serialiser Windows destination";
constexpr std::string_view SERIALISER_LINUX_SUBPATH_KEY = "Subpath to Serialiser Linux origin";

struct Config {
    std::map<std::string_view, std::string> map{
        { LINUX_PROJECT_PATH_KEY, {} },
        { WINDOWS_PROJECT_PATH_KEY, {} },
        { LINUX_SHARED_LIB_SUBPATH_KEY, {} },
        { WINDOWS_SHARED_LIB_SUBPATH_KEY, {} },
        { ANDROID_NATIVE_SUBPATH_KEY, {} },
        { MESSAGE_MANAGER_ORIGIN_KEY, {} },
        { MESSAGE_MANAGER_WINDOWS_SUBPATH_KEY, {} },
        { MESSAGE_MANAGER_ANDROID_SUBPATH_KEY, {} },
        { SERIALISER_WINDOWS_SUBPATH_KEY, {} },
        { SERIALISER_LINUX_SUBPATH_KEY, {} },
    };

    struct Mapping {
        std::string_view key;
        std::string_view value;
    };

    void parse(std::span<char> line);
    std::string_view operator[](std::string_view key);
private:
    Mapping get_mapping(std::span<char> line);
};

[[nodiscard]] Config parse_config(std::string_view path);