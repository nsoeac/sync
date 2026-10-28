#pragma once

#include "declaration.hpp"

#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wmissing-designated-field-initializers"
static constexpr addrinfo HINTS = { .ai_family = AF_INET, .ai_socktype = SOCK_DGRAM, .ai_protocol = IPPROTO_UDP };
#pragma clang diagnostic pop

using namespace std::chrono_literals;

static constexpr auto TIME_BETWEEN_HEARTBEATS = 50ms;
static constexpr auto TIMEOUT_DURATION = 1s;

struct Connection {
    Connection(Wrapper *wrapper);

    sockaddr_in address = {};
    void bind();
    void connect(sockaddr_in peer_address);
    void stop();
    void send(std::span<const std::byte> buffer);
    void send_heartbeat();

    enum class Status {
        Unbound,
        Listening,
        Connected,
    };

    Status status = Status::Unbound;

    std::mutex connection_state_mutex;
private:
    static void *thread_entry(void *connection);
    void loop();
    void prime();
    void handle(std::span<std::byte> buffer);
    void disconnect();
    void on_connected();

    ndk::Receive_Resource resource;

    std::mutex send_mutex;
    lib::thread thread;

    Wrapper *wrapper = nullptr;
    sockaddr_in peer_address = {};

    ndk::socket socket{ HINTS };
    ndk::epoll epoll{ 0 };
    ndk::event_fd stop_eventfd{ 0, 0 };
    ndk::event_fd interrupt_socket_eventfd{ 0, 0 };
    ndk::timer_fd heartbeat_timerfd{ CLOCK_MONOTONIC, TFD_NONBLOCK };
    ndk::timer_fd peer_heartbeat_timerfd{ CLOCK_MONOTONIC, TFD_NONBLOCK };
    ndk::timer_fd request_missing_packets_timer{ CLOCK_MONOTONIC, TFD_NONBLOCK };

    enum : uint32_t {
        EPOLL_EVENTFD_STOP = 1,
        EPOLL_SOCKET_IN,
        EPOLL_EVENTFD_INTERRUPT_SOCKET,
        EPOLL_TIMERFD_HEARTBEAT,
        EPOLL_TIMERFD_PEER_HEARTBEAT,
        EPOLL_TIMERFD_REQUEST_MISSING_PACKETS,
    };
};

struct Connection_Manager {
private:
    Wrapper *wrapper = nullptr;
public:
    friend struct Connection;
    Connection_Manager(Wrapper *wrapper);
    void send(std::span<const std::byte> packet_buffer);
    void connect(std::string_view port);
    bool connected() const;
    Connection connection;
private:
    bool reset_connection_cooldown(); // Returns `false` if the previous cooldown hadn't expired.
    void loop();
    static void *thread_entry(void *connection_manager);
    void receive(std::span<std::byte> buffer);
    void connect_socket();
    static constexpr std::chrono::milliseconds REQUEST_MISSING_PACKETS_PERIOD = 50ms;
    static constexpr std::chrono::seconds CONNECTION_COOLDOWN = 1s;
    static constexpr std::chrono::milliseconds BROADCAST_TIMER_PERIOD = 100ms;

    enum : uint32_t {
        EPOLL_EVENT_SHUTDOWN = 1,
        EPOLL_SOCKET_READABLE,
        EPOLL_TIMER_BROADCAST,
    };

    ndk::Receive_Resource resource;

    uint16_t port = 0;
    ndk::socket socket{ HINTS };
    ndk::epoll epoll{ 0 };
    ndk::event_fd stop_event{ 0, 0 };
    ndk::timer_fd broadcast_timer{ CLOCK_MONOTONIC, TFD_NONBLOCK };
    ndk::timer_fd connection_cooldown_timer{ CLOCK_MONOTONIC, TFD_NONBLOCK };

    sockaddr_in address = {};
    sockaddr_in broadcast_address = {};
    lib::thread thread;
    std::mutex send_mutex;
};