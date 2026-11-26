#pragma once

#include <common/base.hpp>
#include <common/log.hpp>
#include <common/container.hpp>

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

namespace lib {

namespace networking {

#if defined(_MSC_VER)
using base_type = w32::socket;
#else
using base_type = ndk::socket;
#endif

struct receive_state {
    sockaddr_in from_address;
    lib::inplace_vector<std::byte, PACKET_SIZE> buffer;

#if defined(_MSC_VER)
    w32::event event{ true, false };
    OVERLAPPED overlapped;
    INT address_length;

    void reset() {
        overlapped = {};
        overlapped.hEvent = event.base();

        address_length = sizeof(from_address);
    }
#endif
};

namespace detail {

#if defined(_MSC_VER)
inline constexpr char SOCKET_MODULE_NAME[] = "Socket";
#else
inline constexpr char SOCKET_MODULE_NAME[] = "sync.socket";
#endif

inline constexpr Log_Level SOCKET_LOG_LEVEL{ Log_Level::Debug };

}

// Asynchronous IPv4 UDP only.
struct socket : base_type, Module_Logger<detail::SOCKET_MODULE_NAME, detail::SOCKET_LOG_LEVEL> {
    socket() : base_type{ HINTS } {}

    socket(socket &&other) {
        *this = std::move(other);
    }

    socket &operator=(socket &&) = default;

    void connect(const sockaddr_in &address) {
        base_type::connect(address);
#if defined(_MSC_VER)
        bound = true;
        connected = true;
#endif
    }

    void bind(const sockaddr_in &address) {
        base_type::bind(address);
#if defined(_MSC_VER)
        bound = true;
#endif
    }

    [[nodiscard]] std::optional<std::span<std::byte>> receive() {
#if defined(_MSC_VER)
        if (pending_operation) {
            if (!connected) {
                // Not an error but doesn't make any sense to do this (for now).
                throw std::runtime_error("receive called while not connected");
            }
            pending_operation = false;
            print_verbose("There was a pending operation on the socket");
            return base_type::get_overlapped_result(*state);
        } else {
            auto opt = base_type::receive(*state);
            if (opt) {
                print_verbose("There was no pending operation on the socket and the receive succeeded");
                return *opt;
            } else {
                print_verbose("There was no pending operation on the socket and the receive failed");
                pending_operation = true;
                return std::nullopt;
            }
        }
#else
        return base_type::receive(state);
#endif
    }

    [[nodiscard]] std::optional<std::tuple<sockaddr_in, std::span<std::byte>>> receive_from() {
#if defined(_MSC_VER)
        if (pending_operation) {
            if (connected) {
                throw std::runtime_error("receive_from called while connected");
            }
            std::span<std::byte> buffer = base_type::get_overlapped_result(*state);
            pending_operation = false;
            return std::make_tuple(state->from_address, buffer);
        } else {
            if (auto opt = base_type::receive_from(*state)) {
                pending_operation = false;
                return std::make_tuple(state->from_address, *opt);
            } else {
                pending_operation = true;
                return std::nullopt;
            }
        }
#else
        if (auto opt = base_type::receive_from(state)) {
            return std::make_tuple(state.from_address, *opt);
        } else {
            return std::nullopt;
        }
#endif
    }

    handle_type synchronisation_handle() const {
#if defined(_MSC_VER)
        return state->event.base();
#else
        return base();
#endif
    }

    void cancel() {
#if defined(_MSC_VER)
        base_type::cancel();
        pending_operation = false;
#endif
    }
private:
#if !defined(_MSC_VER)
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wmissing-designated-field-initializers"
#endif
    static constexpr addrinfo HINTS = { .ai_family = AF_INET, .ai_socktype = SOCK_DGRAM, .ai_protocol = IPPROTO_UDP };
#if !defined(_MSC_VER)
#pragma clang diagnostic pop
#endif

#if defined(_MSC_VER)
    // So we don't have to worry about moving and cancelling I/O and OVERLAPPED's address.
    std::unique_ptr<receive_state> state = std::make_unique<receive_state>();
    bool pending_operation = false;
    bool bound = false;
    bool connected = false;
#else
    receive_state state;
#endif
};

}

using socket = networking::socket;

}