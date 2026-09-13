#pragma once

#include <span>

template <typename T>
concept Application_Type = requires(T application, std::span<const std::byte> message_payload) {
    { application.handle_payload(message_payload) } -> std::same_as<void>;
    { application.on_connect() } -> std::same_as<void>;
};

template <typename T>
concept Connection_Type = requires(T connection, std::span<const std::byte> packet_buffer, uint16_t port) {
    { connection.send(packet_buffer) } -> std::same_as<void>;
    { connection.get_port() } -> std::same_as<uint16_t>;
    { connection.connect(port) } -> std::same_as<void>;
};