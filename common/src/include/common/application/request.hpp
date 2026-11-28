#pragma once

#include <common/thread.hpp>
#include <common/connection/connection.hpp>
#include <common/serialiser/serialiser.hpp>
#include <common/message_manager/message_manager.hpp>

struct Directory_Listing_Response {
    lib::mm::Response_Handle &sink;
    Application_Events &application_events;
    Directory_Serialiser serialiser;
    lib::wait_pool<2> wait_pool;
    lib::jthread thread;
    Directory_Listing_Response(lib::mm::Response_Handle &sink, Application_Events &events_out, std::string_view path);
    void loop();
    static lib::threads::return_type thread_entry(lib::threads::argument_type argument);
};

// struct Directory_Listing_Request {
//     lib::mm::Request_Handle &source;
//     Application_Events &events_out;
//     Directory_Deserialiser deserialiser;
//     lib::jthread thread;
//     lib::wait_pool<2> wait_pool;
//     Directory_Listing_Request(lib::mm::Request_Handle &source, Application_Events &events_out);
//     void loop();
//     static lib::threads::return_type thread_entry(lib::threads::argument_type argument);
// };