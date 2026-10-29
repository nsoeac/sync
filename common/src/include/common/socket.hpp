#pragma once

#if defined(_MSC_VER)
#include "win32/win32.hpp"
#else
#include "ndk/ndk.hpp"
#endif

namespace lib {

constexpr size_t PACKET_SIZE = 1'384;

#if defined(_MSC_VER)
using handle_type = HANDLE;
#else
using handle_type = int;
#endif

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
#else
    ndk::event_fd event{ false, 0 };
#endif
};

// Asynchronous IPv4 only.
struct socket : base_type {
    socket() = default;

    socket(const addrinfo &hints) : base_type{ hints } {}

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
            return base_type::get_overlapped_result(state);
        } else {
            auto opt = base_type::receive(state);
            if (opt) {
                pending_operation = false;
                return *opt;
            } else {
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
            return std::make_tuple(state.from_address, buffer);
        } else {
            auto opt = base_type::receive_from(state);
            if (opt) {
                pending_operation = false;
                return std::make_tuple(state.from_address, *opt);
            } else {
                pending_operation = true;
                return std::nullopt;
            }
        }
#else
        auto opt = base_type::receive_from(state);
        if (opt) {
            return std::make_tuple(state.from_address, *opt);
        } else {
            return std::nullopt;
        }
#endif
    }

    handle_type synchronisation_handle() const {
        return state.event.base();
    }
private:
    receive_state state;
#if defined(_MSC_VER)
    bool pending_operation = false;
    bool bound = false;
    bool connected = false;
#endif
};

}

using socket = networking::socket;

template <typename T>
std::span<const std::byte> wrap(const T &object) {
    std::span<const std::byte> span{ reinterpret_cast<const std::byte *>(&object), sizeof(object) };
    return span;
}

template <typename T>
std::span<std::byte> writable_wrap(T &object) {
    std::span<std::byte> span{ reinterpret_cast<std::byte *>(&object), sizeof(object) };
    return span;
}

}