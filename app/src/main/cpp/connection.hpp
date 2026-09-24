#pragma once

#include <sys/types.h>
#include <sys/socket.h>
#include <netdb.h>
#include <netinet/in.h>
#include <unistd.h>
#include <sys/epoll.h>
#include <byteswap.h>
#include <arpa/inet.h>
#include <sys/eventfd.h>
#include <sys/timerfd.h>
#include <ifaddrs.h>

#include <vector>
#include <span>
#include <thread>

static constexpr addrinfo HINTS = { .ai_family = AF_INET, .ai_socktype = SOCK_DGRAM, .ai_protocol = IPPROTO_UDP };

struct Receive_From_Resources {
    sockaddr_in address = {};
    socklen_t address_length = sizeof(address);
    std::vector<std::byte> buffer;

    Receive_From_Resources(size_t size) : buffer(size), size(size) {}

    void reset() {
        address = {};
        address_length = sizeof(address);
        buffer.clear();
        buffer.resize(size);
    }
private:
    size_t size = -1;
};

struct Broadcast {
    uint16_t port = 0; // In host byte-order.
    uint16_t mtu = 0;
};

using namespace std::chrono_literals;

struct Connection {
    Connection(struct Message_Manager* message_manager, struct Connection_Manager* connection_manager);
    ~Connection();

    sockaddr_in address = {};
    void bind(uint16_t mtu);
    void connect(sockaddr_in peer_address, uint16_t mtu);
    void disconnect();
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
    void thread_function();
    void cleanup();
    void do_recv(Receive_From_Resources& resources);
    void do_recvfrom(Receive_From_Resources& resources);
    void receive(std::vector<std::byte>& buffer);

    std::mutex send_mutex;
    std::thread thread;

    struct Message_Manager* message_manager = nullptr;
    struct Connection_Manager* connection_manager = nullptr;
    uint16_t mtu = 0;
    sockaddr_in peer_address = {};

    int socket = -1;
    int epoll = -1;
    int stop_eventfd = -1;
    int interrupt_socket_eventfd = -1;
    int heartbeat_timerfd = -1;
    int peer_heartbeat_timerfd = -1;

    static constexpr std::chrono::milliseconds HEARTBEAT_PERIOD = 1000ms;
    static constexpr std::chrono::seconds TIMEOUT_PERIOD = 5s;

    enum : uint32_t {
        EPOLL_EVENTFD_STOP = 1,
        EPOLL_SOCKET_IN,
        EPOLL_EVENTFD_INTERRUPT_SOCKET,
        EPOLL_TIMERFD_HEARTBEAT,
        EPOLL_TIMERFD_PEER_HEARTBEAT,
    };
};

struct Connection_Manager {
    friend struct Connection;
    Connection_Manager(struct Message_Manager *message_manager);
    ~Connection_Manager();
    void send(std::span<const std::byte> packet_buffer);
    void connect(std::string_view port);
    bool connected() const;
    Connection connection;
private:
    bool reset_connection_cooldown(); // Returns `false` if the previous cooldown hadn't expired.
    void thread_function();
    void receive(Receive_From_Resources& resources);
    void connect_socket();
    void cleanup();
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

    sockaddr_in address = {};
    sockaddr_in broadcast_address = {};
    uint16_t mtu = 0;
    std::thread thread;
    std::mutex send_mutex;
};