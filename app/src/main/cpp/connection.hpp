#pragma once

#include "utility.hpp"

#include <semaphore.h>
#include <sys/socket.h>

#include <thread>
#include <span>
#include <algorithm>
#include <bit>
#include <numeric>
#include <cassert>

struct Connection {
    Connection();
    ~Connection();
    void start(std::string port);
    void send(std::span<const std::byte> packet_buffer);
    void stop();

    // Packet_Handling::Message_Manager interface.
    uint16_t get_port();
    void connect(uint16_t port);
private:
    std::mutex send_mutex;

    int shutdown_eventfd = -1;
    int recv_epoll = -1;
    int send_epoll = -1;

    std::thread thread;
    int handshake_socket = -1;
    int client_socket = -1;

    bool started = false;
    std::string port;

    void cleanup() noexcept;
    sockaddr client_address = {};
    void receive_loop();
    void thread_function();
    void connect_client_socket();
    [[nodiscard]] std::vector<std::byte> read_handshake_packet();
    [[nodiscard]] std::vector<std::byte> read_client_packet();
    static constexpr uint32_t EPOLL_EVENT_SHUTDOWN = 1;
    static constexpr uint32_t EPOLL_EVENT_HANDSHAKE_READABLE = 2;
    static constexpr uint32_t EPOLL_EVENT_CLIENT_READABLE = 3;
    static constexpr uint32_t EPOLL_EVENT_CLIENT_WRITABLE = 4;
};