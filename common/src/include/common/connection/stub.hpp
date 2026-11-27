#pragma once

#include <common/networking.hpp>
#include <common/log.hpp>
#include <common/networking.hpp>
#include <common/synchronisation.hpp>

namespace detail {

#if defined(_MSC_VER)
inline constexpr char STUB_MODULE_NAME[] = "Stub";
#else
inline constexpr char STUB_MODULE_NAME[] = "stub";
#endif

inline constexpr Log_Level STUB_LOG_LEVEL = Log_Level::Verbose;

[[nodiscard]] bool is_heartbeat(std::span<const std::byte> buffer);
void send_heartbeat(lib::socket &socket);

}

static constexpr std::chrono::milliseconds HEARTBEAT_PERIOD{ 100 };
static constexpr std::chrono::seconds TIMEOUT_DURATION{ 1 };

struct Stub : Module_Logger<detail::STUB_MODULE_NAME, detail::STUB_LOG_LEVEL> {
    enum class Status {
        // All nodes send Broadcast packets advertising the local port for Idle Stubs.
        Idle,
        // If this node's IP address is higher than the peer's, then this node has received a Broadcast and has responded with a Handshake packet.
        // A Handshake contains the peer's address and an Awaiting_Peer Stub's local port.
        // If this node's IP address is lower, then a Stub transitions to Awaiting_Peer if requested by a Handshake.
        // While Awaiting_Peer, Stubs send Heartbeat packets to one another.
        // An Awaiting_Peer Stub becomes Idle if TIMEOUT_DURATION passes without receiving anything.
        Awaiting_Peer,
        // When a Heartbeat is received for a Stub, it transitions to Connected and the socket is handed to the consumer.
        // Connected Stubs are used to prevent making a connection to the same node multiple times.
        // When a Connection is destroyed, the Stub is transitioned back to Idle and the socket is returned.
        Connected,
    };

    struct Idle_State {
        uint16_t local_port;
        Idle_State(uint16_t local_port);
    };

    struct Awaiting_Peer_State {
        std::chrono::steady_clock::time_point connected_time;
        lib::repeater heartbeat_repeater;
        sockaddr_in peer_address;
        uint16_t local_port;
        Awaiting_Peer_State(const sockaddr_in &peer_address, uint16_t local_port);
        // The provisional connection becomes stale if we don't receive anything after some amount of time.
        bool stale() const;
    };

    struct Connected_State {
        sockaddr_in local_socket_address;
        sockaddr_in peer_socket_address;
        Connected_State(sockaddr_in local_socket_address, sockaddr_in peer_socket_address);
    };

    Stub(const sockaddr_in &local_address);
    void to_awaiting_peer(const sockaddr_in &peer_address);
    void to_idle_from_awaiting_peer();
    void to_idle_from_connected(lib::socket &&socket);
    lib::socket to_connected();
    void send_heartbeat();
    bool try_receive();
    bool stale() const;
    bool idle() const;
    bool associated_with(const in_addr &address) const;
    bool connected_to(const in_addr &address) const;
    const lib::socket &get_socket() const;
    const lib::repeater &get_heartbeat_repeater() const;
    uint16_t local_port() const;
    lib::handle_type get_socket_synchronisation_handle() const;

    constexpr std::format_context::iterator format(std::format_context &context) const {
        std::format_to(context.out(), "Stub{{ status: {}, ", stringify_status());

        if (std::holds_alternative<Idle_State>(state)) {
            const auto &current_state = std::get<Idle_State>(state);
            std::format_to(context.out(), "Idle{{ local_port: {} }}", current_state.local_port);
        } else if (std::holds_alternative<Awaiting_Peer_State>(state)) {
            const auto &current_state = std::get<Awaiting_Peer_State>(state);
            std::format_to(context.out(), "Awaiting_Peer{{ connected_time: {}, peer_address: {}, local_port: {} }}", current_state.connected_time.time_since_epoch(), current_state.peer_address, current_state.local_port);
        } else if (std::holds_alternative<Connected_State>(state)) {
            const auto &current_state = std::get<Connected_State>(state);
            std::format_to(context.out(), "Connected{{ local_address: {}, remote_address: {} }}", current_state.local_socket_address, current_state.peer_socket_address);
        } else if (std::holds_alternative<std::monostate>(state)) {
            std::format_to(context.out(), "INVALID STATE");
        }

        return std::format_to(context.out(), " }}");
    }

    constexpr std::string_view stringify_status() const {
        using enum Status;
        switch (status) {
        case Idle: return "Idle";
        case Awaiting_Peer: return "Awaiting_Peer";
        case Connected: return "Connected";
        default: return "UNIDENTIFIED STATUS";
        }
    }
private:
    Status status = Status::Idle;
    lib::socket socket;
    std::variant<std::monostate, Idle_State, Awaiting_Peer_State, Connected_State> state;
    void set_idle_state();
};

template <>
struct std::formatter<Stub> {
    constexpr std::format_parse_context::const_iterator parse(std::format_parse_context &context) {
        return context.begin();
    }

    constexpr std::format_context::iterator format(const Stub &stub, std::format_context &context) const {
        return stub.format(context);
    }
};