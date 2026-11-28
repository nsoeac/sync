#pragma once

#include <common/base.hpp>
#include <common/networking.hpp>
#include <common/queue.hpp>

struct Connection_Ready {
    struct Connection_Manager &manager;
    size_t connection_identifier;
    lib::socket socket;
    Connection_Ready(struct Connection_Manager &manager, size_t connection_identifier, lib::socket &&socket);
};

struct Connection_Data {
    size_t connection_identifier;
    std::vector<std::byte> buffer;
    Connection_Data(size_t connection_identifier, std::vector<std::byte> &&buffer);
};

struct Disconnected_Internal {
    size_t connection_identifier;
    lib::socket socket;
    Disconnected_Internal(size_t connection_identifier, lib::socket &&socket);
};

struct Disconnected {
    size_t connection_identifier;
    Disconnected(size_t connection_identifier);
};

namespace Stream {

struct Descriptor {
    const size_t connection_id;
    const lib::mm::Message_ID message_id;
    Descriptor(size_t connection_id, lib::mm::Message_ID message_id) :
        connection_id{ connection_id },
        message_id{ message_id } {}
};

struct Completed : Descriptor {
    Completed(size_t connection_id, lib::mm::Message_ID message_id) : Descriptor{ connection_id, message_id } {}
};

struct Cancelled : Descriptor {
    Cancelled(size_t connection_id, lib::mm::Message_ID message_id) : Descriptor{ connection_id, message_id } {}
};

// This is exclusively sent by producers/consumers of streams to the Message_Manager object.
struct Updated : Descriptor {
    Updated(size_t connection_id, lib::mm::Message_ID message_id) : Descriptor{ connection_id, message_id } {}
};

}

using Application_Event = std::variant<Connection_Ready, Connection_Data, Disconnected, Stream::Completed, Stream::Cancelled>;

#if defined(_MSC_VER)
using Application_Events = Atomic_Queue<Application_Event, 256>;
#else
using Application_Events = Signal_Queue<Application_Event, 256>;
#endif

struct Connection_Settings_Changed {
    bool can_connect_automatically;
    Connection_Settings_Changed(bool can_connect_automatically);
};

using Connection_Manager_Events = std::variant<Connection_Settings_Changed, Disconnected_Internal>;