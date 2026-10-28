#pragma once

struct Broadcast {
    uint16_t port = 0; // In host byte-order.
    uint16_t mtu = 0;

    Broadcast(std::span<const std::byte> buffer) {
        assert(buffer.size() == sizeof(Broadcast));
        std::memcpy(this, buffer.data(), sizeof(Broadcast));
    }

    Broadcast(uint16_t port, uint16_t mtu) : port(port), mtu(mtu) {}
};

inline bool is_broadcast(std::span<const std::byte> buffer) {
    return buffer.size() == sizeof(Broadcast);
}

struct Handshake_Broadcast {
    uint16_t port;
    uint16_t mtu;
    uint8_t address[4];

    Handshake_Broadcast(std::span<const std::byte> buffer) {
        assert(buffer.size() == sizeof(Handshake_Broadcast));
        std::memcpy(this, buffer.data(), sizeof(Handshake_Broadcast));
    }

    Handshake_Broadcast(uint16_t port, uint16_t mtu, uint32_t address) : port(port), mtu(mtu) {
        static_assert(sizeof(this->address) == sizeof(address));
        std::memcpy(this->address, &address, sizeof(address));
    }

    Handshake_Broadcast(uint16_t port, uint16_t mtu, uint8_t octet_1, uint8_t octet_2, uint8_t octet_3, uint8_t octet_4) : port(port), mtu(mtu), address{ octet_1, octet_2, octet_3, octet_4 } {}
};

inline bool is_handshake_broadcast(std::span<const std::byte> buffer) {
    return buffer.size() == sizeof(Handshake_Broadcast);
}

struct Acknowledgement_Packet {
    uint8_t acknowledgement = 1;
};

inline bool is_acknowledgement_packet(std::span<const std::byte> buffer) {
    return (buffer.size() == sizeof(Acknowledgement_Packet)) && (std::to_integer<uint8_t>(buffer[0]) == 1);
}

inline bool is_heartbeat(std::span<const std::byte> buffer) {
    return (buffer.size() == 8) && std::ranges::all_of(buffer, [](uint8_t value) { return value == UINT8_MAX; }, [](std::byte byte) { return std::to_integer<uint8_t>(byte); });
}