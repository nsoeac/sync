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

struct Header {
    int64_t message_index;
    int64_t packet_index;
    int64_t packet_count;
    int64_t other;
};

static constexpr size_t PACKET_SIZE = 1'384;
static constexpr size_t PAYLOAD_SIZE = PACKET_SIZE - sizeof(Header);

constexpr Header get_packet_header(std::span<const std::byte> buffer) {
    if (buffer.size() < sizeof(Header)) {
        throw std::runtime_error(std::format("get_packet_header called on a buffer that's too small ({} bytes)", buffer.size()));
    }

    Header header = {};
    std::memcpy(&header, buffer.data(), sizeof(Header));
    return header;
}

struct Message {
    std::vector<std::byte> payload;
    std::vector<int64_t> unhandled_packet_indices;
    int64_t message_index;
    int64_t packet_count;
    int64_t other;

    void write_packet_to_buffer(int64_t packet_index, std::vector<std::byte> &buffer) {
        assert(buffer.capacity() >= PACKET_SIZE);
        assert(packet_index < packet_count);

        Header header = {};
        header.message_index = message_index;
        header.packet_index = packet_index;
        header.packet_count = packet_count;
        header.other = other;
        std::span<std::byte> packet_payload = get_packet_payload(packet_index);
        size_t size_requested = sizeof(Header) + packet_payload.size();
        std::memcpy(buffer.data(), &header, sizeof(Header));
        std::ranges::copy(packet_payload, buffer.begin() + sizeof(Header));
        buffer.resize(size_requested);
    }

    std::span<std::byte> get_packet_payload(int64_t packet_index) {
        assert(packet_index < packet_count);

        bool is_last_packet_index = packet_index == (packet_count - 1);
        size_t start_offset = PAYLOAD_SIZE * packet_index;
        size_t end_offset = is_last_packet_index ? payload.size() : (PAYLOAD_SIZE * (packet_index + 1));
        std::span<std::byte> packet_payload({ payload.begin() + start_offset, payload.begin() + end_offset });
        return packet_payload;
    }

    void copy_packet_data(std::span<const std::byte> packet_buffer, int64_t packet_index) {
        assert(packet_index < packet_count);

        size_t start_offset = PAYLOAD_SIZE * packet_index;
        bool is_last_packet_index = packet_index == (packet_count - 1);
        size_t end_offset = is_last_packet_index ? (start_offset + packet_buffer.size()) : (PAYLOAD_SIZE * (packet_index + 1));
        std::span<std::byte> packet_payload({ payload.begin() + start_offset, payload.begin() + end_offset });
        std::ranges::copy(packet_buffer, packet_payload.begin());

        if (is_last_packet_index) {
            size_t payload_size = PAYLOAD_SIZE * (packet_count - 1) + packet_buffer.size();
            payload.resize(payload_size);
        }
    }

    // Returns true if the packet index was missing.
    bool mark_packet_index_received(int64_t packet_index) {
        assert(packet_index < packet_count);

        if (unhandled_packet_indices.empty()) {
            return false;
        }

        if (unhandled_packet_indices.front() > packet_index) {
            return false;
        }

        auto missing_packet_index_it = std::ranges::find(unhandled_packet_indices.begin(), unhandled_packet_indices.end(), packet_index);
        if (missing_packet_index_it != unhandled_packet_indices.end()) {
            unhandled_packet_indices.erase(missing_packet_index_it);
            return true;
        } else {
            print_debug("Already has packet index %lld", packet_index);
            return false;
        }
    }

    void add_packet(std::span<const std::byte> packet_buffer) {
        Header header = get_packet_header(packet_buffer);
        if (mark_packet_index_received(header.packet_index)) {
            copy_packet_data(packet_buffer, header.packet_index);
        }
    }

    // Constructor for a message that's received.
    Message(std::span<const std::byte> packet_buffer) {
        Header header = get_packet_header(packet_buffer);
        message_index = header.message_index;
        packet_count = header.packet_count;

        assert(message_index >= 0);
        assert(packet_count >= 0);

        other = header.other;
        payload.resize(packet_count * PAYLOAD_SIZE);
        unhandled_packet_indices.resize(packet_count - 1);
        initialise_missing_packet_indices(header.packet_index);
        copy_packet_data(packet_buffer, header.packet_index);
    }

    // Constructor for a message that's to be sent.
    Message(int64_t message_index, int64_t other, std::vector<std::byte> &&payload_) :
        payload(std::move(payload_)),
        message_index(message_index),
        other(other) {
        assert(message_index >= 0);
        assert(payload.size() > 0);

        packet_count = (payload.size() / PAYLOAD_SIZE) + (((payload.size() % PAYLOAD_SIZE) > 0) ? 1 : 0);
        unhandled_packet_indices.resize(packet_count);
        std::iota(unhandled_packet_indices.begin(), unhandled_packet_indices.end(), 0);
    }
private:
    void initialise_missing_packet_indices(int64_t initial_packet_index) {
        if (initial_packet_index == 0) {
            int64_t next_packet_index = 1;
            for (size_t i = 0; i < (packet_count - 1); i++, next_packet_index++) {
                unhandled_packet_indices[i] = next_packet_index;
            }
        } else {
            int64_t next_packet_index = 0;
            for (size_t i = 0; i < packet_count; i++, next_packet_index++) {
                if (next_packet_index != initial_packet_index) {
                    unhandled_packet_indices[i] = next_packet_index;
                }
            }
        }
    }
};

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