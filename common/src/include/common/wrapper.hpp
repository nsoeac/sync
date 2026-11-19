#pragma once

#include <common/connection.hpp>

struct Wrapper;

struct Wrapper_Base {
    Connection_Events connection_events;
    lib::event stop_event;
    Connection_Manager connection_manager;
    Wrapper_Base(Connection_Manager::Init connection_manager_init) : connection_manager{ connection_manager_init, &connection_events, stop_event.base() } {}
};