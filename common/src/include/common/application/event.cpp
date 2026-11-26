#include "event.hpp"

Connection_Ready::Connection_Ready(size_t connection_identifier, lib::socket &&socket) :
    connection_identifier{ connection_identifier },
    socket{ std::move(socket) } {}

Connection_Data::Connection_Data(size_t connection_identifier, std::vector<std::byte> &&buffer) :
    connection_identifier{ connection_identifier },
    buffer{ std::move(buffer) } {}

Connection_Timed_Out::Connection_Timed_Out(size_t connection_identifier) : connection_identifier{ connection_identifier } {}

Connection_Settings_Changed::Connection_Settings_Changed(bool can_connect_automatically) : can_connect_automatically{ can_connect_automatically } {}