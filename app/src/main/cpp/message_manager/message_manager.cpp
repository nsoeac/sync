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
    print_info("Outbound_Message::Outbound_Message: %s (no data)", std::format("{}", static_cast<Message_Info>(*this)).c_str());

    packet_count = 1;
}

Outbound_Message::Outbound_Message(uint64_t message_index, MESSAGE_TYPE message_type, MESSAGE_FLAGS message_flags, std::vector<std::byte> &&payload) :
    Message_Info(message_index, message_type, message_flags),
    payload(std::move(payload)) {
    print_info("Outbound_Message::Outbound_Message: %s (%zu bytes of data)", std::format("{}", static_cast<Message_Info>(*this)).c_str(), this->payload.size());

    if (this->payload.size() == 0) {
        throw std::runtime_error("Outbound_Message::Outbound_Message: Payload size should not be zero");
    }

    packet_count = (this->payload.size() / PAYLOAD_SIZE) + ((this->payload.size() % PAYLOAD_SIZE) > 0);
}

std::vector<std::byte> Outbound_Message::get_packet(uint64_t packet_index) {
    print_info("Outbound_Message::get_packet: packet_index: %llu", packet_index);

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

    print_debug("Outbound_Message::get_packet: packet_index: %llu -> %zu bytes", packet_index, buffer.size());

    return buffer;
}

Inbound_Message::Inbound_Message(uint64_t message_index, MESSAGE_TYPE message_type, MESSAGE_FLAGS message_flags, uint64_t packet_count) :
    Message_Info(message_index, message_type, message_flags),
    packet_count(packet_count),
    payload(packet_count * PAYLOAD_SIZE) {
    print_info("Inbound_Message::Inbound_Message:: %s", std::format("{}", static_cast<Message_Info>(*this)).c_str(), this->payload.size());
}

void Inbound_Message::put_packet(uint64_t packet_index, std::span<const std::byte> packet_payload) {
    print_info("Inbound_Message::put_packet: packet_index: %llu", packet_index);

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
    return std::ranges::all_of(packet_statuses, [](bool status) { return status; });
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
    uint64_t message_index = next_message_index;
    next_message_index++;
    return message_index;
}

void Message_Manager::reset() {
    outbound_messages.clear();
    inbound_messages.clear();
    next_message_index = 0;

    outbound_indices.reset();
    inbound_indices.reset();

    client_ready_received = false;
}

void Message_Manager::send_handshake() {
    print_info("Message_Manager::send_handshake");

    reset();

    Outbound_Message outbound_message(get_next_message_index(), MESSAGE_TYPE_HANDSHAKE, {});
    connection->send_handshake(outbound_message.get_packet(0));
    outbound_messages.push_back(std::move(outbound_message));
}

void Message_Manager::send(std::vector<std::byte> &&payload) {
    print_info("Message_Manager::send");

    Outbound_Message outbound_message(get_next_message_index(), MESSAGE_TYPE_APPLICATION_DATA, {}, std::move(payload));
    for (uint64_t i = 0; i < outbound_message.packet_count; i++) {
        std::vector<std::byte> packet_data = outbound_message.get_packet(i);
        connection->send(packet_data);
    }

    outbound_messages.push_back(std::move(outbound_message));
}

void Message_Manager::receive_handshake(std::span<const std::byte> packet_buffer) {
    print_info("Message_Manager::receive_handshake");

    Reader reader(packet_buffer);
    Packet_Header header;
    reader.get(&header, sizeof(decltype(header)));

    switch (header.message_type) {
    case MESSAGE_TYPE_HANDSHAKE:
        if (connection->is_server) {
            if (header.message_flags & MESSAGE_FLAG_RESPONSE) {
                throw std::runtime_error("Message_Manager::receive: This is a server so not expecting a handshake response");
            }

            connection->connect_to_client();

            // Send the port in response.

            uint16_t port = connection->get_port();
            std::vector<std::byte> payload(PACKET_SIZE);
            Writer writer(payload);
            writer.put(port);
            payload.resize(writer.position());
            Outbound_Message outbound_message(get_next_message_index(), MESSAGE_TYPE_HANDSHAKE, MESSAGE_FLAG_RESPONSE, std::move(payload));
            std::vector<std::byte> outbound_packet_buffer = outbound_message.get_packet(0);
            connection->send_handshake(outbound_packet_buffer); // The client still doesn't know what the port to use is so it'll be listening on the handshake port.
            inbound_indices.handle(header.message_index);
        } else {
            if (!(header.message_flags & MESSAGE_FLAG_RESPONSE)) {
                throw std::runtime_error("Message_Manager::receive: This is a client so expecting a handshake message to also be a response");
            }

            auto it = std::ranges::find(outbound_messages, MESSAGE_TYPE_HANDSHAKE, [](const auto &m) { return m.message_type; });
            if (it == outbound_messages.end()) {
                throw std::runtime_error("Message_Manager::receive_handshake: Multiple handshake responses?"); // This should be impossible because the flag routes subsequent packets to the client receive function?
            }
            outbound_messages.erase(it);

            uint16_t port = reader.get<uint16_t>();
            connection->connect_to_server(port);

            // Send the server a 'CLIENT_READY' message on the port it provided so it can send any initial info.

            Outbound_Message outbound_message(get_next_message_index(), MESSAGE_TYPE_CLIENT_READY, {});
            std::vector<std::byte> outbound_packet_buffer = outbound_message.get_packet(0);
            connection->send(outbound_packet_buffer);
            outbound_indices.handle(outbound_message.message_index);
        }

        break;
    default:
        throw std::runtime_error(std::format("Message_Manager::receive_handshake: Unexpected message type {}", static_cast<std::underlying_type_t<decltype(header.message_type)>>(header.message_type)));
    }
}

void Message_Manager::receive(std::span<const std::byte> packet_buffer) {
    print_info("Message_Manager::receive");

    Reader reader(packet_buffer);
    Packet_Header header;
    reader.get(&header, sizeof(decltype(header)));

    switch (header.message_type) {
    case MESSAGE_TYPE_HANDSHAKE: {
        if (!(header.message_flags & MESSAGE_FLAG_RESPONSE)) {
            throw std::runtime_error("Message_Manager::receive: This is a client so expecting a handshake message to also be a response");
        }

        auto it = std::ranges::find(outbound_messages, MESSAGE_TYPE_HANDSHAKE, [](const auto &m) { return m.message_type; });
        if (it != outbound_messages.end()) {
            outbound_messages.erase(it);

            uint16_t port = reader.get<uint16_t>();
            connection->connect_to_server(port);

            // Send the server a 'CLIENT_READY' message on the port it provided so it can send any initial info.

            Outbound_Message outbound_message(get_next_message_index(), MESSAGE_TYPE_CLIENT_READY, {});
            std::vector<std::byte> outbound_packet_buffer = outbound_message.get_packet(0);
            connection->send(outbound_packet_buffer);
            outbound_indices.handle(outbound_message.message_index);
        } else {
            throw std::runtime_error("Message_Manager::receive: Server sent port to client socket");
        }

        break;
    }
    case MESSAGE_TYPE_CLIENT_READY:
        if (connection->is_server) {
            if (client_ready_received) {
                throw std::runtime_error("Message_Manager::receive: Multiple CLIENT_READY messages received");
            }

            client_ready_received = true;
            application->on_connect();
        } else {
            throw std::runtime_error("Message_Manager::receive: Client received CLIENT_READY message");
        }

        break;
    case MESSAGE_TYPE_APPLICATION_DATA: {
        std::span<const std::byte> packet_payload = { packet_buffer.data() + sizeof(Packet_Header), packet_buffer.data() + packet_buffer.size() };

        auto it = std::ranges::find(inbound_messages, header.message_index, [](const auto &m) { return m.message_index; });
        if (it == inbound_messages.end()) {
            if (inbound_indices.is_handled(header.message_index)) {
                return;
            }

            Inbound_Message inbound_message(header.message_index, header.message_type, header.message_flags, header.packet_count);
            inbound_message.put_packet(header.packet_index, packet_payload);
            if (inbound_message.complete()) {
                application->handle_payload(inbound_message.payload);
                inbound_indices.handle(header.message_index);
            } else {
                inbound_messages.push_back(std::move(inbound_message));
            }
        } else {
            Inbound_Message &inbound_message = *it;
            inbound_message.put_packet(header.packet_index, packet_payload);
            if (inbound_message.complete()) {
                application->handle_payload(inbound_message.payload);
                inbound_messages.erase(it);
                inbound_indices.handle(header.message_index);
            }
        }

        break;
    }
    default:
        throw std::runtime_error(std::format("Message_Manager::receive: Unidentified message type {}", static_cast<std::underlying_type_t<decltype(header.message_type)>>(header.message_type)));
    }
}