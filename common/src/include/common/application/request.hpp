#pragma once

#include <common/thread.hpp>
#include <common/connection/connection.hpp>
#include <common/serialiser/serialiser.hpp>
#include <common/message_manager/message_manager.hpp>
#include <common/queue.hpp>

struct Stream_Base {
    const size_t id;
    Stream_Base(size_t id);
};

struct Complete : Stream_Base {};
struct Stopped : Stream_Base {};
using Stream_Event_Queue = Signal_Queue<std::variant<Complete, Stopped>, 64>;

struct Directory_Listing_Response : Stream_Base {
    Directory_Serialiser serialiser;
    lib::mm::Response_Handle *sink;
    Stream_Event_Queue *events_out;
    lib::wait_pool<2> wait_pool;
    lib::jthread thread;
    Directory_Listing_Response(size_t id, std::string_view path, Stream_Event_Queue *events_out, lib::mm::Response_Handle *sink);
    void loop();
    static lib::threads::return_type thread_entry(lib::threads::argument_type argument);
};

struct Directory_Listing_Request : Stream_Base {
    Directory_Deserialiser deserialiser;
    lib::mm::Request_Handle *source;
    Stream_Event_Queue *events_out;
    lib::jthread thread;
    lib::wait_pool<2> wait_pool;
    Directory_Listing_Request(size_t id, Stream_Event_Queue *events_out, lib::mm::Request_Handle *source);
    void loop();
    static lib::threads::return_type thread_entry(lib::threads::argument_type argument);
};