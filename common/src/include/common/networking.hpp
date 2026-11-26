#pragma once

#include <common/base.hpp>

[[nodiscard]] std::strong_ordering operator<=>(const in_addr &, const in_addr &);
[[nodiscard]] bool operator==(const in_addr &, const in_addr &);
[[nodiscard]] bool operator==(const sockaddr_in &, const sockaddr_in &);
[[nodiscard]] sockaddr_in make_sockaddr_in(const in_addr &address, uint16_t port);
[[nodiscard]] std::array<uint8_t, 4> as_octets(const in_addr &address);

template <>
struct std::formatter<in_addr> {
    constexpr auto parse(auto &context) {
        return context.begin();
    }

    constexpr auto format(const in_addr &address, auto &context) const {
        std::array<uint8_t, 4> octets = as_octets(address);
        return std::format_to(context.out(), "{}.{}.{}.{}", octets[0], octets[1], octets[2], octets[3]);
    }
};

template <>
struct std::formatter<sockaddr_in> {
    constexpr std::format_parse_context::const_iterator parse(std::format_parse_context &context) {
        return context.begin();
    }

    constexpr std::format_context::iterator format(const sockaddr_in &socket_address, std::format_context &context) const {
        return std::format_to(context.out(), "{}:{}", socket_address.sin_addr, ntohs(socket_address.sin_port));
    }
};

struct Adapter_Info {
    sockaddr_in unicast;
    sockaddr_in broadcast;
    Adapter_Info(sockaddr_in unicast, sockaddr_in broadcast);
};

[[nodiscard]] Adapter_Info get_adapter_info();