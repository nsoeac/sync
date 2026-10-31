#pragma once

#include "../synchronisation.hpp"
#include "../message_manager/message_manager.hpp"

struct Config {
    uint16_t port;
    Config(uint16_t port);
};

Config parse_config(std::span<const char> buffer);

struct Connection_Manager_Base {
};

template <typename Application_Type, typename Connection_Manager_Type, typename Connection_Type>
struct Wrapper_Base {
    lib::event event;
    Connection_Manager_Type connection_manager;
    
};