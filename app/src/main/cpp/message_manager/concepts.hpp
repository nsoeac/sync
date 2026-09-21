#pragma once

#include "types.hpp"

#include <span>
#include <vector>

template <typename T>
concept Message_Manager_Type = requires(T message_manager, std::span<const std::byte> buffer) {
    { message_manager.receive(buffer) } -> std::same_as<void>; // From connection.
    { message_manager.send(buffer) } -> std::same_as<void>; // From application.
    { message_manager.on_connect() } -> std::same_as<void>; // From connection.
};

template <typename T>
concept Application_Type = requires(T application, std::span<const std::byte> buffer) {
    { application.receive(buffer) } -> std::same_as<void>; // From message manager.
    { application.on_connect() } -> std::same_as<void>; // From message manager.
};

template <typename T>
concept Connection_Type = requires(T connection, std::span<const std::byte> buffer) {
    { connection.send(buffer) } -> std::same_as<void>; // From message manager.
};