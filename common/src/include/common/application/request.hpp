#pragma once

#include <common/thread.hpp>
#include <common/connection/connection.hpp>
#include <common/serialiser/serialiser.hpp>
#include <common/message_manager/message_manager.hpp>
#include <common/filesystem.hpp>

struct Directory_Listing_Response : Logger<"Directory Listing Response", Log_Level::Verbose> {
    lib::mm::Outbound_Handle &sink;
    Application_Events &application_events;
    Directory_Serialiser serialiser;
    lib::wait_pool<2> wait_pool;
    lib::jthread thread;
    Directory_Listing_Response(lib::mm::Outbound_Handle &sink, Application_Events &events_out, std::string_view path);
    void loop();
    static lib::threads::return_type thread_entry(lib::threads::argument_type argument);
};

struct Directory_Listing_Request : Logger<"Directory Listing Request", Log_Level::Verbose> {
    lib::mm::Message_Manager &manager;
    lib::mm::Inbound::Stream &message;
    Application_Events &application_events;
    Directory_Listing directory_listing;
    lib::wait_pool<2> wait_pool;
    lib::jthread thread;
    Directory_Listing_Request(Stream::Inbound &source, Application_Events &events_out);
    void loop();
    static lib::threads::return_type thread_entry(lib::threads::argument_type argument);
};