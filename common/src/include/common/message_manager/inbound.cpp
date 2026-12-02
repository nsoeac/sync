#include "inbound.hpp"

#include <common/message_manager/message_manager.hpp>

namespace lib {

namespace mm {

namespace Inbound {

[[nodiscard]] bool Stream_Storage::receive(Packet_Index index, std::span<const std::byte> &payload) {
    auto index_it = binary_find(indices, index);

    if (index_it != indices.end() && *index_it == index) {
        print_warn("Duplicate packet index {} received", index);
        return false;
    }

    insert(index_it, index, payload);
    bool result = indices.front() == next_consumer_packet_index;
    if (result) {
        print_debug("Next packet index {} is available", next_consumer_packet_index);
    } else {
        print_warn("Next packet index {} is NOT available; front is {}", next_consumer_packet_index, indices.front());
    }
    print_info("Just added index {}", index);
    return result;
}

[[nodiscard]] std::tuple<Payload, Packet_Index, bool> Stream_Storage::consume() {
    assert(indices.front() == next_consumer_packet_index);
    Packet_Index index = next_consumer_packet_index++;
    print_debug("Taking front which has index {}", indices.front());
    Payload payload = take_front();
    bool result = indices.empty() ? false : indices.front() == next_consumer_packet_index;
    if (result) {
        print_debug("Now front is {} which is the next consumer packet index", indices.front());
    } else if (!indices.empty()) {
        print_warn("Now front is {} which is NOT the next consumer packet index {}", indices.front(), next_consumer_packet_index);
    } else {
        print_warn("Now empty but next consumer packet index is {}", next_consumer_packet_index);
    }
    return std::make_tuple(payload, index, result);
}

void Stream_Storage::insert(inplace_vector<Packet_Index, STREAM_MAX_PACKET_COUNT>::iterator index_it, Packet_Index index, std::span<const std::byte> &payload) {
    auto payload_it = payloads.begin() + std::distance(indices.begin(), index_it);
    Payload buffer;
    buffer.assign_range(payload);
    indices.insert(index_it, index);
    payloads.insert(payload_it, buffer);
}

[[nodiscard]] Payload Stream_Storage::take_front() {
    print_debug("Size of indices and payloads before taking front: {} and {}", indices.size(), payloads.size());
    Payload payload = payloads.front();
    indices.erase(indices.begin());
    payloads.erase(payloads.begin());
    print_debug("Size of indices and payloads after taking front: {} and {}", indices.size(), payloads.size());
    return payload;
}

Stream::Stream(Message_Manager &manager, Message_ID message_id) :
    Message_Info{ message_id, Message_Type::Application_Stream },
    manager{ manager } {}

[[nodiscard]] Packet_Index Stream::highest_packet_index() const {
    lock lock{ mutex };

    if (!indices.handled.empty()) {
        return indices.handled.back();
    } else {
        return indices.lowest_unhandled - 1;
    }
}

[[nodiscard]] Payload Stream::get_payload() {
    lock lock{ mutex };

    auto [payload, packet_index, next_is_available] = storage.consume();
    if (!next_is_available) {
        print_warn("Resetting read event");
        read_event.reset();
    }

    auto event = ::Stream::Consumed{ manager.id(), index, packet_index };
    manager.events_in.push(event);

    return payload;
}

void Stream::receive(Packet_Index packet_index, std::span<const std::byte> payload, uint64_t new_packet_count) {
    lock lock{ mutex };

    if (new_packet_count != 0) {
        assert(packet_count.has_value() ? packet_count.value() == new_packet_count : true);
        packet_count = new_packet_count;
    }

    if (packet_count.has_value()) {
        if (packet_index >= packet_count.value()) {
            throw std::runtime_error("Invalid packet index");
        }
    }

    indices.handle(packet_index);

    if (storage.receive(packet_index, payload)) {
        read_event.signal();
    }
}

[[nodiscard]] bool Stream::finished() const {
    lock lock{ mutex };

    return packet_count.has_value() && packet_count.value() == indices.lowest_unhandled && storage.indices.empty();
}

bool Burst::complete() const {
    return std::ranges::all_of(packet_statuses, std::identity());
}

size_t Burst::remaining() const {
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

    return !messages.contains(message_index);
}

Burst State::create_inbound(const Packet_Header &header) {
    if (header.packet_count == 0) {
        throw std::runtime_error("Expected non-zero packet count");
    }

    Burst message;
    static_cast<Message_Info &>(message) = header.message;
    message.packet_count = header.packet_count;
    message.payload.resize(header.packet_count * PAYLOAD_SIZE);
    message.packet_statuses.resize(header.packet_count);
    print_verbose("Inbound message: {} ({} bytes)", message, message.payload.size());
    return message;
}

void State::put_packet(Burst &message, const Packet_Header &header, std::span<const std::byte> payload) {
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

std::pair<Messages::iterator_option, bool> State::get(Message_Manager &manager, const Packet_Header &header, std::span<const std::byte> payload) {
    if (indices.is_handled(header.message.index)) {
        print_warn("Inbound message ID {} is already handled", header.message.index);
        return std::forward_as_tuple(std::nullopt, false);
    }

    auto it_opt = messages.find(header.message.index);
    if (it_opt.has_value()) {
        auto handlers = overloads{
            [&](Stream &stream) {
                stream.receive(header.packet_index, payload, header.packet_count);
            },
            [&](Burst &burst) {
                put_packet(burst, header, payload);
                print_verbose("Inbound Burst: {} ({} bytes)", burst, burst.payload.size());
            }
        };
        Messages::iterator &iterator = it_opt.value();
        std::visit([&](auto &iterator) { handlers(iterator->second); }, iterator);
        return std::forward_as_tuple(it_opt, false);
    } else {
        switch (header.message.type) {
        case Message_Type::Application_Stream: {
            print_warn("Emplacing inbound message ID {} for an Application Stream message", header.message.index);
            auto it = messages.emplace<Stream>(header.message.index, manager, header.message.index);
            Stream &stream = it->second;
            stream.receive(header.packet_index, payload, header.packet_count);
            return std::forward_as_tuple(it, true);
        }
        case Message_Type::Application_Data:
        case Message_Type::Acknowledgement:
        case Message_Type::Request_Missing_Packets: {
            auto it = messages.emplace<Burst>(header.message.index);
            Burst &burst = it->second;
            static_cast<Message_Info &>(burst) = header.message;
            burst.packet_count = header.packet_count;
            burst.payload.resize(header.packet_count * PAYLOAD_SIZE);
            burst.packet_statuses.resize(header.packet_count);
            put_packet(burst, header, payload);
            print_verbose("Inbound Burst: {} ({} bytes)", burst, burst.payload.size());
            return std::forward_as_tuple(it, true);
        }
        default: {
            throw std::runtime_error("Invalid message type");
        }
        }
    }
}

}

}

}