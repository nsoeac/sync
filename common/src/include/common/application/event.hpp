#pragma once

#include <common/application/base.hpp>
#include <common/networking.hpp>
#include <common/queue.hpp>

struct Connection_ID {
    const size_t id;
    Connection_ID(size_t id);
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

struct Directory_Deserialised {
    std::string path;
    std::vector<Directory_Entry> entries; // This could be avoided if the deserialiser itself was moved.
    Directory_Deserialised(std::string &&path, std::vector<Directory_Entry> &&entries) :
        path{ std::move(path) },
        entries{ std::move(entries) } {}
};

namespace Stream {

struct Inbound {
    lib::mm::Message_Manager &manager;
    lib::mm::Inbound::Stream &message;
    Inbound(lib::mm::Message_Manager &manager, lib::mm::Inbound::Stream &message);
};

struct Descriptor {
    const Connection_ID connection_id;
    const lib::mm::Message_ID message_id;
    Descriptor(Connection_ID connection_id, lib::mm::Message_ID message_id);
    Descriptor(const Inbound& inbound);
    std::strong_ordering operator<=>(const Descriptor &other) const;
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
    Updated(Connection_ID connection_id, lib::mm::Message_ID message_id, uint64_t packet_count, lib::mm::Packet_Index packet_index);
};

}

using Application_Event = std::variant<Connection_Ready, Connection_Data, Disconnected, Stream::Completed, Stream::Cancelled, Stream::Inbound, Directory_Deserialised>;

#if defined(_MSC_VER)
using Application_Events = MPSC_Atomic_Queue<Application_Event, 256>;
#else
using Application_Events = Signal_Queue<Application_Event, 256>;
#endif

struct Connection_Settings_Changed {
    bool can_connect_automatically;
    Connection_Settings_Changed(bool can_connect_automatically);
};

using Connection_Manager_Events = std::variant<Connection_Settings_Changed, Disconnected_Internal>;