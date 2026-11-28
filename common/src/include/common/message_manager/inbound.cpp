#include "inbound.hpp"

namespace lib {

namespace mm {

namespace Inbound {

bool Message::complete() const {
    return std::ranges::all_of(packet_statuses, std::identity());
}

size_t Message::remaining() const {
    return packet_count - std::ranges::count(packet_statuses, true);
}

void State::mark_seen(Message_ID message_index) {
    if (message_index >= highest_index_encountered_plus_one) {
        highest_index_encountered_plus_one = message_index + 1;
    }
}

bool State::message_index_not_encountered(Message_ID message_index) const {
    if (indices.is_handled(message_index)) {
        return false;
    }

    return !std::ranges::binary_search(messages, message_index, {}, &Message::index);
}

Message State::create_inbound(const Packet_Header &header) {
    if (header.packet_count == 0) {
        throw std::runtime_error("Expected non-zero packet count");
    }

    Message message;
    static_cast<Message_Info &>(message) = header.message;
    message.packet_count = header.packet_count;
    message.payload.resize(header.packet_count * PAYLOAD_SIZE);
    message.packet_statuses.resize(header.packet_count);
    print_verbose("Inbound message: {} ({} bytes)", message, message.payload.size());
    return message;
}

void State::put_packet(Message &message, const Packet_Header &header, std::span<const std::byte> payload) {
    if (header.packet_index >= message.packet_count) {
        throw std::runtime_error(std::format("Message::put_packet: Packet index {} is greater or equal to packet count {}", header.packet_index, message.packet_count));
    }

    if (!message.packet_statuses[header.packet_index]) {
        message.packet_statuses[header.packet_index] = true;
    } else {
        return;
    }

    bool is_last_packet = header.packet_index == (message.packet_count - 1);
    size_t write_start = header.packet_index * PAYLOAD_SIZE;
    size_t write_end = is_last_packet ? (write_start + payload.size()) : (write_start + PAYLOAD_SIZE);
    if (is_last_packet) {
        print_verbose("Got last packet for {}; size is {}", message, write_end);
        message.payload.resize(write_end);
    }

    std::ranges::copy(payload, message.payload.begin() + write_start);
}

std::vector<Message>::iterator State::get(const Packet_Header &header, std::span<const std::byte> payload) {
    if (indices.is_handled(header.message.index)) {
        return messages.end();
    }

    auto it = binary_find(messages, header.message.index, &Message::index);

    if (it == messages.end()) {
        if (header.packet_count == 0) {
            throw std::runtime_error("Expected non-zero packet count");
        }

        Message message = create_inbound(header);
        it = std::ranges::lower_bound(messages, header.message.index, {}, &Message::index);
        it = messages.insert(it, std::move(message));
    }

    Message &message = *it;
    put_packet(message, header, payload);
    return it;
}

}

}

}