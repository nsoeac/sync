#pragma once

#include <common/thread.hpp>
#include <common/connection/connection.hpp>
#include <common/serialiser/serialiser.hpp>
#include <common/message_manager/message_manager.hpp>

namespace detail {

#if defined(_MSC_VER)
inline constexpr char DIRECTORY_LISTING_RESPONSE_MODULE_NAME[] = "Directory Listing Response";
inline constexpr char DIRECTORY_LISTING_REQUEST_MODULE_NAME[] = "Directory Listing Request";
#else
inline constexpr char DIRECTORY_LISTING_RESPONSE_MODULE_NAME[] = "sync.directory_listing_response";
inline constexpr char DIRECTORY_LISTING_REQUEST_MODULE_NAME[] = "sync.directory_listing_request";
#endif

inline constexpr Log_Level DIRECTORY_LISTING_LOG_LEVEL = Log_Level::Verbose;

}

struct Directory_Listing_Response : Module_Logger<detail::DIRECTORY_LISTING_RESPONSE_MODULE_NAME, detail::DIRECTORY_LISTING_LOG_LEVEL> {
    lib::mm::Outbound_Handle &sink;
    Application_Events &application_events;
    Directory_Serialiser serialiser;
    lib::wait_pool<2> wait_pool;
    lib::jthread thread;
    Directory_Listing_Response(lib::mm::Outbound_Handle &sink, Application_Events &events_out, std::string_view path);
    void loop();
    static lib::threads::return_type thread_entry(lib::threads::argument_type argument);
};

struct Directory_Listing_Request : Module_Logger<detail::DIRECTORY_LISTING_REQUEST_MODULE_NAME, detail::DIRECTORY_LISTING_LOG_LEVEL> {
    lib::mm::Message_Manager& manager;
    lib::mm::Inbound::Stream& message;
    Application_Events &application_events;
    Directory_Deserialiser deserialiser;
    lib::wait_pool<2> wait_pool;
    lib::jthread thread;
    Directory_Listing_Request(Stream::Inbound &source, Application_Events &events_out);
    void loop();
    static lib::threads::return_type thread_entry(lib::threads::argument_type argument);
};