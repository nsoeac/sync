#pragma once

#include <common/networking.hpp>
#include <common/queue.hpp>

struct Connection_Ready {
    size_t connection_identifier;
    lib::socket socket;
    Connection_Ready(size_t connection_identifier, lib::socket &&socket);
};

struct Connection_Data {
    size_t connection_identifier;
    std::vector<std::byte> buffer;
    Connection_Data(size_t connection_identifier, std::vector<std::byte> &&buffer);
};

struct Connection_Timed_Out {
    size_t connection_identifier;
    Connection_Timed_Out(size_t connection_identifier);
};

using Application_Event = std::variant<Connection_Ready, Connection_Data, Connection_Timed_Out>;

#if defined(_MSC_VER)
using Application_Events = Atomic_Queue<Application_Event, 256>;
#else
using Application_Events = Signal_Queue<Application_Event, 256>;
#endif

struct Connection_Settings_Changed {
    bool can_connect_automatically;
    Connection_Settings_Changed(bool can_connect_automatically);
};

using Connection_UI_Event = std::variant<Connection_Settings_Changed>; // TODO: Rename this.