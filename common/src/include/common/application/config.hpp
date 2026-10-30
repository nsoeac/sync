#pragma once

struct Config {
    uint16_t port;
    Config(uint16_t port);
};

Config parse_config(std::span<const char> buffer);