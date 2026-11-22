#pragma once

#include <common/thread.hpp>
#include <common/connection.hpp>
#include <common/serialiser/serialiser.hpp>
#include <common/message_manager/message_manager.hpp>
#include <common/queue.hpp>

struct Request_Base {
    const size_t id;
    Request_Base(size_t id);
};

struct Request_Complete : Request_Base {};
struct Request_Stopped : Request_Base {};
using Request_Event_Queue = Signal_Queue<std::variant<Request_Complete, Request_Stopped>, 64>;

struct Directory_Listing_Request : Request_Base {
    Directory_Serialiser serialiser;
    lib::mm::Message_Manager_Handle *sink;
    Request_Event_Queue *events_out;
    std::array<lib::handle_type, 2> wait_objects;
    lib::jthread thread;
    Directory_Listing_Request(size_t id, std::string_view path, Request_Event_Queue *events_out, lib::mm::Message_Manager_Handle *sink);
    void loop();
    static lib::threads::return_type thread_entry(lib::threads::argument_type argument);
};