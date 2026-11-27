#pragma once

#include <common/networking.hpp>
#include <common/queue.hpp>

struct Connection_Ready {
    struct Connection_Manager &manager;
    size_t connection_identifier;
    lib::socket socket;
    Connection_Ready(struct Connection_Manager &manager, size_t connection_identifier, lib::socket &&socket);
};

struct Connection_Data {
    size_t connection_identifier;
    std::vector<std::byte> buffer;
    Connection_Data(size_t connection_identifier, std::vector<std::byte> &&buffer);
};

struct Disconnected_Internal {
    size_t connection_identifier;
    lib::socket socket;
    Disconnected_Internal(size_t connection_identifier, lib::socket &&socket);
};

struct Disconnected {
    size_t connection_identifier;
    Disconnected(size_t connection_identifier);
};

using Application_Event = std::variant<Connection_Ready, Connection_Data, Disconnected>;

#if defined(_MSC_VER)
using Application_Events = Atomic_Queue<Application_Event, 256>;
#else
using Application_Events = Signal_Queue<Application_Event, 256>;
#endif

struct Connection_Settings_Changed {
    bool can_connect_automatically;
    Connection_Settings_Changed(bool can_connect_automatically);
};

using Connection_Manager_Events = std::variant<Connection_Settings_Changed, Disconnected_Internal>; // TODO: Rename this.