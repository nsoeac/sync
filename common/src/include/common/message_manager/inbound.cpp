#include "inbound.hpp"

namespace lib {

namespace mm {

namespace Inbound {

void Stream::add_packet_count(uint64_t packet_count) {
    lock lock{ mutex };

    if (packet_count == 0) {
        throw std::invalid_argument("Invalid packet count of zero");
    }

    storage.set_highest_packet_index(packet_count - 1);
    packet_count_ = packet_count;
    finished_ = indices.lowest_unhandled == packet_count_;
}

Stream::Stream(Message_ID message_id) : Message_Info{ message_id, Message_Type::Application_Stream } {}

[[nodiscard]] std::optional<uint64_t> Stream::packet_count() const {
    lock lock{ mutex };
    return packet_count_;
}

[[nodiscard]] bool Stream::Storage::add_payload(std::span<const std::byte> buffer, Packet_Index packet_index) {
    if (payloads.size() == payloads.capacity()) {
        throw std::runtime_error("Shouldn't add payload when full");
    }

    highest_packet_index_ = std::max(packet_index, highest_packet_index_);

    auto packet_index_insert_it = binary_find(packet_indices, packet_index);
    packet_indices.insert(packet_index_insert_it, packet_index);
    auto payload_insert_it = payloads.begin() + std::distance(packet_indices.begin(), packet_index_insert_it);
    payload_type &payload = *payloads.emplace(payload_insert_it);
    payload.resize(buffer.size());
    std::ranges::copy(buffer, payload.begin());
    return packet_index == next_packet_index_for_consumer;
}

[[nodiscard]] std::pair<payload_type, bool> Stream::Storage::get_payload() {
    auto packet_index_it = binary_find(packet_indices, next_packet_index_for_consumer++);
    assert(packet_index_it != packet_indices.end());

    auto payload_it = payloads.begin() + std::distance(packet_indices.begin(), packet_index_it);
    assert(payload_it != payloads.end());

    payload_type payload = *payload_it;

    packet_indices.erase(packet_index_it);
    payloads.erase(payload_it);

    bool next_is_available = binary_find(packet_indices, next_packet_index_for_consumer) != packet_indices.end();
    return std::forward_as_tuple(payload, next_is_available);
}

[[nodiscard]] stream_indices_type Stream::Storage::get_missing_packet_indices() const {
    throw std::runtime_error("TODO");
}

[[nodiscard]] const event &Stream::read_event() const {
    return next_payload_available_event;
}

[[nodiscard]] Packet_Index Stream::highest_packet_index() const {
    lock lock{ mutex };
    return storage.highest_packet_index();
}

[[nodiscard]] Packet_Index Stream::Storage::highest_packet_index() const {
    return highest_packet_index_;
}

void Stream::Storage::set_highest_packet_index(Packet_Index packet_index) {
    highest_packet_index_ = packet_index;
}

[[nodiscard]] payload_type Stream::get_payload() {
    lock lock{ mutex };
    auto [payload, next_is_available] = storage.get_payload();
    if (!next_is_available) {
        next_payload_available_event.reset();
    }
    return payload;
}

void Stream::add_payload(std::span<const std::byte> buffer, Packet_Index packet_index) {
    lock lock{ mutex };

    if (packet_count_.has_value()) {
        if (packet_index >= packet_count_.value()) {
            throw std::runtime_error("Invalid state");
        }
    }

    indices.handle(packet_index);

    if (storage.add_payload(buffer, packet_index)) {
        next_payload_available_event.signal();
    }

    finished_ = indices.lowest_unhandled == packet_count_;
}

[[nodiscard]] bool Stream::finished() const {
    return finished_;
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

std::pair<Messages::iterator_option, bool> State::get(const Packet_Header &header, std::span<const std::byte> payload) {
    if (indices.is_handled(header.message.index)) {
        print_warn("Inbound message ID {} is already handled", header.message.index);
        return std::forward_as_tuple(std::nullopt, false);
    }

    auto it_opt = messages.find(header.message.index);
    if (it_opt.has_value()) {
        auto handlers = overloads{
            [&](Stream &stream) {
                stream.add_payload(payload, header.packet_index);
                if (header.packet_count != 0) {
                    stream.add_packet_count(header.packet_count);
                }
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
            auto it = messages.emplace<Stream>(header.message.index, header.message.index);
            Stream &stream = it->second;
            stream.add_payload(payload, header.packet_index);
            if (header.packet_count != 0) {
                stream.add_packet_count(header.packet_count);
            }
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