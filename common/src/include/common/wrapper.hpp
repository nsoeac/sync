#pragma once

#include "queue.hpp"
#include "connection.hpp"

struct Wrapper;

struct Wrapper_Base {
#if defined(_MSC_VER)
    Atomic_Queue<Connection_Event, 64> connection_events;
#else
    Signal_Queue<Connection_Event, 64> connection_events;
#endif
    lib::event stop_event;
    Connection_Manager connection_manager;
    Wrapper_Base(Connection_Manager::Init_State connection_manager_init_state) : connection_manager{ connection_manager_init_state } {}
};