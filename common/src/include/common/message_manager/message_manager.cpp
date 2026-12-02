#include "message_manager.hpp"

#include <common/stream.hpp>

namespace lib {

namespace mm {

msg::Buffer::Buffer(std::vector<std::byte> &&buffer) : buffer{ std::move(buffer) } {}

Outbound_Handle::Outbound_Handle(struct Message_Manager &manager, Outbound::Stream &message) :
    manager{ manager },
    message{ message } {}

void Outbound_Handle::add_payload(std::span<const std::byte> buffer, bool finished) {
    Packet_Index packet_index = message.add_payload(buffer, finished);
    manager.events_in.push(Stream::Updated{ manager.id(), message.index, message.packet_count().value_or(0), packet_index });
}

Connection_ID Message_Manager::id() const {
    return id_;
}

Outbound_Handle &Message_Manager::create_outbound_handle() {
    lock lock{ mutex };

    // TODO: This is for producers only for now.
    std::pair<Message_ID, Outbound::Stream &> create_result = outbound.create_stream();
    auto emplace_result = handles.try_emplace(create_result.first, Outbound_Handle{ *this, create_result.second });

    if (!emplace_result.second) {
        throw std::runtime_error("Failed to emplace stream");
    }

    auto &it = *emplace_result.first;
    Outbound_Handle &handle = it.second;
    return handle;
}

Message_Manager::Message_Manager(Connection_ID id, Application_Events &application_events) :
    application_events{ application_events },
    id_{ id } {
    print_debug("Starting");
    thread = jthread{ &Message_Manager::thread_entry, this, "Msg Mgr" };
}

void Message_Manager::send() {
    packets_out.push(send_buffer);
    send_buffer.clear();
}

void Message_Manager::send_burst(std::span<const std::byte> payload) {
    print_verbose("Sending {}-byte payload", payload.size());

    Outbound::Burst &message = outbound.create_burst(Message_Type::Application_Data, payload);
    for (Packet_Index i = 0; i < message.packet_count; i++) {
        send_existing_packet(message, i);
    }
}

void Message_Manager::handle_inbound(std::span<const std::byte> payload) {
    reader reader(payload);
    Packet_Header header;
    reader.read(&header);

    print_verbose("Received {} bytes: {}", payload.size(), header);

    inbound.mark_seen(header.message.index);

    using enum Message_Type;
    switch (header.message.type) {
    case Application_Stream:
        handle_application_stream(header, reader.remaining_span());
        break;
    case Application_Data:
        handle_application_data(header, reader.remaining_span());
        break;
    case Request_Missing_Packets:
        handle_missing_packets_request(reader.remaining_span());
        inbound.indices.handle(header.message.index);
        break;
    case Acknowledgement:
        handle_acknowledgement(reader.remaining_span());
        inbound.indices.handle(header.message.index);
        break;
    case Acknowledgement_Stream:
        handle_stream_acknowledgement(reader.remaining_span());
        inbound.indices.handle(header.message.index);
        break;
    default:
        throw std::runtime_error(std::format("Unidentified message type {}", header.message.type));
    }
}

void Message_Manager::handle_stream_acknowledgement(std::span<const std::byte> payload) {
    reader reader{ payload };
    Message_ID message_id = reader.get<Message_ID>();
    uint64_t packet_index = reader.get<uint64_t>();

    auto opt = outbound.messages.find(message_id);
    if (opt.has_value()) {
        print_info("Handling acknowledgement for stream packet {} for message ID {}", packet_index, message_id);
    } else {
        print_warn("Received acknowledgement for stream packet {} for message ID {} but message was not found", packet_index, message_id);
        return;
    }

    Outbound::Stream &message = outbound.messages.unwrap_iterator<Outbound::Stream>(opt.value());
    message.mark_payload_received(packet_index);
}

std::span<std::byte> Message_Manager::get_payload_buffer() {
    return std::span{ send_buffer.begin() + sizeof(Packet_Header), send_buffer.begin() + send_buffer.capacity() };
}

void Message_Manager::write_single_shot_packet_header(Message_Type message_type) {
    assert(send_buffer.empty());
    Packet_Header header;
    header.message.index = outbound.next_message_index++;
    header.message.type = message_type;
    header.packet_index = 0;
    header.packet_count = 1;
    write_value(send_buffer, header);
}

void Message_Manager::request_completely_missing_messages(Writer &writer) {
    auto message_completely_missing = [&](Message_ID message_index) {
        return inbound.message_index_not_encountered(message_index);
    };

    auto request_completely_missing_message = [&](Message_ID message_index) {
        // Message index and packet index count (-1).
        static constexpr size_t SIZE_REQUIRED = sizeof(Message_ID) + sizeof(uint64_t);
        writer.make_space(SIZE_REQUIRED);
        writer.write(message_index);
        writer.write(static_cast<uint64_t>(-1));
        print_debug("Requesting entirety of message index {}", message_index);
    };

    auto completely_missing_messages
        = std::ranges::iota_view(inbound.indices.lowest_unhandled, inbound.highest_index_encountered_plus_one)
        | std::views::filter(message_completely_missing);

    std::ranges::for_each(completely_missing_messages, request_completely_missing_message);
}

void Message_Manager::request_partially_missing_burst(Writer &writer, Inbound::Burst &message) {
    static constexpr size_t SIZE_REQUIRED = sizeof(Message_ID) + sizeof(uint64_t) + sizeof(Packet_Index); // Message index and packet index count of at least 1 and packet indices.
    uint64_t indices_remaining = std::ranges::count(message.packet_statuses, false);
    uint64_t indices_remaining_this_packet = 0;
    auto missing_packet_indices = std::ranges::iota_view(0llu, message.packet_count) | std::views::filter([&message](Packet_Index packet_index) { return !message.packet_statuses[packet_index]; });
    for (Packet_Index packet_index : missing_packet_indices) {
        print_debug("Requesting packet {} from message {}", packet_index, message.index);
        if (indices_remaining_this_packet == 0) {
            writer.make_space(SIZE_REQUIRED);
            writer.write(message.index);
            indices_remaining_this_packet = std::min(indices_remaining, (writer.remaining() - sizeof(uint64_t)) / sizeof(Packet_Index));
            writer.write(indices_remaining_this_packet);
        }

        writer.write(packet_index);
        indices_remaining_this_packet--;
        indices_remaining--;
    }
}

// Write message ID then...
// - If packet count is available, write packet count followed by missing packet index count in message followed by that many missing packet indices.
// - Otherwise, write a 0 followed by the highest encountered packet index and the missing packet index count in the message followed by that many missing packet indices.
// Each set should contain at least one packet index.
void Message_Manager::request_partially_missing_stream(Writer &writer, Inbound::Stream &message) {
    stream_indices_type missing_indices;
    size_t end_index;

    auto set_missing_indices = [&]() {
        std::ranges::set_difference(
            std::views::iota(message.indices.lowest_unhandled, end_index),
            message.indices.handled,
            std::back_inserter(missing_indices));
    };

    auto compute_and_put_indices = [&](size_t start) -> size_t {
        const size_t remaining_indices = missing_indices.size() - start;
        const size_t max_writable = (writer.remaining() - sizeof(uint64_t) /* count */) / sizeof(Packet_Index);
        const size_t count = std::min(remaining_indices, max_writable);
        assert(count > 0);

        writer.write(count);
        std::span<const Packet_Index> indices{ missing_indices.begin() + start, count };
        std::ranges::for_each(indices, [&](Packet_Index packet_index) { writer.write(packet_index); });
        return count;
    };

    size_t indices_written = 0;
    if (message.packet_count.has_value()) {
        static constexpr size_t SIZE_REQUIRED = sizeof(Message_ID) + sizeof(uint64_t) + sizeof(uint64_t) + sizeof(Packet_Index);

        end_index = message.packet_count.value();
        set_missing_indices();

        while (indices_written < missing_indices.size()) {
            writer.make_space(SIZE_REQUIRED);

            writer.write(message.index);
            writer.write(message.packet_count.value());
            indices_written += compute_and_put_indices(indices_written);
        }
    } else {
        static constexpr size_t SIZE_REQUIRED = sizeof(Message_ID) + sizeof(uint64_t) + sizeof(uint64_t) + sizeof(uint64_t) + sizeof(Packet_Index);

        end_index = message.indices.handled.empty() ? message.indices.lowest_unhandled : message.indices.handled.back() + 1;
        set_missing_indices();

        size_t highest_packet_index = message.highest_packet_index();

        while (indices_written < missing_indices.size()) {
            writer.make_space(SIZE_REQUIRED);

            writer.write(message.index);
            writer.write(0llu);
            writer.write(highest_packet_index);
            indices_written += compute_and_put_indices(indices_written);
        }
    }
}

void Message_Manager::request_missing_packets() {
    Writer writer{ *this, Message_Type::Request_Missing_Packets };

    request_completely_missing_messages(writer);

    auto partially_missing_handlers = overloads{
        [&](Inbound::Burst &message) { request_partially_missing_burst(writer, message); },
        [&](Inbound::Stream &message) { request_partially_missing_stream(writer, message); }
    };

    inbound.messages.for_each(partially_missing_handlers);
}

void Message_Manager::acknowledge(Message_ID message_index) {
    Message_ID start_index = inbound.indices.lowest_unhandled;
    inbound.indices.handle(message_index);
    Message_ID end_index = inbound.indices.lowest_unhandled;

    if (start_index == end_index) {
        print_verbose("Can't acknowledge message index {} because the next unacknowledged message index is {}", message_index, inbound.indices.lowest_unhandled);
        return;
    }

    print_verbose("Acknowledging messages {} through {}", start_index, end_index);

    Writer writer{ *this, Message_Type::Acknowledgement };

    for (Message_ID current_message_index : std::ranges::iota_view(start_index, end_index)) {
        writer.make_space(sizeof(Message_ID));
        writer.write(current_message_index);
    }

    print_verbose("Acknowledged {} messages; next unacknowledged message index is {}", end_index - start_index, inbound.indices.lowest_unhandled);
}

void Message_Manager::handle_missing_packets_request(std::span<const std::byte> payload) {
    reader reader{ payload };

    auto handle_full_request = overloads{
        [&](Outbound::Burst &message) {
            for (Packet_Index packet_index : std::ranges::iota_view(0llu, message.packet_count)) {
                send_existing_packet(message, packet_index);
            }

            print_verbose("Resent Burst {} in full", message);
        },
        [&](Outbound::Stream &) { throw std::runtime_error("TODO: Resending outbound streams in full"); },
    };

    uint64_t packet_index_count;

    auto handle_partial_request = overloads{
        [&](Outbound::Burst &message) {
            for (uint64_t i = 0; i < packet_index_count; ++i) {
                Packet_Index packet_index = reader.get<Packet_Index>();
                send_existing_packet(message, packet_index);
            }

            print_verbose("Resent {} packets for Burst {}", packet_index_count, message);
        },
        [&](Outbound::Stream &) { throw std::runtime_error("TODO: Resending outbound streams partially"); },
    };

    while (reader.remaining() > 0) {
        reader.ensure_can_read(sizeof(Message_ID) + sizeof(uint64_t), "Failed while reading message index and packet index count");

        Message_ID message_index = reader.get<Message_ID>();
        packet_index_count = reader.get<uint64_t>();

        bool resend_entire_message = packet_index_count == static_cast<uint64_t>(-1);

        if (resend_entire_message) {
            if (outbound.handled(message_index)) {
                print_warn("Message {} requested in full but already acknowledged by other party", message_index);
                continue;
            }

            outbound.messages.get(message_index, handle_full_request);
        } else {
            size_t read_size = sizeof(Packet_Index) * packet_index_count;
            reader.ensure_can_read(read_size, "Not enough data for packet index count {}", packet_index_count);

            if (outbound.handled(message_index)) {
                reader.advance(read_size);
                print_warn("Message {} requested in full but already acknowledged by other party", message_index);
                continue;
            }

            outbound.messages.get(message_index, handle_partial_request);
        }
    }
}

void Message_Manager::handle_application_data(const Packet_Header &header, std::span<const std::byte> payload) {
    if (inbound.indices.is_handled(header.message.index)) {
        print_warn("Inbound message ID {} is already handled", header.message.index);
        return;
    }

    auto it_opt = inbound.messages.find(header.message.index);
    using burst_iterator = std::map<Message_ID, Inbound::Burst>::iterator;
    burst_iterator it;

    if (!it_opt.has_value()) {
        it = inbound.messages.template emplace<Inbound::Burst>(header.message.index);
        Inbound::Burst &burst = it->second;
        static_cast<Message_Info &>(burst) = header.message;
        burst.packet_count = header.packet_count;
        burst.payload.resize(header.packet_count * PAYLOAD_SIZE);
        burst.packet_statuses.resize(header.packet_count);
        inbound.put_packet(burst, header, payload);
        print_verbose("Inbound Burst: {} ({} bytes)", burst, burst.payload.size());
    } else {
        it = std::get<burst_iterator>(it_opt.value());
        Inbound::Burst &burst = it->second;
        inbound.put_packet(burst, header, payload);
    }

    Inbound::Burst &message = it->second; // TODO: Double dereference.

    if (message.complete()) {
        print_verbose("Completion of {}", message);
        acknowledge(message.index);
        application_events.push(Connection_Data{ id_, std::move(message.payload) });
        inbound.messages.erase<Inbound::Burst>(it);
    } else {
        print_verbose("{} packets remain for message index {}", message.remaining(), message.index);
    }
}

void Message_Manager::handle_application_stream(const Packet_Header &header, std::span<const std::byte> payload) {
    if (inbound.indices.is_handled(header.message.index)) {
        print_warn("Inbound message ID {} is already handled", header.message.index);
        return;
    }

    auto it_opt = inbound.messages.find(header.message.index);

    if (it_opt.has_value()) {
        Inbound::Stream &stream = inbound.messages.unwrap_iterator<Inbound::Stream>(it_opt.value());
        // TODO: Post and let the reader thread handle it?
        stream.receive(header.packet_index, payload, header.packet_count);
    } else {
        switch (header.message.type) {
        case Message_Type::Application_Stream: {
            print_warn("Emplacing inbound message ID {} for an Application Stream message", header.message.index);
            auto it = inbound.messages.template emplace<Inbound::Stream>(header.message.index, header.message.index);
            Inbound::Stream &stream = it->second;
            stream.receive(header.packet_index, payload, header.packet_count);

            // Since this is the first packet, post the inbound stream to the application message queue so it can begin deserialising.

            auto emplace_result = inbound_streams.emplace(std::piecewise_construct, std::forward_as_tuple(id_, stream.index), std::forward_as_tuple(stream));

            if (!emplace_result.second) {
                throw std::runtime_error("Failed to emplace inbound stream");
            }

            application_events.push(Inbound_Handle{ *this, stream }); // TODO: Emplace.
            break;
        }
        default: {
            throw std::runtime_error("Invalid message type");
        }
        }
    }
}

void Message_Manager::complete_inbound_stream(Connection_ID id, Message_ID message_id) {
    auto it = inbound_streams.find(Stream::Descriptor{ id, message_id });
    if (it != inbound_streams.end()) {
        print_info("Completing inbound stream message ID {}", message_id);
        inbound_streams.erase(it);
        inbound.indices.handle(message_id);
        inbound.messages.erase(message_id);
    } else {
        throw std::runtime_error("Couldn't find inbound handle to remove");
    }
}

void Message_Manager::handle_acknowledgement(std::span<const std::byte> payload) {
    reader reader{ payload };
    while (reader.remaining() > 0) {
        reader.ensure_can_read(sizeof(Message_ID), "No message index");
        Message_ID message_index = reader.get<Message_ID>();
        outbound.handle(message_index);
    }
}

void Message_Manager::send_existing_packet(Outbound::Burst &message, Packet_Index packet_index) {
    if (packet_index >= message.packet_count) {
        throw std::runtime_error(std::format("Packet index {} is greater or equal to packet count {} (requested for message index {})", packet_index, message.packet_count, message.index));
    }

    lib::writer writer{ send_buffer };
    std::span<const std::byte> buffer = message.packet_span(packet_index);
    send_packet(message.index, message.type, packet_index, message.packet_count, buffer);
}

void Message_Manager::handle_stream_update(const Stream::Updated &event) {
    if (event.connection_id != id_) {
        throw std::runtime_error("Stream update is not for this message manager");
    }

    Outbound::Stream &stream = outbound.get<Outbound::Stream>(event.message_id);
    Payload payload = stream.get_payload(event.packet_index);
    if (stream.packet_count().has_value()) {
        print_debug("Stream packet has a packet count of {}", stream.packet_count().value());
    } else {
        print_warn("Stream has no packet count");
    }
    send_packet(stream.index, stream.type, event.packet_index, stream.packet_count().value_or(0), payload);
}

void Message_Manager::loop() {
    auto handlers = overloads{
        [this](msg::Receive &event) {
            handle_inbound(std::move(event.buffer));
        },
        [this](msg::Send &event) {
            print_debug("Sending {} bytes of application data", event.buffer.size());
            send_burst(std::move(event.buffer));
        },
        [this](msg::Request_Missing_Packets) { request_missing_packets(); },
        [this](Stream::Updated &event) { handle_stream_update(event); },
        [this](Stream::Consumed &event) { acknowledge_application_stream_packet(event.message_id, event.packet_index); },
        [this](Stream::Completed &event) { complete_inbound_stream(event.connection_id, event.message_id); },
        [](Stream::Cancelled &) { throw std::runtime_error("TODO: Handle cancelled streams"); }
    };

    wait_pool.add(0, thread);
    wait_pool.add(1, events_in.synchronisation_handle());

    while (true) {
        uint32_t wait_result = wait_pool.wait();
        switch (wait_result) {
        case 0: {
            print_debug("Stop token set");
            goto FINISHED;
        }
        case 1: {
            msg::message_in message_in = events_in.pop();
            std::visit(handlers, message_in);
            break;
        }
        default: {
            throw std::runtime_error("Invalid wait result");
        }
        }
    }
FINISHED:;
}

threads::return_type Message_Manager::thread_entry(threads::argument_type argument) {
    Message_Manager *object = reinterpret_cast<Message_Manager *>(argument);
    object->loop();
    return {};
}

template <std::ranges::contiguous_range R>
void Message_Manager::send_packet(Message_ID id, Message_Type type, Packet_Index packet_index, uint64_t packet_count, const R &payload) {
    Packet_Header header;
    header.message.index = id;
    header.message.type = type;
    header.packet_index = packet_index;
    header.packet_count = packet_count;
    write_value(send_buffer, header);
    send_buffer.append_range(payload);
    send();
}

#pragma region Writer

Message_Manager::Writer::Writer(Message_Manager &manager, Message_Type message_type) :
    manager{ manager },
    message_type{ message_type } {
    assert(manager.send_buffer.empty());
}

Message_Manager::Writer::~Writer() {
    if (!manager.send_buffer.empty()) {
        drain();
    }

    if (packets_sent != 0) {
        print_info("Sent {} {} packets", packets_sent, message_type);
    }
}

size_t Message_Manager::Writer::remaining() const {
    return manager.send_buffer.capacity() - manager.send_buffer.size();
}

void Message_Manager::Writer::make_space(size_t byte_count) {
    if (remaining() < byte_count) {
        drain();
    }

    assert(remaining() >= byte_count);
}

void Message_Manager::Writer::drain() {
    assert(!manager.send_buffer.empty());
    // TODO: Make it just send send_buffer without taking this argument.
    manager.send();
    packets_sent++;
}

void Message_Manager::Writer::ensure_header_written() {
    if (manager.send_buffer.empty()) {
        manager.write_single_shot_packet_header(message_type);
    }
}

void Message_Manager::acknowledge_application_stream_packet(Message_ID message_id, Packet_Index packet_index) {
    write_single_shot_packet_header(Message_Type::Acknowledgement_Stream);
    write_value(send_buffer, message_id);
    write_value(send_buffer, packet_index);
    send();
}

[[nodiscard]] Payload Inbound_Handle::take_payload() {
    auto [payload, packet_index] = message.get_payload();
    manager.events_in.push(Stream::Consumed{ manager.id(), message.index, packet_index });
    return payload;
}

Inbound_Handle::Inbound_Handle(Message_Manager &manager, Inbound::Stream &message) :
    manager{ manager },
    message{ message } {}

}

#pragma endregion

}