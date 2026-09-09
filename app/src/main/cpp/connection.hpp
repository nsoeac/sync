#pragma once

#include <thread>

struct Connection {
    static constexpr size_t packet_size = 1'384;

    std::thread thread;
    int handshake_socket = -1;
    int client_socket = -1;

    bool started = false;
    std::string port;

    void start(std::string port_);
    void stop();
private:
    void thread_function();
};