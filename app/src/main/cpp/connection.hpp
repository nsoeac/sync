#pragma once

#include <pch.hpp>

static constexpr addrinfo HINTS = { .ai_family = AF_INET, .ai_socktype = SOCK_DGRAM, .ai_protocol = IPPROTO_UDP };

struct Receive_From_Resources {
    sockaddr_in address = {};
    socklen_t address_length = sizeof(address);
    std::vector<std::byte> buffer;

    Receive_From_Resources(size_t size) : buffer(size) {}
};

struct Broadcast {
    uint16_t port = 0;
    uint16_t mtu = 0;
};

using namespace std::chrono_literals;

struct Adapter {
    sockaddr_in address = {};
    sockaddr_in broadcast_address = {};
    uint16_t mtu = 0;
};

struct Connection {
    Connection(struct Message_Manager* message_manager);
    ~Connection();

    sockaddr_in address = {};
    void bind(sockaddr_in address);
    void connect(sockaddr_in peer_address, uint16_t mtu);
    void disconnect();
    void stop();
    void send(std::span<const std::byte> buffer);
private:
    void thread_function();
    void cleanup();
    void receive(std::span<const std::byte> buffer);

    std::mutex mutex;
    std::condition_variable cv;
    struct Message_Manager* message_manager = nullptr;
    int socket = -1;
    int epoll = -1;
    int stop_eventfd = -1;

    bool connected = false;
    std::thread thread;
    uint16_t mtu = 0;
    sockaddr_in peer_address = {};

    enum : uint32_t {
        EPOLL_EVENTFD_STOP = 1,
        EPOLL_SOCKET_IN,
    };
};

struct Connection_Manager {
    Connection_Manager(struct Message_Manager *message_manager);
    ~Connection_Manager();
    void send(std::span<const std::byte> packet_buffer);
    void connect(std::string_view port);
    bool connected = false;
    Connection connection;
private:
    void thread_function();
    void receive(Receive_From_Resources& resources);
    void connect_socket();
    struct Message_Manager *message_manager = nullptr;
    static constexpr std::chrono::milliseconds REQUEST_MISSING_PACKETS_PERIOD = 50ms;
    static constexpr std::chrono::seconds CONNECTION_COOLDOWN = 1s;
    static constexpr std::chrono::milliseconds BROADCAST_TIMER_PERIOD = 100ms;

    enum : uint32_t {
        EPOLL_EVENT_SHUTDOWN = 1,
        EPOLL_SOCKET_READABLE,
        EPOLL_TIMER_BROADCAST,
        EPOLL_TIMER_REQUEST_MISSING_PACKETS,
    };

    uint16_t port = 0;
    int socket = -1;
    int epoll = -1;
    int shutdown_eventfd = -1;
    int broadcast_timer = -1;
    int request_missing_packets_timer = -1;
    int connection_cooldown_timer = -1;

    Adapter adapter;
    std::thread thread;
    std::mutex send_mutex;

    void cleanup();
    sockaddr_in broadcast_address = {};
};