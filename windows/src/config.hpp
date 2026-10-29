#pragma once

struct Config {
    uint16_t port;
    Config(uint16_t port);
};

Config read_config(std::string_view config_path);