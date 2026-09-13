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

namespace Networking {

enum MESSAGE_TYPE : int64_t {
    MESSAGE_TYPE_NULL = 0,
    MESSAGE_TYPE_BEGIN_HANDSHAKE = 1,
    MESSAGE_TYPE_PORT = 2,
    MESSAGE_TYPE_PORT_ACCEPTED = 3,
    MESSAGE_TYPE_ACKNOWLEDGE_COMPLETED_MESSAGE = 4,
    MESSAGE_TYPE_REQUEST_MISSING_RESOURCES = 5,
};

struct Header {
    int64_t message_index;
    int64_t packet_index;
    int64_t packet_count;
    MESSAGE_TYPE message_type;
};

static constexpr size_t PACKET_SIZE = 1'384;
static constexpr size_t PAYLOAD_SIZE = PACKET_SIZE - sizeof(Header);

Header get_packet_header(std::span<const std::byte> buffer);

struct Message {
    std::vector<std::byte> payload;
    std::vector<int64_t> unhandled_packet_indices;
    int64_t message_index;
    int64_t packet_count;
    int64_t other;
    Message(std::span<const std::byte> received_packet);
    Message(int64_t message_index, int64_t other, std::span<const std::byte> payload);
    void write_packet_to_buffer(int64_t packet_index, std::vector<std::byte> &buffer);
    std::span<std::byte> get_packet_payload(int64_t packet_index);
    void copy_packet_data(std::span<const std::byte> packet_buffer, int64_t packet_index);
    bool mark_packet_index_received(int64_t packet_index); // Returns true if the packet index was missing.
    void add_packet(std::span<const std::byte> packet_buffer);
private:
    void initialise_missing_packet_indices(int64_t initial_packet_index);
};

struct Connection {
    Connection();
    ~Connection();
    void start(std::string port);
    void send_data(std::span<const std::byte> payload);
    void stop();
    void register_on_connect_callback(std::function<void()> callback);

    // Packet_Handling::Message_Manager interface.

    void send(std::span<const std::byte> packet_buffer);
    uint16_t get_port();
    void connect(uint16_t port);
private:
    std::mutex callbacks_mutex;
    std::vector<std::function<void()>> on_connect_callbacks;
    std::mutex send_mutex;
    std::vector<std::byte> send_buffer { PACKET_SIZE };

    int64_t next_message_index = 0;
    int64_t get_next_message_index();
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
    [[nodiscard]] std::vector<std::byte> read_handshake_packet();
    [[nodiscard]] std::vector<std::byte> read_client_packet();
    void connect_client_socket();
    static constexpr uint32_t EPOLL_EVENT_SHUTDOWN = 1;
    static constexpr uint32_t EPOLL_EVENT_HANDSHAKE_READABLE = 2;
    static constexpr uint32_t EPOLL_EVENT_CLIENT_READABLE = 3;
    static constexpr uint32_t EPOLL_EVENT_CLIENT_WRITABLE = 4;
};

}

using Connection = Networking::Connection;