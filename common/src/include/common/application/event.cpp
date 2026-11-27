#include "event.hpp"

Connection_Ready::Connection_Ready(struct Connection_Manager &manager, size_t connection_identifier, lib::socket &&socket) :
    manager{ manager },
    connection_identifier{ connection_identifier },
    socket{ std::move(socket) } {}

Connection_Data::Connection_Data(size_t connection_identifier, std::vector<std::byte> &&buffer) :
    connection_identifier{ connection_identifier },
    buffer{ std::move(buffer) } {}

Disconnected_Internal::Disconnected_Internal(size_t connection_identifier, lib::socket &&socket) :
    connection_identifier{ connection_identifier },
    socket{ std::move(socket) } {}

Disconnected::Disconnected(size_t connection_identifier) :
    connection_identifier{ connection_identifier } {}

Connection_Settings_Changed::Connection_Settings_Changed(bool can_connect_automatically) : can_connect_automatically{ can_connect_automatically } {}