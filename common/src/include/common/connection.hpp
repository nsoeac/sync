#pragma once

#include "base.hpp"

struct Adapter_Info {
    sockaddr_in unicast;
    sockaddr_in broadcast;
    Adapter_Info(sockaddr_in unicast, sockaddr_in broadcast);
};

struct Broadcast {
    uint16_t port = 0; // In host byte-order.
    uint16_t mtu = 0;
    Broadcast(std::span<const std::byte> buffer);
    Broadcast(uint16_t port, uint16_t mtu);
};

struct Handshake_Broadcast {
    uint16_t port;
    uint16_t mtu;
    uint8_t octets[4];
    Handshake_Broadcast(std::span<const std::byte> buffer);
    Handshake_Broadcast(const sockaddr_in &socket_local_address, uint16_t mtu);
    sockaddr_in address() const;
};

struct Acknowledgement_Packet {
    uint8_t acknowledgement = 1;
};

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

[[nodiscard]] Adapter_Info get_adapter_info();
[[nodiscard]] bool is_broadcast(std::span<const std::byte> buffer);
[[nodiscard]] bool is_handshake_broadcast(std::span<const std::byte> buffer);
[[nodiscard]] bool is_acknowledgement_packet(std::span<const std::byte> buffer);
[[nodiscard]] bool is_heartbeat(std::span<const std::byte> buffer);
[[nodiscard]] std::strong_ordering operator<=>(const sockaddr_in &left, const sockaddr_in &right);
[[nodiscard]] bool operator==(const sockaddr_in &left, const sockaddr_in &right);