#pragma once

#include "index_tracking.hpp"

#include <common/synchronisation.hpp>
#include <common/variant_map.hpp>

namespace lib {

namespace mm {

namespace Inbound {

struct Burst : Message_Info {
    std::vector<std::byte> payload;
    std::vector<bool> packet_statuses;
    uint64_t packet_count = 0;
    bool complete() const;
    size_t remaining() const;
};

struct Stream_Storage {
    // Use when a packet is received for an inbound stream.
    // Returns true if the packet index is the next consumer packet index.
    [[nodiscard]] bool receive(Packet_Index index, std::span<const std::byte> &payload);
    // The bool is true if te next packet is available.
    [[nodiscard]] std::tuple<Payload, Packet_Index, bool> consume();
    void insert(inplace_vector<Packet_Index, STREAM_MAX_PACKET_COUNT>::iterator index_it, Packet_Index index, std::span<const std::byte> &payload);
    [[nodiscard]] Payload take_front();
    size_t next_consumer_packet_index = 0;
    inplace_vector<Packet_Index, STREAM_MAX_PACKET_COUNT> indices;
    inplace_vector<Payload, STREAM_MAX_PACKET_COUNT> payloads;
};

struct Stream : Message_Info {
    void receive(Packet_Index index, std::span<const std::byte> payload, uint64_t packet_count);
    [[nodiscard]] Payload get_payload(); // Always gets the next packet index.
    [[nodiscard]] bool finished() const;
    [[nodiscard]] Packet_Index highest_packet_index() const;
    Stream(Message_Manager &manager, Message_ID message_id);
    Stream_Index_Tracking indices;
    std::optional<uint64_t> packet_count;
    event read_event;
private:
    Message_Manager &manager;
    mutex mutex;
    Stream_Storage storage;
};

using Messages = variant_map<Message_ID, Burst, Stream>;

struct State : Logger<"Inbound State", Log_Level::Verbose> {
    Messages messages;
    Index_Tracking<std::vector<Message_ID>> indices;
    Message_ID highest_index_encountered_plus_one = 0;
    void mark_seen(Message_ID message_index);
    bool message_index_not_encountered(Message_ID message_index) const;
    // An iterator option which is valueless if the message is handled, and a bool that's true if this is the first payload for the message.
    std::pair<Messages::iterator_option, bool> get(Message_Manager &manager, const Packet_Header &header, std::span<const std::byte> payload); // TODO: Remove the manager arg.
private:
    static void put_packet(Burst &message, const Packet_Header &header, std::span<const std::byte> payload);
    Burst create_inbound(const Packet_Header &header);
};

}

}

}

template <>
struct std::formatter<lib::mm::Inbound::Burst> {
    constexpr auto parse(auto &context) {
        return context.begin();
    }

    constexpr auto format(const lib::mm::Inbound::Burst &message, auto &context) const {
        return std::format_to(context.out(), "{}", static_cast<const lib::mm::Message_Info &>(message));
    }
};