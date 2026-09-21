#pragma once

#include "utility.hpp"
#include "message_manager/types.hpp"

#include <arpa/inet.h>

#include <sys/epoll.h>
#include <sys/eventfd.h>
#include <sys/socket.h>
#include <sys/timerfd.h>

#include <semaphore.h>

#include <linux/in.h>

#include <netdb.h>

#include <unistd.h>

#include <net/if.h>

#include <ifaddrs.h>

#include <thread>
#include <span>
#include <algorithm>
#include <bit>
#include <numeric>
#include <cassert>
#include <chrono>

struct Receive_From_Resources {
    sockaddr_in address = {};
    socklen_t address_length = sizeof(address);
    std::vector<std::byte> buffer;

    Receive_From_Result(size_t size) : buffer(size) {}
};

struct Broadcast {
    uint16_t port = 0;
    uint16_t mtu = 0;
};

using namespace std::chrono_literals;

struct Adapter {
    sockaddr_in address = {};
    sockaddr_in broadcast_address = {};
    int mtu = 0;
};

struct Connection {
    Connection(struct Message_Manager *message_manager);
    ~Connection();
    void send(std::span<const std::byte> packet_buffer);

    void connect(std::string_view port);
    std::thread thread;
    void thread_function();
    bool connected = false;
private:
    void handle_receive(std::span<const std::byte> buffer);
    void connect_socket();
    struct Message_Manager *message_manager = nullptr;
    static constexpr addrinfo HINTS = { .ai_family = AF_INET, .ai_socktype = SOCK_DGRAM, .ai_protocol = IPPROTO_UDP };
    static constexpr std::chrono::milliseconds REQUEST_MISSING_PACKETS_PERIOD = 50ms;
    static constexpr std::chrono::seconds CONNECTION_COOLDOWN = 1s;
    static constexpr std::chrono::milliseconds BROADCAST_TIMER_PERIOD = 100ms;

    enum : uint32_t {
        EPOLL_EVENT_SHUTDOWN = 1,
        EPOLL_SOCKET_READABLE = 2,
        EPOLL_TIMER_BROADCAST = 3,
        EPOLL_TIMER_REQUEST_MISSING_PACKETS = 4,
    };

    uint16_t port = 0;
    int socket = -1;
    int epoll = -1;
    int shutdown_eventfd = -1;
    int broadcast_timer = -1;
    int request_missing_packets_timer = -1;

    Adapter adapter;

    void cleanup();
    sockaddr client_address = {};
};