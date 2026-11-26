#pragma once

#include <common/socket.hpp>
#include <common/log/log.hpp>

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
private:
    static constexpr std::chrono::seconds TIMEOUT_PERIOD{ 1 };
    Status status = Status::Idle;
    lib::socket socket;
    std::variant<std::monostate, Idle_State, Awaiting_Peer_State, Connected_State> state;
    void set_idle_state();
};