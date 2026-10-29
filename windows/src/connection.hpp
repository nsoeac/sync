#pragma once

#include "application/event.hpp"
#include "semaphore_queue.hpp"

static constexpr bool PRINT_CONNECTION_DEBUG_STRINGS = true;
static constexpr ADDRINFO HINTS = { .ai_family = AF_INET, .ai_socktype = SOCK_DGRAM, .ai_protocol = IPPROTO_UDP };
static constexpr SOCKADDR_IN NULL_ADDRESS = {};
static constexpr auto HEARTBEAT_PERIOD = 100ms;
static constexpr auto TIMEOUT_DURATION = 1s;

struct Connection {
    Connection(Wrapper *wrapper);
    void connect(sockaddr_in peer_address);
    void disconnect();

    enum class Status {
        Unbound,
        Listening,
        Connected,
    };

    void send(std::span<const std::byte> buffer);

    Status status();
    uint16_t local_port();
    static lib::threads::return_type thread_entry(lib::threads::argument_type thread_parameter);
private:
    enum Wait_Object {
        Receive_Event,
        Interrupt_Socket_Event,
        Heartbeat_Timer,
        Peer_Heartbeat_Timer, // When this timer is signalled, the connection has timed out as the peer has stopped responding.
        Request_Missing_Packets_Timer,
        Stop_Event, // Not owned by this object.
    };

    w32::event receive_event{ true, false };
    w32::event interrupt_socket_event{ false, false };
    w32::timer heartbeat_timer{ false };
    w32::timer peer_heartbeat_timer{ false };
    w32::timer request_missing_packets_timer{ false };
    std::mutex send_mutex;

    lib::socket socket{ HINTS };
    std::array<HANDLE, 6> wait_objects{
        socket.synchronisation_handle(),
        interrupt_socket_event.base(),
        heartbeat_timer.base(),
        peer_heartbeat_timer.base(),
        request_missing_packets_timer.base(),
    };

    Wrapper *wrapper = nullptr;

    sockaddr_in local_address = {};
    sockaddr_in remote_address = {};

    Status status_ = Status::Unbound;

    void bind();
    void prime();
    void handle(std::span<std::byte> buffer);
    void loop();
    void on_connected();
    void send_heartbeat();
};

struct Connection_Manager_Thread_Resources {
    std::mutex mutex;
    std::condition_variable cv;
    bool resources_used = false;
    struct Connection_Manager *connection_manager = nullptr;
    std::string_view port;
    w32::handle stop_event;
};

struct Connection_Manager {
    friend struct Connection;
    Connection_Manager(Wrapper *wrapper);
    Connection connection;
    static lib::threads::return_type thread_entry(lib::threads::argument_type thread_parameter);
    void start(std::string_view port);
    lib::thread thread;
    Semaphore_Queue<Connection_Event, 64> events;
    void send(std::span<const std::byte> buffer);
private:
    enum Wait_Object {
        Receive_Event,
        Broadcast_Timer,
        Event,
        Stop_Event, // Not owned by this object.
    };

    w32::timer broadcast_timer{ false };
    lib::socket socket{ HINTS };
    w32::timer connection_cooldown_timer{ true };
    std::mutex send_mutex;

    std::array<HANDLE, 4> wait_objects{
        socket.synchronisation_handle(),
        broadcast_timer.base(),
        events.semaphore.base(),
    };

    Wrapper *wrapper = nullptr;

    lib::thread connection_thread;
    uint16_t port = UINT16_MAX;
    sockaddr_in broadcast_address{};

    bool can_connect_automatically = false;

    void connect();
    bool reset_connection_cooldown(); // Returns `true` if a previous cooldown wasn't active.
    void loop();
    void handle(const sockaddr_in &address, std::span<const std::byte> buffer);
};