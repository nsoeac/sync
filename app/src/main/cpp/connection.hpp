#pragma once

#include <semaphore.h>

#include <thread>

struct Connection {
    Connection();
    ~Connection();
    void start(std::string port);
    void stop();
private:
    static constexpr uint64_t EPOLL_SHUTDOWN_FLAG = 0x1;
    static constexpr uint64_t EPOLL_HANDSHAKE_SOCKET_FLAG = 0x2;
    static constexpr uint64_t EPOLL_CLIENT_SOCKET_FLAG = 0x4;
    int shutdown_eventfd = -1;
    sem_t send_sem = {};
    bool send_sem_init = false;
    sem_t recv_sem = {};
    bool recv_sem_init = false;
    int send_epoll = -1;
    int recv_epoll = -1;

    std::thread thread;
    int handshake_socket = -1;
    int client_socket = -1;

    bool started = false;
    std::string port;

    void cleanup() noexcept;
    sockaddr source_address = {};
    void connect_to_client();
    void thread_function();
};