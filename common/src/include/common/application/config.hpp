#pragma once

#include "../synchronisation.hpp"
#include "../message_manager/message_manager.hpp"

struct Config {
    uint16_t port;
    Config(uint16_t port);
};

Config parse_config(std::span<const char> buffer);