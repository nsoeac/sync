#include "message_manager.hpp"
#include "utility.hpp"

#ifdef PACKET_HANDLING_PLATFORM_WINDOWS
#include "application.hpp"
#endif

#ifdef PACKET_HANDLING_PLATFORM_ANDROID
#include "application.hpp"
#endif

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

    while (!handled.empty() && (lowest_unhandled == handled.front())) {
        lowest_unhandled++;
        handled.erase(handled.begin());
    }
}

Message_Manager::Message_Manager(Application_t *application, Connection_t *connection) : application(application), connection(connection) {}

uint64_t Message_Manager::get_next_message_index() {
    uint64_t message_index = next_message_index.fetch_add(1);
    return message_index;
}

void Message_Manager::send(std::span<const std::byte> buffer) {
    print_verbose(std::format("Message_Manager::send: Sending {}-byte payload", buffer.size()));

    std::scoped_lock lock(outbound.mutex);

    Outbound_Message message = create_outbound(MESSAGE_TYPE_APPLICATION_DATA, buffer);
    for (uint64_t i = 0; i < message.packet_count; i++) {
        std::vector<std::byte> packet_data = get_packet(message, i);
        connection->send(packet_data);
    }

    outbound.messages.push_back(std::move(message));
}

void Message_Manager::handle_missing_packets_request(Reader &reader) {
    auto ensure_can_read = [&](size_t byte_count, std::string_view reason_for_failure) {
        if (!reader.can_get(byte_count)) {
            throw std::runtime_error(std::format("Message_Manager::receive: Reading missing packet request failed (expected to be able to read {} bytes but {} are available): {}", byte_count, reader.remaining(), reason_for_failure));
        }
    };

    auto get_valid_message_iterator = [&](uint64_t message_index) -> std::vector<Outbound_Message>::iterator {
        auto message_it = std::ranges::find(outbound.messages, message_index, [](const Outbound_Message &o) { return o.info.index; });

        if (message_it == outbound.messages.end()) {
            throw std::runtime_error(std::format("Message_Manager::handle_missing_packets_request: Outbound message {} is missing", message_index));
        }

        return message_it;
    };

    while (reader.remaining() > 0) {
        ensure_can_read(sizeof(uint64_t) * 2, "Failed while reading message index and packet index count");
        uint64_t message_index = reader.get<uint64_t>();
        uint64_t packet_index_count = reader.get<uint64_t>();

        bool for_entire_message = packet_index_count == static_cast<uint64_t>(-1);

        if (for_entire_message) {
            if (outbound.indices.is_handled(message_index)) {
                print_warn(std::format("Message_Manager::handle_missing_packets_request: Message {} requested in full but already acknowledged by other party", message_index));
                continue;
            }

            auto message_it = get_valid_message_iterator(message_index);
            Outbound_Message &message = *message_it;

            for (uint64_t packet_index = 0; packet_index < message.packet_count; packet_index++) {
                std::vector<std::byte> buffer;
                try {
                    buffer = get_packet(message, packet_index);
                } catch (std::exception e) {
                    print_error("Exception thrown while getting packet index for a whole message missing packet request");
                    throw;
                }
                connection->send(std::move(buffer));
            }

            print_verbose(std::format("Message_Manager::handle_missing_packets_request: Resent message {} in full", message.info));
        } else {
            size_t read_size = sizeof(uint64_t) * packet_index_count;
            ensure_can_read(read_size, std::format("Not enough data for packet index count {}", packet_index_count));

            if (outbound.indices.is_handled(message_index)) {
                reader.advance(read_size);
                print_warn(std::format("Message_Manager::handle_missing_packets_request: Message {} requested in full but already acknowledged by other party", message_index));
                continue;
            }

            auto message_it = get_valid_message_iterator(message_index);
            Outbound_Message &message = *message_it;

            for (uint64_t i = 0; i < packet_index_count; i++) {
                uint64_t packet_index = reader.get<uint64_t>();
                std::vector<std::byte> buffer;
                try {
                    buffer = get_packet(message, packet_index);
                } catch (std::exception e) {
                    print_error("Exception thrown while getting specific packet index for missing packet request");
                    throw;
                }
                connection->send(std::move(buffer));
            }

            print_verbose(std::format("Message_Manager::handle_missing_packets_request: Resent {} packets for message {} in full", packet_index_count, message.info));
        }
    }
}

void Message_Manager::handle_application_data(const Packet_Header &header, std::span<const std::byte> payload) {
    if (header.message.index >= highest_inbound_encountered_plus_one) {
        highest_inbound_encountered_plus_one = header.message.index + 1;
    }

    auto it = std::ranges::find(inbound.messages, header.message.index, [](const Inbound_Message &m) { return m.info.index; });
    if (it == inbound.messages.end()) {
        if (inbound.indices.is_handled(header.message.index)) {
            print_verbose("Message_Manager::handle_application_data: Client ready received");
            return;
        }

        Inbound_Message message = create_inbound(header);
        put_packet(message, header, payload);
        if (message.complete()) {
            print_info(std::format("Inplace completion of message index {}", message.info.index));
            acknowledge(message.info.index);
            application->receive(message.payload);
        } else {
            auto insert_it = std::ranges::lower_bound(inbound.messages, header.message.index, std::less<>(), [](const Inbound_Message &m) { return m.info.index; });
            inbound.messages.insert(insert_it, std::move(message));
        }
    } else {
        Inbound_Message &message = *it;
        put_packet(message, header, payload);
        if (message.complete()) {
            print_info(std::format("Completion of message index {}", message.info.index));
            acknowledge(message.info.index);
            application->receive(message.payload);
            inbound.messages.erase(it);
        } else {
            print_info(std::format("{} packets remain for message index {}", message.remaining(), message.info.index));
        }
    }
}

void Message_Manager::handle_acknowledgement(Reader &reader) {
    while (reader.remaining() > 0) {
        if (reader.remaining() < sizeof(uint64_t)) {
            throw std::runtime_error(std::format("Message_Manager::handle_acknowledgement: Expected to be able to read {} bytes but only {} bytes remain in acknowledgement packet", sizeof(uint64_t), reader.remaining()));
        }

        uint64_t message_index = reader.get<uint64_t>();
        outbound.indices.handle(message_index);

        auto it = std::ranges::find(outbound.messages, message_index, [](const Outbound_Message &m) { return m.info.index; });
        if (it != outbound.messages.end()) {
            outbound.messages.erase(it);
            print_verbose(std::format("Message_Manager::handle_acknowledgement: Removed outbound message index {} and associated message data", message_index));
        } else {
            print_warn(std::format("Message_Manager::handle_acknowledgement: Removed outbound message index {} but no message data was found", message_index));
        }
    }
}

void Message_Manager::receive(std::span<const std::byte> packet_buffer) {
    Reader reader(packet_buffer);
    Packet_Header header;
    reader.get(&header, sizeof(decltype(header)));

    print_verbose(std::format("Received {} bytes: {}", packet_buffer.size(), header));

    switch (header.message.type) {
    case MESSAGE_TYPE_APPLICATION_DATA: {
        std::scoped_lock lock(inbound.mutex);
        handle_application_data(header, reader.remaining_span());
        break;
    }
    case MESSAGE_TYPE_REQUEST_MISSING_PACKETS: {
        std::scoped_lock lock(outbound.mutex);
        handle_missing_packets_request(reader);
        break;
    }
    case MESSAGE_TYPE_ACKNOWLEDGEMENT: {
        std::scoped_lock lock(outbound.mutex);
        handle_acknowledgement(reader);
        break;
    }
    case MESSAGE_TYPE_HEARTBEAT:
        connection->handle_heartbeat();
        break;
    default:
        throw std::runtime_error(std::format("Message_Manager::receive: Unidentified message type {}", static_cast<std::underlying_type_t<decltype(header.message.type)>>(header.message.type)));
    }
}

void Message_Manager::request_missing_packets() {
    std::scoped_lock lock(inbound.mutex);

    std::vector<std::byte> out_buffer(payload_size);
    Writer writer(out_buffer);

    size_t packets_sent = 0;

    auto send_current_buffer = [&]() -> void {
        out_buffer.resize(writer.position());
        Outbound_Message message = create_outbound(MESSAGE_TYPE_REQUEST_MISSING_PACKETS, std::move(out_buffer));
        assert(message.packet_count == 1);
        connection->send(get_packet(message, 0));

        out_buffer = std::vector<std::byte>(payload_size);
        writer = Writer(out_buffer);
        packets_sent++;
    };

    // Request completely missing messages.

    {
        size_t size_required = sizeof(uint64_t) + sizeof(uint64_t); // Message index and packet index count (-1).;
        for (size_t i = inbound.indices.lowest_unhandled; i < highest_inbound_encountered_plus_one; i++) {
            if (!inbound.indices.is_handled(i) && std::ranges::none_of(inbound.messages, [&i](uint64_t message_index) { return message_index == i; }, [](const Inbound_Message &m) { return m.info.index; })) {
                if (!writer.can_put(size_required)) {
                    send_current_buffer();
                }
                assert(writer.can_put(size_required));
                writer.put(i);
                writer.put(static_cast<uint64_t>(-1));
                print_debug(std::format("Requesting entirety of message index {}", i));
            }
        }
    }

    // Request partially filled messages.

    for (Inbound_Message &message : inbound.messages) {
        size_t missing_packet_count = std::ranges::count(message.packet_statuses, false);

        if (missing_packet_count == 0) {
            continue;
        }

        bool all_packets_missing = missing_packet_count == message.packet_count;
        assert(!all_packets_missing);
        const size_t size_required = sizeof(uint64_t) + sizeof(uint64_t) + sizeof(uint64_t); // Message index and packet index count of at least 1 and packet indices.
        size_t indices_written = 0;
        size_t indices_written_this_packet = 0;
        size_t indices_remaining_this_packet = SIZE_MAX;

        auto send_current_buffer_inner = [&]() {
            send_current_buffer();
            indices_written_this_packet = 0;
        };

        for (size_t packet_index = 0; packet_index < message.packet_count; packet_index++) {
            bool packet_is_available = message.packet_statuses[packet_index];
            if (packet_is_available) {
                continue;
            }

            // If the current packet index is missing and it's the first missing packet index from this message for this packet, add the header.
            // The header is the message index and the packet index count we intend to put in this packet specifically.

            if ((indices_written_this_packet == 0) || (indices_remaining_this_packet == 0)) {
                if (!writer.can_put(size_required)) {
                    send_current_buffer_inner();
                    assert(writer.can_put(size_required));
                }

                writer.put(message.info.index);

                size_t indices_remaining = missing_packet_count - indices_written;
                size_t max_writable_index_count = (writer.remaining() - sizeof(uint64_t)) / sizeof(uint64_t);
                indices_remaining_this_packet = std::min(indices_remaining, max_writable_index_count);

                assert(indices_remaining_this_packet > 0);
                writer.put(indices_remaining_this_packet);
            }

            // Write the packet index.

            assert(writer.can_put(sizeof(uint64_t)));
            writer.put(packet_index);
            indices_written++;
            indices_written_this_packet++;
            indices_remaining_this_packet--;
        }
    }

    if (writer.position() != 0) {
        send_current_buffer();
    }

    if (packets_sent > 0) {
        print_info(std::format("Message_Manager::request_missing_packets: Sent {} packets in respect of missing packet indices", packets_sent));
    }
}

void Message_Manager::acknowledge(uint64_t message_index) {
    print_info(std::format("Message index {} is complete", message_index));

    uint64_t starting_next_unacknowledged_message_index = inbound.indices.lowest_unhandled;
    inbound.indices.handle(message_index);
    uint64_t ending_next_unacknowledged_message_index = inbound.indices.lowest_unhandled;

    if (starting_next_unacknowledged_message_index == ending_next_unacknowledged_message_index) {
        print_verbose(std::format("Message_Manager::acknowledge: Can't acknowledge message index {} because the next unacknowledged message index is {}", message_index, inbound.indices.lowest_unhandled));
        return;
    }

    std::vector<std::byte> buffer(payload_size);
    Writer writer(buffer);

    auto send_existing = [&]() {
        buffer.resize(writer.position());
        Outbound_Message message = create_outbound(MESSAGE_TYPE_ACKNOWLEDGEMENT, buffer);
        assert(message.packet_count == 1);
        connection->send(get_packet(message, 0));
    };

    auto ensure_can_put = [&](size_t byte_count) {
        if (!writer.can_put(byte_count)) {
            send_existing();
            buffer = std::vector<std::byte>(payload_size);
            writer = Writer(buffer);
        }
    };

    print_info(std::format("Acknowledging messages {} through {}", starting_next_unacknowledged_message_index, ending_next_unacknowledged_message_index));
    assert(starting_next_unacknowledged_message_index != ending_next_unacknowledged_message_index); // To ensure the `return` above isn't changed.
    for (uint64_t unacknowledged_message_index = starting_next_unacknowledged_message_index;
         unacknowledged_message_index < ending_next_unacknowledged_message_index;
         unacknowledged_message_index++) {
        ensure_can_put(sizeof(uint64_t));
        writer.put(unacknowledged_message_index);
    }

    if (writer.position() != 0) {
        send_existing();
    }

    print_verbose(std::format("Message_Manager::acknowledge: Acknowledged {} messages; next unacknowledged message index is {}", ending_next_unacknowledged_message_index - starting_next_unacknowledged_message_index, inbound.indices.lowest_unhandled));
}

void Message_Manager::on_connect(uint16_t mtu) {
    packet_size = mtu;
    payload_size = packet_size - sizeof(Packet_Header);

    inbound.reset();
    outbound.reset();
    next_message_index = 0;

    application->on_connect();
}

Outbound_Message Message_Manager::create_outbound(MESSAGE_TYPE type, std::span<const std::byte> payload) {
    if (payload.empty() && (type != MESSAGE_TYPE_HEARTBEAT)) {
        throw std::runtime_error(std::format("Shouldn't create empty outbound message"));
    }

    Outbound_Message message;
    message.payload = std::vector<std::byte>(payload.begin(), payload.end());
    message.info.index = get_next_message_index();
    message.info.type = type;
    message.packet_count = (payload.size() / payload_size) + ((payload.size() % payload_size) > 0);

    if (message.packet_count == 0) {
        assert(message.info.type == MESSAGE_TYPE_HEARTBEAT);
        message.packet_count = 1;
    }

    return message;
}

[[nodiscard]] std::vector<std::byte> Message_Manager::get_packet(Outbound_Message &message, uint64_t index) const {
    if (index >= message.packet_count) {
        throw std::runtime_error(std::format("Packet index {} is greater or equal to packet count {} (requested for message index {})", index, message.packet_count, message.info.index));
    }

    std::vector<std::byte> buffer(packet_size);
    Writer writer(buffer);
    Packet_Header header;
    header.message = message.info;
    header.packet.index = index;
    header.packet.count = message.packet_count;

    writer.put(&header, sizeof(header));

    size_t read_start = index * payload_size;
    bool is_last_packet = index == (message.packet_count - 1);
    size_t read_end = is_last_packet ? message.payload.size() : (read_start + payload_size);
    size_t byte_count = read_end - read_start;

    writer.put(message.payload.data() + read_start, byte_count);
    buffer.resize(writer.position());
    return buffer;
}

Inbound_Message Message_Manager::create_inbound(const Packet_Header &header) const {
    if (header.packet.count == 0) {
        throw std::runtime_error("Expected non-zero packet count");
    }

    Inbound_Message message;
    message.info = header.message;
    message.packet_count = header.packet.count;
    message.payload.resize(header.packet.count * payload_size);
    message.packet_statuses.resize(header.packet.count);
    print_verbose(std::format("Inbound_Message::Inbound_Message:: {} ({} bytes)", message.info, message.payload.size()));
    return message;
}

void Message_Manager::put_packet(Inbound_Message &message, const Packet_Header &header, std::span<const std::byte> payload) {
    if (header.packet.index >= message.packet_count) {
        throw std::runtime_error(std::format("Inbound_Message::put_packet: Packet index {} is greater or equal to packet count {}", header.packet.index, message.packet_count));
    }

    if (message.packet_statuses[header.packet.index]) {
        return;
    } else {
        message.packet_statuses[header.packet.index] = true;
    }

    bool is_last_packet = header.packet.index == (message.packet_count - 1);
    size_t write_start = header.packet.index * payload_size;
    size_t write_end = is_last_packet ? (write_start + payload.size()) : (write_start + payload_size);
    if (is_last_packet) {
        print_info(std::format("Got last packet for {}; size is {}", message.info, write_end));
        message.payload.resize(write_end);
    }

    std::ranges::copy(payload, message.payload.begin() + write_start);
}

void Message_Manager::send_heartbeat() {
    Outbound_Message message = create_outbound(MESSAGE_TYPE_HEARTBEAT, {});
    std::vector<std::byte> packet = get_packet(message, 0);

    Reader reader(packet);
    Packet_Header header;
    reader.get(&header, sizeof(header));
    print_debug(std::format("Sending heartbeat {} ({} bytes)", header, packet.size()));
    
    send(packet);
    outbound.indices.handle(message.info.index);
}

static_assert(Application_Type<Application_t>);
static_assert(Connection_Type<Connection_t>);
static_assert(Message_Manager_Type<Message_Manager>);