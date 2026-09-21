#pragma once

#include "utility.hpp"
#include "message_manager/types.hpp"

#include <semaphore.h>
#include <sys/socket.h>
#include <netdb.h>
#include <sys/epoll.h>
#include <linux/in.h>

#include <thread>
#include <span>
#include <algorithm>
#include <bit>
#include <numeric>
#include <cassert>
#include <chrono>

using namespace std::chrono_literals;

struct Network_Interface {
    sockaddr_in address = {};
    sockaddr_in broadcast_address = {};
    int mtu = 0;
};

struct Connection {
    Connection(struct Message_Manager *message_manager);
    ~Connection();
    void start(Connection_Settings connection_settings);
    void send(std::span<const std::byte> packet_buffer);
    void send_handshake(std::span<const std::byte> packet_buffer);
    void stop();

    // Packet_Handling::Message_Manager interface.
    uint16_t get_port();
    void connect_to_server(uint16_t port);
    void connect_to_client();
    bool connected = false;
    bool is_server = false;
private:
    struct Message_Manager *message_manager = nullptr;
    static constexpr addrinfo HINTS = { .ai_family = AF_INET, .ai_socktype = SOCK_DGRAM, .ai_protocol = IPPROTO_UDP };
    static constexpr std::chrono::milliseconds REQUEST_MISSING_PACKETS_PERIOD = 50ms;
    static constexpr std::chrono::seconds CONNECTION_COOLDOWN = 1s;
    static constexpr std::chrono::milliseconds BROADCAST_TIMER_PERIOD = 100ms;

    enum : uint32_t {
        EPOLL_EVENT_SHUTDOWN = 1,
        EPOLL_EVENT_HANDSHAKE_READABLE = 2,
        EPOLL_EVENT_HANDSHAKE_WRITABLE = 3,
        EPOLL_EVENT_CLIENT_READABLE = 4,
        EPOLL_EVENT_CLIENT_WRITABLE = 5,
    };

    std::mutex send_mutex;

    int shutdown_eventfd = -1;
    int recv_epoll = -1;
    int client_send_epoll = -1;
    int handshake_send_epoll = -1;

    std::thread thread;
    int broadcast_socket = -1;
    int broadcast_timer = -1;
    int request_missing_packets_timer = -1;
    int handshake_socket = -1; // TODO: Remove.
    int client_socket = -1;
    uint16_t local_port = 0;

    bool started = false;
    std::string port;

    Network_Interface network_interface;

    void cleanup() noexcept;
    sockaddr client_address = {};
    void thread_function();
    void initialise_broadcast_socket();
    [[nodiscard]] std::vector<std::byte> read_handshake_packet();
    [[nodiscard]] std::vector<std::byte> read_client_packet();
};