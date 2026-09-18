#include "message_manager.hpp"
#include "utility.hpp"
#include "logging.hpp"

#ifdef PACKET_HANDLING_PLATFORM_WINDOWS
#include "application.hpp"
#endif

#ifdef PACKET_HANDLING_PLATFORM_ANDROID
#include "application.hpp"
#endif

Outbound_Message::Outbound_Message(uint64_t message_index, MESSAGE_TYPE message_type, MESSAGE_FLAGS message_flags) :
    Message_Info(message_index, message_type, message_flags) {
    print_verbose("Outbound_Message::Outbound_Message: %s (no data)", std::format("{}", static_cast<Message_Info>(*this)).c_str());

    packet_count = 1;
}

Outbound_Message::Outbound_Message(uint64_t message_index, MESSAGE_TYPE message_type, MESSAGE_FLAGS message_flags, std::vector<std::byte> &&payload) :
    Message_Info(message_index, message_type, message_flags),
    payload(std::move(payload)) {
    print_verbose("Outbound_Message::Outbound_Message: %s (%zu bytes of data)", std::format("{}", static_cast<Message_Info>(*this)).c_str(), this->payload.size());

    if (this->payload.size() == 0) {
        throw std::runtime_error("Outbound_Message::Outbound_Message: Payload size should not be zero");
    }

    packet_count = (this->payload.size() / PAYLOAD_SIZE) + ((this->payload.size() % PAYLOAD_SIZE) > 0);
}

[[nodiscard]] std::vector<std::byte> Outbound_Message::get_packet(uint64_t packet_index) {
    if (packet_index >= packet_count) {
        throw std::runtime_error(std::format("Outbound_Message::get_packet: Packet index {} is greater or equal to packet count {}", packet_index, packet_count));
    }

    std::vector<std::byte> buffer(PACKET_SIZE);
    Writer writer(buffer);
    Packet_Header header;
    header.message_index = message_index;
    header.message_type = message_type;
    header.message_flags = message_flags;
    header.packet_index = packet_index;
    header.packet_count = packet_count;

    writer.put(&header, sizeof(decltype(header)));

    size_t read_start = packet_index * PAYLOAD_SIZE;
    bool is_last_packet = packet_index == (packet_count - 1);
    size_t read_end = is_last_packet ? payload.size() : (read_start + PAYLOAD_SIZE);
    size_t byte_count = read_end - read_start;

    writer.put(payload.data() + read_start, byte_count);
    buffer.resize(writer.position());

    return buffer;
}

Inbound_Message::Inbound_Message(uint64_t message_index, MESSAGE_TYPE message_type, MESSAGE_FLAGS message_flags, uint64_t packet_count) :
    Message_Info(message_index, message_type, message_flags),
    packet_count(packet_count),
    payload(packet_count * PAYLOAD_SIZE) {
    packet_statuses.resize(packet_count);
    print_verbose("Inbound_Message::Inbound_Message:: %s", std::format("{} ({} bytes)", static_cast<Message_Info>(*this), this->payload.size()).c_str());
}

void Inbound_Message::put_packet(uint64_t packet_index, std::span<const std::byte> packet_payload) {
    if (packet_index >= packet_count) {
        throw std::runtime_error(std::format("Inbound_Message::put_packet: Packet index {} is greater or equal to packet count {}", packet_index, packet_count));
    }

    if (packet_statuses[packet_index]) {
        return;
    } else {
        packet_statuses[packet_index] = true;
    }

    bool is_last_packet = packet_index == (packet_count - 1);
    size_t write_start = packet_index * PAYLOAD_SIZE;
    size_t write_end = is_last_packet ? (write_start + packet_payload.size()) : (write_start + PAYLOAD_SIZE);
    if (is_last_packet) {
        payload.resize(write_end);
    }

    std::ranges::copy(packet_payload, payload.begin() + write_start);
}

bool Inbound_Message::complete() const {
    return std::ranges::all_of(packet_statuses, std::identity());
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

void Message_Manager::reset() {
    std::scoped_lock lock(inbound.mutex);

    inbound.reset();
    outbound.reset();
    next_message_index = 0;
    client_ready_received = false;
}

void Message_Manager::send_handshake() {
    print_info("Message_Manager::send_handshake");

    reset();

    Outbound_Message outbound_message(get_next_message_index(), MESSAGE_TYPE_HANDSHAKE, {});
    connection->send_handshake(outbound_message.get_packet(0));
    outbound.messages.push_back(std::move(outbound_message));
}

void Message_Manager::send(std::vector<std::byte> &&payload) {
    print_verbose("Message_Manager::send: Sending %zu-byte payload", payload.size());

    std::scoped_lock lock(outbound.mutex);

    Outbound_Message outbound_message(get_next_message_index(), MESSAGE_TYPE_APPLICATION_DATA, {}, std::move(payload));
    for (uint64_t i = 0; i < outbound_message.packet_count; i++) {
        std::vector<std::byte> packet_data = outbound_message.get_packet(i);
        connection->send(packet_data);
    }

    outbound.messages.push_back(std::move(outbound_message));
}

void Message_Manager::receive_handshake(std::span<const std::byte> packet_buffer) {
    Reader reader(packet_buffer);
    Packet_Header header;
    reader.get(&header, sizeof(decltype(header)));

    switch (header.message_type) {
    case MESSAGE_TYPE_HANDSHAKE:
        if (connection->is_server) {
            if (header.message_flags & MESSAGE_FLAG_RESPONSE) {
                throw std::runtime_error("Message_Manager::receive: This is a server so not expecting a handshake response");
            } else {
                print_info("Message_Manager::receive_handshake: Handshake received");
            }

            reset();

            connection->connect_to_client();

            // Send the port in response.

            uint16_t port = connection->get_port();
            std::vector<std::byte> payload(PACKET_SIZE);
            Writer writer(payload);
            writer.put(port);
            payload.resize(writer.position());
            Outbound_Message outbound_message(header.message_index, MESSAGE_TYPE_HANDSHAKE, MESSAGE_FLAG_RESPONSE, std::move(payload));
            std::vector<std::byte> outbound_packet_buffer = outbound_message.get_packet(0);
            connection->send_handshake(outbound_packet_buffer); // The client still doesn't know what the port to use is so it'll be listening on the handshake port.
            inbound.indices.handle(header.message_index);
        } else {
            if (header.message_flags & MESSAGE_FLAG_RESPONSE) {
                print_info("Message_Manager::receive_handshake: Response received");
            } else {
                throw std::runtime_error("Message_Manager::receive: This is a client so expecting a handshake message to also be a response");
            }

            auto it = std::ranges::find(outbound.messages, MESSAGE_TYPE_HANDSHAKE, [](const auto &m) { return m.message_type; });
            if (it == outbound.messages.end()) {
                throw std::runtime_error("Message_Manager::receive_handshake: Multiple handshake responses?"); // This should be impossible because the flag routes subsequent packets to the client receive function?
            }
            outbound.messages.erase(it);

            uint16_t port = reader.get<uint16_t>();
            connection->connect_to_server(port);

            // Send the server a 'CLIENT_READY' message on the port it provided so it can send any initial info.

            Outbound_Message outbound_message(get_next_message_index(), MESSAGE_TYPE_CLIENT_READY, {});
            std::vector<std::byte> outbound_packet_buffer = outbound_message.get_packet(0);
            connection->send(outbound_packet_buffer);
            outbound.indices.handle(outbound_message.message_index);
        }

        break;
    default:
        throw std::runtime_error(std::format("Message_Manager::receive_handshake: Unexpected message type {}", static_cast<std::underlying_type_t<decltype(header.message_type)>>(header.message_type)));
    }
}

void Message_Manager::handle_missing_packets_request(Reader &reader) {
    auto ensure_can_read = [&](size_t byte_count, std::string_view reason_for_failure) {
        if (!reader.can_get(byte_count)) {
            throw std::runtime_error(std::format("Message_Manager::receive: Reading missing packet request failed (expected to be able to read {} bytes but {} are available): {}", byte_count, reader.remaining(), reason_for_failure));
        }
    };

    auto get_valid_message_iterator = [&](uint64_t message_index) -> std::vector<Outbound_Message>::iterator {
        auto message_it = std::ranges::find(outbound.messages, message_index, &Outbound_Message::message_index);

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
                print_warn("Message_Manager::handle_missing_packets_request: Message %llu requested in full but already acknowledged by other party", message_index);
                continue;
            }

            auto message_it = get_valid_message_iterator(message_index);
            Outbound_Message &message = *message_it;

            for (uint64_t packet_index = 0; packet_index < packet_index_count; packet_index++) {
                std::vector<std::byte> buffer = message.get_packet(packet_index);
                connection->send(std::move(buffer));
            }

            print_verbose("%s", std::format("Message_Manager::handle_missing_packets_request: Resent message {} in full", static_cast<Message_Info>(message)).c_str());
        } else {
            size_t read_size = sizeof(uint64_t) * packet_index_count;
            ensure_can_read(read_size, std::format("Not enough data for packet index count {}", packet_index_count));

            if (outbound.indices.is_handled(message_index)) {
                reader.advance(read_size);
                print_warn("Message_Manager::handle_missing_packets_request: Message %llu requested in full but already acknowledged by other party", message_index);
                continue;
            }

            auto message_it = get_valid_message_iterator(message_index);
            Outbound_Message &message = *message_it;

            for (uint64_t i = 0; i < packet_index_count; i++) {
                uint64_t packet_index = reader.get<uint64_t>();
                std::vector<std::byte> buffer = message.get_packet(packet_index);
                connection->send(std::move(buffer));
            }

            print_verbose("%s", std::format("Message_Manager::handle_missing_packets_request: Resent {} packets for message {} in full", packet_index_count, static_cast<Message_Info>(message)).c_str());
        }
    }
}

void Message_Manager::handle_application_data(const Packet_Header &header, std::span<const std::byte> payload) {
    auto it = std::ranges::find(inbound.messages, header.message_index, &Inbound_Message::message_index);
    if (it == inbound.messages.end()) {
        if (inbound.indices.is_handled(header.message_index)) {
            print_verbose("Message_Manager::handle_application_data: Client ready received");
            return;
        }

        Inbound_Message inbound_message(header.message_index, header.message_type, header.message_flags, header.packet_count);
        inbound_message.put_packet(header.packet_index, payload);
        if (inbound_message.complete()) {
            acknowledge(inbound_message.message_index);
            application->handle_payload(inbound_message.payload);
        } else {
            auto insert_it = std::ranges::lower_bound(inbound.messages, header.message_index, std::less<>(), &Inbound_Message::message_index);
            inbound.messages.insert(insert_it, std::move(inbound_message));
        }
    } else {
        Inbound_Message &inbound_message = *it;
        inbound_message.put_packet(header.packet_index, payload);
        if (inbound_message.complete()) {
            acknowledge(inbound_message.message_index);
            application->handle_payload(inbound_message.payload);
            inbound.messages.erase(it);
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

        auto it = std::ranges::find(outbound.messages, message_index, &Outbound_Message::message_index);
        if (it != outbound.messages.end()) {
            outbound.messages.erase(it);
            print_verbose("Message_Manager::handle_acknowledgement: Removed outbound message index %llu and associated message data", message_index);
        } else {
            print_warn("Message_Manager::handle_acknowledgement: Removed outbound message index %llu but no message data was found", message_index);
        }
    }
}

void Message_Manager::receive(std::span<const std::byte> packet_buffer) {
    Reader reader(packet_buffer);
    Packet_Header header;
    reader.get(&header, sizeof(decltype(header)));

    switch (header.message_type) {
    case MESSAGE_TYPE_HANDSHAKE:
        throw std::runtime_error("Message_Manager::receive: Handshake messages should only be on the handshake socket");
    case MESSAGE_TYPE_CLIENT_READY:
        if (connection->is_server) {
            if (client_ready_received) {
                throw std::runtime_error("Message_Manager::receive: Multiple CLIENT_READY messages received");
            } else {
                print_info("Message_Manager::receive: Client ready received");
            }

            client_ready_received = true;
            application->on_connect();
        } else {
            throw std::runtime_error("Message_Manager::receive: Client received CLIENT_READY message");
        }

        break;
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
    default:
        throw std::runtime_error(std::format("Message_Manager::receive: Unidentified message type {}", static_cast<std::underlying_type_t<decltype(header.message_type)>>(header.message_type)));
    }
}

void Message_Manager::request_missing_packets() {
    std::scoped_lock lock(inbound.mutex);

    std::vector<std::byte> out_buffer(PAYLOAD_SIZE);
    Writer writer(out_buffer);

    size_t packets_sent = 0;

    auto send_current_buffer = [&]() -> void {
        out_buffer.resize(writer.position());
        Outbound_Message outbound_message(get_next_message_index(), MESSAGE_TYPE_REQUEST_MISSING_PACKETS, {}, std::move(out_buffer));
        assert(outbound_message.packet_count == 1);
        connection->send(outbound_message.get_packet(0));

        out_buffer = std::vector<std::byte>(PAYLOAD_SIZE);
        writer = Writer(out_buffer);
        packets_sent++;
    };

    for (Inbound_Message &message : inbound.messages) {
        size_t missing_packet_count = std::ranges::count(message.packet_statuses, false);

        if (missing_packet_count == 0) {
            continue;
        }

        if (missing_packet_count == message.packet_count) {
            size_t size_required = sizeof(uint64_t) + sizeof(uint64_t); // Message index and packet index count (-1).;

            if (!writer.can_put(size_required)) {
                send_current_buffer();
            }

            assert(writer.can_put(size_required));

            writer.put(message.message_index);
            writer.put(static_cast<uint64_t>(-1));
        } else {
            const size_t size_required = sizeof(uint64_t) + sizeof(uint64_t) + sizeof(uint64_t); // Message index and packet index count of at least 1 and packet indices.
            size_t indices_written = 0;
            size_t indices_written_this_packet = 0;
            size_t indices_remaining_this_packet = SIZE_MAX;

            auto send_current_buffer_inner = [&]() {
                send_current_buffer();
                indices_written_this_packet = 0;
                indices_remaining_this_packet = SIZE_MAX;
            };

            for (size_t packet_index = 0; packet_index < message.packet_count; packet_index++) {
                // If all the indices have been written for this packet, create a new one.

                if (indices_remaining_this_packet == 0) {
                    assert(!writer.can_put(sizeof(uint64_t)));
                    send_current_buffer_inner();
                    assert(writer.can_put(size_required));
                }

                if (!message.packet_statuses[packet_index]) {
                    // If the current packet index is missing and it's the first missing packet index from this message for this packet, add the message index and the packet count we intend to associate with this message.

                    if (indices_written_this_packet == 0) {
                        if (!writer.can_put(size_required)) {
                            send_current_buffer_inner();
                            assert(writer.can_put(size_required));
                        }

                        writer.put(message.message_index);

                        size_t indices_remaining = missing_packet_count - indices_written;
                        size_t max_writable_index_count = (writer.remaining() - sizeof(uint64_t)) / sizeof(uint64_t);
                        indices_remaining_this_packet = std::min(indices_remaining, max_writable_index_count);

                        assert(indices_remaining_this_packet > 0);
                        writer.put(indices_remaining_this_packet);
                    }

                    // Write the packet index.

                    assert(writer.can_put(sizeof(uint64_t)));
                    writer.put(packet_index);
                    indices_written_this_packet++;
                    indices_remaining_this_packet--;
                }
            }
        }
    }

    if (writer.position() != 0) {
        send_current_buffer();
    }

    if (packets_sent > 0) {
        print_info("Message_Manager::request_missing_packets: Sent %zu packets in respect of missing packet indices", packets_sent);
    }
}

void Message_Manager::acknowledge(uint64_t message_index) {
    uint64_t starting_next_unacknowledged_message_index = inbound.indices.lowest_unhandled;
    inbound.indices.handle(message_index);
    uint64_t ending_next_unacknowledged_message_index = inbound.indices.lowest_unhandled;

    if (starting_next_unacknowledged_message_index == ending_next_unacknowledged_message_index) {
        print_verbose("Message_Manager::acknowledge: Can't acknowledge message index %llu because the next unacknowledged message index is %llu", message_index, inbound.indices.lowest_unhandled);
        return;
    }

    std::vector<std::byte> buffer(PAYLOAD_SIZE);
    Writer writer(buffer);

    auto send_existing = [&]() {
        buffer.resize(writer.position());
        Outbound_Message outbound_message(get_next_message_index(), MESSAGE_TYPE_ACKNOWLEDGEMENT, {}, std::move(buffer));
        assert(outbound_message.packet_count == 1);
        connection->send(outbound_message.get_packet(0));
    };

    auto ensure_can_put = [&](size_t byte_count) {
        if (!writer.can_put(byte_count)) {
            send_existing();
            buffer = std::vector<std::byte>(PACKET_SIZE);
            writer = Writer(buffer);
        }
    };

    print_info("Acknowledging messages %llu through %llu", starting_next_unacknowledged_message_index, ending_next_unacknowledged_message_index);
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

    print_verbose("Message_Manager::acknowledge: Acknowledged %llu messages; next unacknowledged message index is %llu", ending_next_unacknowledged_message_index - starting_next_unacknowledged_message_index, inbound.indices.lowest_unhandled);
}