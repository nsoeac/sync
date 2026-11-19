#pragma once

[[nodiscard]] std::strong_ordering operator<=>(const sockaddr_in &left, const sockaddr_in &right);
[[nodiscard]] bool operator==(const sockaddr_in &left, const sockaddr_in &right);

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

struct Adapter_Info {
    sockaddr_in unicast;
    sockaddr_in broadcast;
    Adapter_Info(sockaddr_in unicast, sockaddr_in broadcast);
};

[[nodiscard]] Adapter_Info get_adapter_info();