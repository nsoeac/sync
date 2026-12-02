#include "event.hpp"

#include <common/message_manager/message_manager.hpp>

Connection_ID::Connection_ID(size_t id) : id{ id } {}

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

namespace Stream {

Descriptor::Descriptor(Connection_ID connection_id, lib::mm::Message_ID message_id) :
    connection_id{ connection_id },
    message_id{ message_id } {}

Descriptor::Descriptor(const Inbound &inbound) :
    connection_id{ inbound.manager.id() },
    message_id{ inbound.message.index } {}

std::strong_ordering Descriptor::operator<=>(const Descriptor &other) const {
    if (connection_id.id < other.connection_id.id) {
        return std::strong_ordering::less;
    } else if (connection_id.id == other.connection_id.id) {
        return message_id <=> other.message_id;
    } else {
        return std::strong_ordering::greater;
    }
}

Consumed::Consumed(Connection_ID connection_id, lib::mm::Message_ID message_id, lib::mm::Packet_Index packet_index) :
    Descriptor{ connection_id, message_id },
    packet_index{ packet_index } {}

Updated::Updated(Connection_ID connection_id, lib::mm::Message_ID message_id, uint64_t packet_count, lib::mm::Packet_Index packet_index) :
    Descriptor{ connection_id, message_id },
    packet_count{ packet_count },
    packet_index{ packet_index } {}

Inbound::Inbound(lib::mm::Message_Manager &manager, lib::mm::Inbound::Stream &message) :
    manager{ manager },
    message{ message } {}

}