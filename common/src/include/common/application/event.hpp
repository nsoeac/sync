#pragma once

#include <common/socket.hpp>
#include <common/queue.hpp>

struct Connection_Ready {
    lib::socket socket;
    Connection_Ready(lib::socket &&socket);
};

using Application_Event = std::variant<Connection_Ready>;

#if defined(_MSC_VER)
using Application_Events = Atomic_Queue<Application_Event, 256>;
#else
template <typename T, size_t S>
using Application_Events = Signal_Queue<Application_Event, 256>;
#endif