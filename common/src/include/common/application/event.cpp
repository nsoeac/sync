#include "event.hpp"

Connection_Ready::Connection_Ready(struct Connection_Manager &manager, Connection_ID id, lib::socket &&socket) :
    manager{ manager },
    id{ id },
    socket{ std::move(socket) } {}

Connection_Data::Connection_Data(Connection_ID id, std::vector<std::byte> &&buffer) :
    id{ id },
    buffer{ std::move(buffer) } {}

Disconnected_Internal::Disconnected_Internal(Connection_ID id, lib::socket &&socket) :
    id{ id },
    socket{ std::move(socket) } {}

Connection_Settings_Changed::Connection_Settings_Changed(bool can_connect_automatically) : can_connect_automatically{ can_connect_automatically } {}