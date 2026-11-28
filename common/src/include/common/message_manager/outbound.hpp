#pragma once

#include "base.hpp"
#include "index_tracking.hpp"

#include <common/synchronisation.hpp>
#include <common/variant_map.hpp>

namespace lib {

namespace mm {

namespace Outbound {

struct Burst : Message_Info {
    std::vector<std::byte> payload;
    uint64_t packet_count = 0;
    std::span<const std::byte> packet_span(Packet_Index packet_index) const;
};

struct Stream : Message_Info {
    using index_tracking_type = Index_Tracking<Packet_Index, inplace_vector<Packet_Index, STREAM_MAX_PACKET_COUNT>>;

    struct Storage {
        // Returns true if there's space for another.
        [[nodiscard]] std::pair<Packet_Index, bool> add_payload(std::span<const std::byte> buffer);
        // Returns true if there's space for a payload afterwards.
        [[nodiscard]] bool handle_payload_index(Packet_Index packet_index);
        [[nodiscard]] payload_type get_payload(Packet_Index packet_index);
    private:
        Packet_Index next_packet_index = 0;
        inplace_vector<Packet_Index, STREAM_MAX_PACKET_COUNT> packet_indices;
        inplace_vector<inplace_vector<std::byte, PAYLOAD_SIZE>, STREAM_MAX_PACKET_COUNT> payloads;
    };

    Stream(Message_ID message_id);
    [[nodiscard]] Packet_Index add_payload(std::span<const std::byte> buffer, bool finished);
    [[nodiscard]] payload_type get_payload(Packet_Index packet_index);
    void mark_payload_received(Packet_Index packet_index);
    const lib::event &write_event() const;
    std::optional<uint64_t> packet_count() const;
private:
    bool finished = false;
    Storage storage;
    index_tracking_type indices;
    lib::mutex mutex;
    lib::event not_full_event;
    std::optional<uint64_t> packet_count_;
};

struct State : detail::Module_Logger_Type {
    variant_map<Message_ID, Burst, Stream> messages;
    Message_ID next_message_index = 0;
    Burst &create_burst(Message_Type type, std::span<const std::byte> payload);
    std::pair<Message_ID, std::reference_wrapper<Stream>> create_stream(); // Has to be application data.
    bool handled(Message_ID message_index) const;
    void handle(Message_ID message_index);

    template <typename T>
    T &get(Message_ID message_index) { return messages.get<T>(message_index); }
private:
    Index_Tracking<Message_ID, std::vector<Message_ID>> indices;
};

}

}

}

template <>
struct std::formatter<lib::mm::Outbound::Burst> {
    constexpr auto parse(auto &context) {
        return context.begin();
    }

    constexpr auto format(const lib::mm::Outbound::Burst &message, auto &context) const {
        return std::format_to(context.out(), "{}", static_cast<const lib::mm::Message_Info &>(message));
    }
};