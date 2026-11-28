#pragma once

#include <common/base.hpp>
#include <common/networking.hpp>
#include <common/queue.hpp>

struct Connection_ID {
    const size_t id;
    Connection_ID(size_t id) : id{ id } {}
    bool operator==(const Connection_ID &) const = default;
};

struct Connection_Ready {
    struct Connection_Manager &manager;
    Connection_ID id;
    lib::socket socket;
    Connection_Ready(struct Connection_Manager &manager, Connection_ID id, lib::socket &&socket);
};

struct Connection_Data {
    Connection_ID id;
    std::vector<std::byte> buffer;
    Connection_Data(Connection_ID id, std::vector<std::byte> &&buffer);
};

struct Disconnected_Internal {
    Connection_ID id;
    lib::socket socket;
    Disconnected_Internal(Connection_ID id, lib::socket &&socket);
};

struct Disconnected : Connection_ID {};

namespace Stream {

struct Descriptor {
    const Connection_ID connection_id;
    const lib::mm::Message_ID message_id;
    Descriptor(Connection_ID connection_id, lib::mm::Message_ID message_id) :
        connection_id{ connection_id },
        message_id{ message_id } {}
    std::strong_ordering operator<=>(const Descriptor &other) const {
        if (connection_id.id < other.connection_id.id) {
            return std::strong_ordering::less;
        } else if (connection_id.id == other.connection_id.id) {
            return message_id <=> other.message_id;
        } else {
            return std::strong_ordering::greater;
        }
    }
};

struct Completed : Descriptor {
    using Descriptor::Descriptor;
};

struct Cancelled : Descriptor {
    using Descriptor::Descriptor;
};

// This is exclusively sent by producers/consumers of streams to the Message_Manager object.
struct Updated : Descriptor {
    const uint64_t packet_count;
    const lib::mm::Packet_Index packet_index;
    Updated(Connection_ID connection_id, lib::mm::Message_ID message_id, uint64_t packet_count, lib::mm::Packet_Index packet_index) :
        Descriptor{ connection_id, message_id },
        packet_count{ packet_count },
        packet_index{ packet_index } {}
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