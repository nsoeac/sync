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

struct Stream : Message_Info {
    struct Storage {
        // Returns if this payload was the next packet index.
        [[nodiscard]] bool add_payload(std::span<const std::byte> buffer, Packet_Index packet_index);
        // The bool is true if the next payload is the next packet index.
        [[nodiscard]] std::pair<payload_type, bool> get_payload();
        [[nodiscard]] Packet_Index highest_packet_index() const;
        void set_highest_packet_index(Packet_Index index);
        // Up to the highest packet index only.
        [[nodiscard]] stream_indices_type get_missing_packet_indices() const;
    private:
        Packet_Index next_packet_index_for_consumer = 0;
        Packet_Index highest_packet_index_ = 0;
        stream_indices_type packet_indices;
        inplace_vector<inplace_vector<std::byte, PAYLOAD_SIZE>, STREAM_MAX_PACKET_COUNT> payloads;
    };

    void add_payload(std::span<const std::byte> buffer, Packet_Index packet_index);
    [[nodiscard]] payload_type get_payload(); // Always gets the next packet index.
    [[nodiscard]] bool finished() const;
    [[nodiscard]] std::optional<uint64_t> packet_count() const;
    [[nodiscard]] Packet_Index highest_packet_index() const;
    void add_packet_count(uint64_t packet_count);
    Stream(Message_ID message_id);
    const event &read_event() const;
    mutex mutex;
    stream_index_tracking indices;
private:
    std::optional<uint64_t> packet_count_;
    bool finished_ = false;
    event next_payload_available_event;
    // The packet indices we have payloads for used to request missing packets.
    Storage storage;
};

using messages_type = variant_map<Message_ID, Burst, Stream>;

struct State : detail::Module_Logger_Type {
    messages_type messages;
    Index_Tracking<std::vector<Message_ID>> indices;
    Message_ID highest_index_encountered_plus_one = 0;
    void mark_seen(Message_ID message_index);
    bool message_index_not_encountered(Message_ID message_index) const;
    // An iterator option which is valueless if the message is handled, and a bool that's true if this is the first payload for the message.
    std::pair<messages_type::iterator_option, bool> get(const Packet_Header &header, std::span<const std::byte> payload);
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