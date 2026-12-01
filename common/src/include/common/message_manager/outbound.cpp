#include "outbound.hpp"

namespace lib {

namespace mm {

namespace Outbound {

std::span<const std::byte> Burst::packet_span(Packet_Index packet_index) const {
    size_t start = packet_index * PAYLOAD_SIZE;
    bool is_last_packet = packet_index == (packet_count - 1);
    size_t end = is_last_packet ? payload.size() : (start + PAYLOAD_SIZE);
    size_t size = end - start;
    return std::span{ std::next(payload.begin(), start), size };
}

void State::handle(Message_ID message_index) {
    indices.handle(message_index);

    if (messages.erase(message_index)) {
        print_verbose("Removed outbound message index {} and associated message data", message_index);
    } else {
        print_warn("Removed outbound message index {} but no message data was found", message_index);
    }
}

Burst &State::create_burst(Message_Type type, std::span<const std::byte> payload) {
    if (payload.empty()) {
        throw std::runtime_error(std::format("Shouldn't create empty outbound message"));
    }

    Burst message;
    message.payload = std::vector<std::byte>(payload.begin(), payload.end());
    message.index = next_message_index++;
    message.type = type;
    message.packet_count = (payload.size() / PAYLOAD_SIZE) + ((payload.size() % PAYLOAD_SIZE) > 0);

    auto it = messages.set<Burst>(message.index, std::move(message));
    return (*it).second;
}

[[nodiscard]] std::pair<Packet_Index, bool> Stream::Storage::add_payload(std::span<const std::byte> buffer) {
    if (payloads.size() == payloads.capacity()) {
        throw std::runtime_error("Shouldn't add payload when full");
    }

    Payload &payload = *payloads.emplace_back();
    payload.resize(buffer.size());
    std::ranges::copy(buffer, payload.begin());
    Packet_Index packet_index = next_packet_index++;
    packet_indices.push_back(packet_index);
    bool can_add_another = payloads.size() != payloads.capacity();
    return std::forward_as_tuple(packet_index, can_add_another);
}

[[nodiscard]] Payload Stream::Storage::get_payload(Packet_Index packet_index) {
    auto packet_index_it = binary_find(packet_indices, packet_index);
    assert(packet_index_it != packet_indices.end());
    size_t array_index = std::distance(packet_indices.begin(), packet_index_it);
    return payloads[array_index];
}

[[nodiscard]] bool Stream::Storage::handle_payload_index(Packet_Index packet_index) {
    auto packet_index_it = binary_find(packet_indices, packet_index);
    // Assume we can get multiple acknowledgements for the same packet for now.
    if (packet_index_it != packet_indices.end()) {
        auto payload_it = payloads.begin() + std::distance(packet_indices.begin(), packet_index_it);
        assert(payload_it != payloads.end());
        packet_indices.erase(packet_index_it);
        payloads.erase(payload_it);
    }
    return payloads.size() != payloads.capacity();
}

std::pair<Message_ID, std::reference_wrapper<Stream>> State::create_stream() {
    Message_ID message_id = next_message_index++;
    auto it = messages.emplace<Stream>(message_id, message_id);
    Stream &stream = (*it).second;
    return std::forward_as_tuple(message_id, stream);
}

bool State::handled(Message_ID message_index) const {
    return indices.is_handled(message_index);
}

Stream::Stream(Message_ID message_id) : Message_Info{ message_id, Message_Type::Application_Stream } {
    not_full_event.signal();
}

[[nodiscard]] Packet_Index Stream::add_payload(std::span<const std::byte> buffer, bool finished) {
    lock lock{ mutex };

    if (!finished_) {
        print_debug("Adding payload");
    } else {
        throw std::runtime_error("Can't add more payloads when finished");
    }

    auto [packet_index, can_add_another] = storage.add_payload(buffer);
    if (!can_add_another) {
        not_full_event.reset();
    }

    if (finished) {
        finished_ = true;
        packet_count_ = packet_index + 1;
        print_debug("Outbound stream is finished with {} packets", packet_count_.value());
    } else {
        print_debug("Outbound stream is ongoing with {} packets so far", packet_index + 1);
    }

    return packet_index;
}

[[nodiscard]] Payload Stream::get_payload(Packet_Index packet_index) {
    lock lock{ mutex };

    return storage.get_payload(packet_index);
}

void Stream::mark_payload_received(Packet_Index packet_index) {
    lock lock{ mutex };

    print_debug("Marking packet index {} acknowledged", packet_index);

    // This is only used by Message_Manager, so it doesn't need to be synchronised.
    indices.handle(packet_index);

    print_debug("Removing packet index {} from outbound buffer", packet_index);

    if (storage.handle_payload_index(packet_index)) {
        not_full_event.signal();
    }
}

const lib::event &Stream::write_event() const {
    lock lock{ mutex };

    // This is only used by the consumer, so it doesn't need to be synchronised.
    return not_full_event;
}

std::optional<uint64_t> Stream::packet_count() const {
    lock lock{ mutex };

    return packet_count_;
}

}

}

}