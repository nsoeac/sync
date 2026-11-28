#pragma once

#include "base.hpp"
#include "index_tracking.hpp"

namespace lib {

namespace mm {

namespace Inbound {

struct Message : Message_Info {
    std::vector<std::byte> payload;
    std::vector<bool> packet_statuses;
    uint64_t packet_count = 0;
    bool complete() const;
    size_t remaining() const;
};

struct State : detail::Module_Logger_Type {
    std::vector<Inbound::Message> messages;
    Index_Tracking<Message_ID, std::vector<Message_ID>> indices;
    Message_ID highest_index_encountered_plus_one = 0;
    void mark_seen(Message_ID message_index);
    bool message_index_not_encountered(Message_ID message_index) const;
    std::vector<Inbound::Message>::iterator get(const Packet_Header &header, std::span<const std::byte> payload);
private:
    static void put_packet(Inbound::Message &message, const Packet_Header &header, std::span<const std::byte> payload);
    Inbound::Message create_inbound(const Packet_Header &header);
};

}

}

}

template <>
struct std::formatter<lib::mm::Inbound::Message> {
    constexpr auto parse(auto &context) {
        return context.begin();
    }

    constexpr auto format(const lib::mm::Inbound::Message &message, auto &context) const {
        return std::format_to(context.out(), "{}", static_cast<const lib::mm::Message_Info &>(message));
    }
};