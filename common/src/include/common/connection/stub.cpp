#include "stub.hpp"

#include <common/networking.hpp>
#include <common/wait_pool.hpp>

namespace detail {

[[nodiscard]] bool is_heartbeat(std::span<const std::byte> buffer) {
    return (buffer.size() == 8) && std::ranges::all_of(buffer, [](uint8_t value) { return value == UINT8_MAX; }, [](std::byte byte) { return std::to_integer<uint8_t>(byte); });
}

void send_heartbeat(lib::socket &socket) {
    static constexpr uint64_t HEARTBEAT = UINT64_MAX;
    socket.send(lib::wrap(HEARTBEAT));
}

}

Stub::Idle_State::Idle_State(uint16_t local_port) : local_port{ local_port } {}

Stub::Awaiting_Peer_State::Awaiting_Peer_State(const sockaddr_in &peer_address, uint16_t local_port) :
    connected_time{ std::chrono::steady_clock::now() },
    peer_address{ peer_address },
    local_port{ local_port } {
    heartbeat_repeater.arm(HEARTBEAT_PERIOD);
}

bool Stub::Awaiting_Peer_State::stale() const {
    auto duration = std::chrono::steady_clock::now() - connected_time;
    return duration > TIMEOUT_DURATION;
}

Stub::Connected_State::Connected_State(sockaddr_in local_socket_address, sockaddr_in peer_socket_address) :
    local_socket_address{ local_socket_address },
    peer_socket_address{ peer_socket_address } {}

Stub::Stub(const sockaddr_in &local_address) {
    socket.bind(local_address);
    print_warn("Stub created and bound to {}", socket.local_address());
    set_idle_state();
}

void Stub::to_awaiting_peer(const sockaddr_in &peer_address) {
    if (status != Status::Idle) {
        throw std::runtime_error("Can't connect when not idle");
    }

    const Idle_State &idle_state = std::get<Idle_State>(state);

    socket.connect(peer_address);

    print_warn("Stub connected to {} and awaiting peer", socket.remote_address());

    status = Status::Awaiting_Peer;
    state = Awaiting_Peer_State{ peer_address, idle_state.local_port };
}

void Stub::to_idle_from_awaiting_peer() {
    if (status != Status::Awaiting_Peer) {
        throw std::runtime_error("Invalid state for going to idle from Awaiting_Peer");
    }

    print_debug("Setting status to idle from Awaiting_Peer: {}", *this);

    // We don't need to do anything special - we don't expect sockets to listen while idle.
    status = Status::Idle;
    set_idle_state();
}

void Stub::to_idle_from_connected(lib::socket &&returned_socket) {
    if (status != Status::Connected) {
        throw std::runtime_error("Invalid state for going to idle from Connected");
    }

    print_debug("Setting status to idle from Connected: {}", *this);

    status = Status::Idle;
    socket = std::move(returned_socket);
    set_idle_state();
}

bool Stub::stale() const {
    switch (status) {
    case Status::Awaiting_Peer: {
        const Stub::Awaiting_Peer_State &awaiting_peer_state = std::get<Stub::Awaiting_Peer_State>(state);
        return awaiting_peer_state.stale();
    }
    default: {
        return false;
    }
    }
}

bool Stub::idle() const {
    switch (status) {
    case Status::Idle:
        return true;
    case Status::Awaiting_Peer:
    case Status::Connected:
        return false;
    default: {
        throw std::runtime_error("Unexpected status");
    }
    }
}

bool Stub::associated_with(const in_addr &address) const {
    switch (status) {
    case Status::Idle: {
        return false;
    }
    case Status::Awaiting_Peer: {
        const Stub::Awaiting_Peer_State &awaiting_peer_state = std::get<Stub::Awaiting_Peer_State>(state);
        return awaiting_peer_state.peer_address.sin_addr == address;
    }
    case Status::Connected: {
        const Stub::Connected_State &connected_state = std::get<Stub::Connected_State>(state);
        return connected_state.peer_socket_address.sin_addr == address;
    }
    default: {
        throw std::runtime_error("Unexpected status");
    }
    }
}

bool Stub::connected_to(const in_addr &address) const {
    switch (status) {
    case Status::Idle:
    case Status::Awaiting_Peer: {
        return false;
    }
    case Status::Connected: {
        const Stub::Connected_State &connected_state = std::get<Stub::Connected_State>(state);
        return connected_state.peer_socket_address.sin_addr == address;
    }
    default: {
        throw std::runtime_error("Unexpected status");
    }
    }
}

const lib::socket &Stub::get_socket() const {
    switch (status) {
    case Status::Idle: {
    case Status::Awaiting_Peer: {
        return socket;
    }
    case Status::Connected: {
        throw std::runtime_error("Can't get socket for connected stub");
    }
    default: {
        throw std::runtime_error("Unexpected status");
    }
    }
    }
}

const lib::repeater &Stub::get_heartbeat_repeater() const {
    const auto &current_state = std::get<Awaiting_Peer_State>(state);
    return current_state.heartbeat_repeater;
}

void Stub::send_heartbeat() {
    print_debug("Sending heartbeat");
    assert(status == Status::Awaiting_Peer);
    auto &current_state = std::get<Awaiting_Peer_State>(state);
    current_state.heartbeat_repeater.reset();
    detail::send_heartbeat(socket);
}

uint16_t Stub::local_port() const {
    switch (status) {
    case Status::Idle: {
        const Idle_State &current_state = std::get<Idle_State>(state);
        return current_state.local_port;
    }
    case Status::Awaiting_Peer: {
        const Awaiting_Peer_State &current_state = std::get<Awaiting_Peer_State>(state);
        return current_state.local_port;
    }
    case Status::Connected:
    default: {
        throw std::runtime_error("Invalid status for getting local port");
    }
    }
}

lib::socket Stub::to_connected() {
    status = Status::Connected;
    state = Connected_State{ socket.local_address(), socket.remote_address() }; // Disables the heartbeat timer.

    return std::move(socket);
}

lib::handle_type Stub::get_socket_synchronisation_handle() const {
    return lib::get_handle(socket);
}

bool Stub::try_receive() {
    if (auto opt = socket.receive()) {
        std::span<const std::byte> payload = opt.value();
        if (detail::is_heartbeat(payload)) {
            return true;
        } else {
            print_warn("Ignoring {}-byte non-heartbeat payload from {}", payload.size(), socket.remote_address());
            return false;
        }
    } else {
        return false;
    }
}

void Stub::set_idle_state() {
    uint16_t local_port = ntohs(socket.local_address().sin_port);
    state = Idle_State{ local_port };
}