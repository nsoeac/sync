#pragma once

#include "base.hpp"

struct Adapter_Info {
    sockaddr_in unicast;
    sockaddr_in broadcast;
    Adapter_Info(sockaddr_in unicast, sockaddr_in broadcast);
};

[[nodiscard]] Adapter_Info get_adapter_info();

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
    uint8_t octets[4];

    Handshake_Broadcast(std::span<const std::byte> buffer) {
        assert(buffer.size() == sizeof(Handshake_Broadcast));
        std::memcpy(this, buffer.data(), sizeof(Handshake_Broadcast));
    }

    Handshake_Broadcast(const sockaddr_in &socket_local_address, uint16_t mtu) : mtu(mtu) {
        port = ntohs(socket_local_address.sin_port);
        std::memcpy(octets, &socket_local_address.sin_addr, sizeof(octets));
    }

    sockaddr_in address() const {
        sockaddr_in address{};
        address.sin_family = AF_INET;
        address.sin_port = htons(port);
        static_assert(sizeof(address.sin_addr) == sizeof(octets));
        std::memcpy(&address.sin_addr, octets, sizeof(octets));
        return address;
    }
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

std::strong_ordering operator<=>(const sockaddr_in &left, const sockaddr_in &right);
bool operator==(const sockaddr_in &left, const sockaddr_in &right);

template <>
struct std::formatter<sockaddr_in> {
    constexpr auto parse(auto &context) {
        return context.begin();
    }

    auto format(const sockaddr_in &address, auto &context) const {
        static_assert(sizeof(address.sin_addr) == 4);
        std::span<const uint8_t> octets{ reinterpret_cast<const uint8_t *>(&address.sin_addr), sizeof(address.sin_addr) };
        return std::format_to(context.out(), "{}.{}.{}.{}:{}", octets[0], octets[1], octets[2], octets[3], ntohs(address.sin_port));
    }
};