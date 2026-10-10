#pragma once

struct Config {
    std::string port;
    std::string address;
    std::string config_path;
};

Config read_config(std::string_view config_path);