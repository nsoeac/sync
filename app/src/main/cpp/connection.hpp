#pragma once

#include <semaphore.h>

#include <thread>
#include <sys/socket.h>

struct Connection {
    Connection();
    ~Connection();
    void start(std::string port);
    void stop();
private:
    int shutdown_eventfd = -1;
    sem_t send_sem = {};
    bool send_sem_init = false;
    sem_t recv_sem = {};
    bool recv_sem_init = false;
    int recv_epoll = -1;

    std::thread thread;
    int handshake_socket = -1;
    int client_socket = -1;

    bool started = false;
    std::string port;

    void cleanup() noexcept;
    sockaddr client_address = {};
    void receive_loop();
    void thread_function();
    [[nodiscard]] std::vector<std::byte> read_handshake_packet();
    [[nodiscard]] std::vector<std::byte> read_client_packet();
    void connect_client_socket();
    static constexpr uint32_t EPOLL_EVENT_SHUTDOWN = 1;
    static constexpr uint32_t EPOLL_EVENT_HANDSHAKE = 2;
    static constexpr uint32_t EPOLL_EVENT_CLIENT = 3;
};