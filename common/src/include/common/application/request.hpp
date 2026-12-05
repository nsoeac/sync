#pragma once

#include <common/thread.hpp>
#include <common/connection/connection.hpp>
#include <common/message_manager/message_manager.hpp>
#include <common/filesystem.hpp>

struct Directory_Listing_Response : Logger<"Directory Listing Response", Log_Level::Verbose> {
    lib::mm::Outbound_Handle &sink;
    Application_Events &application_events;
    Serialisable_Directory_Listing directory_listing;
    lib::wait_pool<2> wait_pool;
    lib::jthread thread;
    Directory_Listing_Response(lib::mm::Outbound_Handle &sink, Application_Events &events_out, Serialisable_Directory_Listing &&directory_listing);
    void loop();
    static lib::threads::return_type thread_entry(lib::threads::argument_type argument);
};

struct Directory_Listing_Request : Logger<"Directory Listing Request", Log_Level::Verbose> {
    lib::mm::Inbound_Handle source;
    Application_Events &application_events;
    Deserialise_Result<Serialisable_Directory_Listing> deserialise_result;
    lib::wait_pool<2> wait_pool;
    lib::jthread thread;
    Directory_Listing_Request(lib::mm::Inbound_Handle source, Application_Events &events_out);
    void loop();
    static lib::threads::return_type thread_entry(lib::threads::argument_type argument);
};