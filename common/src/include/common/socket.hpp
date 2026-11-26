#pragma once

#include "base.hpp"

#include <common/log/log.hpp>

namespace lib {

namespace networking {

#if defined(_MSC_VER)
using base_type = w32::socket;
#else
using base_type = ndk::socket;
#endif

struct receive_state {
    sockaddr_in from_address;
    std::vector<std::byte> buffer = std::vector<std::byte>(PACKET_SIZE);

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

// Asynchronous IPv4 UDP only.
struct socket : base_type {
    socket() : base_type{ HINTS } {}

    socket(socket &&other) {
#if defined(_MSC_VER)
        if (pending_operation || other.pending_operation) {
            print_error("A socket is being moved while it has a pending operation");
            print_info("This is a Windows-only error as Windows requires stable pointers for OVERLAPPED structures");
            throw std::runtime_error("State invalidated");
        }
#endif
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
                throw std::runtime_error("receive called while not connected"); // Not an error but doesn't make any sense to do this (for now).
            }
            pending_operation = false;
            print_info("There was a pending operation on the socket");
            return base_type::get_overlapped_result(state);
        } else {
            auto opt = base_type::receive(state);
            if (opt) {
                print_info("There was no pending operation on the socket and the receive succeeded");
                return *opt;
            } else {
                print_info("There was no pending operation on the socket and the receive failed");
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
                throw std::runtime_error("receive_from called while connected"); // Not an error but doesn't make any sense to do this (for now).
            }
            std::span<std::byte> buffer = base_type::get_overlapped_result(state);
            pending_operation = false;
            return std::make_tuple(state.from_address, buffer);
        } else {
            if (auto opt = base_type::receive_from(state)) {
                pending_operation = false;
                return std::make_tuple(state.from_address, *opt);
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
        return state.event.base();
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

    receive_state state;
#if defined(_MSC_VER)
    bool pending_operation = false;
    bool bound = false;
    bool connected = false;
#endif
};

}

using socket = networking::socket;

}