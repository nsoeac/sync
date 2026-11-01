#include "message_manager.hpp"

namespace lib {

namespace mm {

Packet_Writer::Packet_Writer(std::span<std::byte> buffer) : Writer(buffer) {}

std::span<const std::byte> Outbound_Message::packet_span(uint64_t packet_index) const {
    size_t start = packet_index * PAYLOAD_SIZE;
    bool is_last_packet = packet_index == (packet_count - 1);
    size_t end = is_last_packet ? payload.size() : (start + PAYLOAD_SIZE);
    size_t size = end - start;
    return std::span{ std::next(payload.begin(), start), size };
}

bool Inbound_State::message_index_not_encountered(uint64_t message_index) const {
    return !indices.is_handled(message_index) && std::ranges::none_of(messages, [message_index](auto &message) { return message_index == message.info.index; });
}

bool Inbound_Message::complete() const {
    return std::ranges::all_of(packet_statuses, std::identity());
}

size_t Inbound_Message::remaining() const {
    return packet_count - std::ranges::count(packet_statuses, true);
}

void Index_Tracking::reset() {
    lowest_unhandled = 0;
    handled.clear();
}

bool Index_Tracking::is_handled(uint64_t index) const {
    if (index < lowest_unhandled) {
        return true;
    }

    if (std::ranges::find(handled, index) != handled.end()) {
        return true;
    }

    return false;
}

void Index_Tracking::handle(uint64_t index) {
    if (is_handled(index)) {
        return;
    }

    if (index == lowest_unhandled) {
        lowest_unhandled++;
    } else {
        auto insert_it = std::ranges::lower_bound(handled, index);
        if (insert_it != handled.end()) {
            assert(*insert_it != index); // Duplicates `is_handled` check above.
        }
        handled.insert(insert_it, index);
    }

    auto it = std::ranges::find_if(handled, [this](auto index) {
        if (index == lowest_unhandled) {
            lowest_unhandled++;
            return true;
        } else {
            return false;
        }
    });

    auto right_subrange = std::ranges::rotate(handled, it);
    handled.resize(std::distance(handled.begin(), right_subrange.begin()));
}

void Inbound_State::reset() {
    messages.clear();
    indices.reset();
    highest_index_encountered_plus_one = 0;
}

void Inbound_State::mark_seen(uint64_t index) {
    if (index >= highest_index_encountered_plus_one) {
        highest_index_encountered_plus_one = index + 1;
    }
}

void Outbound_State::reset() {
    messages.clear();
    indices.reset();
    next_message_index = 0;
}

}

}