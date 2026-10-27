#pragma once

#include "application/event.hpp"
#include "semaphore_queue.hpp"

static constexpr bool PRINT_CONNECTION_DEBUG_STRINGS = true;
static constexpr ADDRINFO HINTS = { .ai_family = AF_INET, .ai_socktype = SOCK_DGRAM, .ai_protocol = IPPROTO_UDP };
static constexpr SOCKADDR_IN NULL_ADDRESS = {};

struct Adapter_Info {
    sockaddr_in unicast_address;
    sockaddr_in broadcast_address;
};

[[nodiscard]] std::vector<Adapter_Info> get_adapter_infos();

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
    static DWORD thread_entry(LPVOID thread_parameter);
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
    w32::Receive_Resource resource{ receive_event };
    std::mutex send_mutex;

    std::array<HANDLE, 6> wait_objects{
        receive_event.base(),
        interrupt_socket_event.base(),
        heartbeat_timer.base(),
        peer_heartbeat_timer.base(),
        request_missing_packets_timer.base(),
    };

    Wrapper *wrapper = nullptr;

    sockaddr_in local_address = {};
    sockaddr_in remote_address = {};
    w32::socket socket{ HINTS, WSA_FLAG_OVERLAPPED };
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
    static DWORD thread_entry(LPVOID thread_parameter);
    void start(std::string_view port);
    w32::thread thread;
    Semaphore_Queue<Connection_Event, 64> events;
    void send(std::span<const std::byte> buffer);
private:
    enum Wait_Object {
        Receive_Event,
        Broadcast_Timer,
        Event,
        Stop_Event, // Not owned by this object.
    };

    w32::event receive_event{ true, false };
    w32::timer broadcast_timer{ false };
    w32::socket socket{ HINTS, WSA_FLAG_OVERLAPPED };
    w32::timer connection_cooldown_timer{ true };
    w32::Receive_Resource resource{ receive_event };
    std::mutex send_mutex;

    std::array<HANDLE, 4> wait_objects{
        receive_event.base(),
        broadcast_timer.base(),
        events.semaphore.base(),
    };

    Wrapper *wrapper = nullptr;

    w32::thread connection_thread;
    Adapter_Info adapter_info;
    uint16_t port = UINT16_MAX;

    bool can_connect_automatically = false;

    void connect();
    bool reset_connection_cooldown(); // Returns `true` if a previous cooldown wasn't active.
    void loop();
    void handle(std::span<const std::byte> buffer);
};