#pragma once

#include <semaphore.h>

#include <thread>

struct Connection {
    Connection();
    ~Connection();

    int shutdown_event = -1;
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

    void start(std::string port);
    void cleanup();
    void stop();
private:
    void thread_function();
};