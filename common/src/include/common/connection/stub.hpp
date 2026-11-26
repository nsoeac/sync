#pragma once

#include <common/socket.hpp>
#include <common/log/log.hpp>
#include <common/networking.hpp>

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

struct Stub : Module_Logger<detail::STUB_MODULE_NAME, detail::STUB_LOG_LEVEL> {
    enum class Status {
        Idle,
        // This node has a higher IP address than peer_address and has connected socket to a peer's socket and notified the peer.
        // The peer responds by sending a packet to this socket. On receipt, this connection is no longer a stub.
        Awaiting_Peer,
        // The socket is connected to another socket which is connected to it. Its handle has been duplicated and given to a consumer.
        // The socket is invalid in this state and its local and peer socket addresses are stored in state.
        Connected,
    };

    struct Idle_State {
        uint16_t local_port;
        Idle_State(uint16_t local_port);
    };

    struct Awaiting_Peer_State {
        std::chrono::steady_clock::time_point connected_time;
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
    void connect(const sockaddr_in &peer_address);
    void disconnect();
    bool stale() const;
    bool can_connect() const;
    bool associated_with(const in_addr &address) const;
    bool connected_to(const in_addr &address) const;
    sockaddr_in local_address() const;
    sockaddr_in remote_address() const;
    void send_heartbeat();
    bool try_receive();
    uint16_t local_port() const;
    lib::socket mark_connected_and_get_socket();
    lib::handle_type socket_synchronisation_handle();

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
    static constexpr std::chrono::seconds TIMEOUT_PERIOD{ 1 };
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