#pragma once

#include "types.hpp"

#include <span>
#include <vector>

template <typename T>
concept Message_Manager_Type = requires(T message_manager, std::span<const std::byte> packet_buffer, std::vector<std::byte> application_data_buffer) {
    { message_manager.receive(packet_buffer) } -> std::same_as<void>; // From connection. Calls into application.
    { message_manager.receive_handshake(packet_buffer) } -> std::same_as<void>; // From connection. Calls into connection. Server only.
    { message_manager.send(std::move(application_data_buffer)) } -> std::same_as<void>; // From application. Calls into connection.
    { message_manager.send_handshake() } -> std::same_as<void>; // From connection. Calls into connection. Client only.
    { message_manager.request_missing_packets() } -> std::same_as<void>; // From connection. Calls into connection.
};

template <typename T>
concept Application_Type = requires(T application, std::span<const std::byte> message_payload) {
    { application.handle_payload(message_payload) } -> std::same_as<void>; // From message manager.
    { application.on_connect() } -> std::same_as<void>; // From message manager.
};

template <typename T>
concept Connection_Type = requires(T connection, std::span<const std::byte> packet_buffer, uint16_t connection_port, Connection_Settings connection_settings) {
    { connection.connected } -> std::same_as<bool &>;
    { connection.is_server } -> std::same_as<bool &>;
    { connection.start(connection_settings) } -> std::same_as<void>;
    { connection.connect_to_server(connection_port) } -> std::same_as<void>; // Client-only. The connection port is sent by the server.
    { connection.connect_to_client() } -> std::same_as<void>; // Server-only. The server should get the client's address using `recvfrom`.
    { connection.send(packet_buffer) } -> std::same_as<void>;
    { connection.send_handshake(packet_buffer) } -> std::same_as<void>;
    { connection.get_port() } -> std::same_as<uint16_t>;
};