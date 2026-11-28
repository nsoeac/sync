#pragma once

#include <common/thread.hpp>
#include <common/connection/connection.hpp>
#include <common/serialiser/serialiser.hpp>
#include <common/message_manager/message_manager.hpp>
#include <common/queue.hpp>

struct Stream_Base {
    const size_t connection_identifier;
    const lib::mm::Message_Index message_index;
    Stream_Base(size_t connection_identifier, lib::mm::Message_Index message_index);
};

struct Complete : Stream_Base {};
struct Stopped : Stream_Base {};
using Stream_Event_Queue = Signal_Queue<std::variant<Complete, Stopped>, 64>;

struct Directory_Listing_Response {
    lib::mm::Response_Handle &sink;
    Directory_Serialiser serialiser;
    Stream_Event_Queue *events_out;
    lib::wait_pool<2> wait_pool;
    lib::jthread thread;
    Directory_Listing_Response(lib::mm::Response_Handle &sink, std::string_view path, Stream_Event_Queue *events_out);
    void loop();
    static lib::threads::return_type thread_entry(lib::threads::argument_type argument);
};

struct Directory_Listing_Request : Stream_Base {
    lib::mm::Request_Handle &source;
    Directory_Deserialiser deserialiser;
    Stream_Event_Queue *events_out;
    lib::jthread thread;
    lib::wait_pool<2> wait_pool;
    Directory_Listing_Request(lib::mm::Request_Handle &source, Stream_Event_Queue *events_out);
    void loop();
    static lib::threads::return_type thread_entry(lib::threads::argument_type argument);
};