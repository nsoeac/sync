#pragma once

#include "sync.hpp"

#include "types.hpp"

#include <span>
#include <vector>
#include <format>
#include <algorithm>

#ifndef PACKET_HANDLING_PLATFORM_WINDOWS
#ifndef PACKET_HANDLING_PLATFORM_ANDROID
#define PACKET_HANDLING_PLATFORM_NONE
#endif
#endif

#ifdef PACKET_HANDLING_PLATFORM_WINDOWS
struct Application;
struct Connection;
using Application_t = struct Application;
using Connection_t = struct Connection;
#endif

#ifdef PACKET_HANDLING_PLATFORM_ANDROID
struct Application;
struct Connection;
using Application_t = struct Application;
using Connection_t = struct Connection;
#endif

#ifdef PACKET_HANDLING_PLATFORM_NONE
struct Application_Example {
    void handle_payload(std::span<const std::byte> message_payload);
    void on_connect();
};

struct Connection_Example {
    bool connected = false;
    bool is_server = false;
    void start(Connection_Settings connection_settings);
    void connect_to_server(uint16_t port);
    void connect_to_client();
    void send(std::span<const std::byte> packet_buffer);
    void send_handshake(std::span<const std::byte> packet_buffer);
    uint16_t get_port();
};

using Application_t = Application_Example;
using Connection_t = Connection_Example;
#endif

#pragma region Utility
struct Writer {
private:
    std::span<std::byte> buffer;
    std::span<std::byte>::iterator head;
public:
    Writer(std::span<std::byte> buffer);
    void put(void *data, size_t byte_count);
    size_t remaining() const;
    bool can_put(size_t byte_count) const;
    size_t position() const;

    template <typename T>
        requires(std::is_arithmetic_v<T>)
    void put(T arithmetic_value) {
        if (!can_put(sizeof(T))) {
            throw std::runtime_error(std::format("Writer::put: Can't put value {} ({} bytes) in buffer with {} bytes remaining", arithmetic_value, sizeof(T), remaining()));
        }

        std::memcpy(head.operator->(), &arithmetic_value, sizeof(T));
        head += sizeof(T);
    }
};

struct Reader {
private:
    std::span<const std::byte> buffer;
    std::span<const std::byte>::iterator head;
public:
    Reader(std::span<const std::byte> buffer);
    void get(void *data, size_t byte_count);
    size_t position() const;
    size_t remaining() const;
    bool can_get(size_t byte_count) const;

    template <typename T>
        requires(std::is_arithmetic_v<T>)
    T get() {
        if (!can_get(sizeof(T))) {
            throw std::runtime_error(std::format("Reader::get: Can't get {} in buffer with {} bytes remaining", sizeof(T), remaining()));
        }

        T value = 0;
        std::memcpy(&value, head.operator->(), sizeof(T));
        head += sizeof(T);
        return value;
    }
};
#pragma endregion

enum MESSAGE_TYPE : uint32_t {
    MESSAGE_TYPE_HANDSHAKE = 1, // From the client to the server. The server responds with a port in the payload.
    MESSAGE_TYPE_CLIENT_READY = 2, // No response.
    MESSAGE_TYPE_APPLICATION_DATA = 3, // Responses are acknowledgements.
};
enum MESSAGE_FLAGS : uint32_t {
    MESSAGE_FLAG_RESPONSE = 0x1,
};

struct Message_Info {
    uint64_t message_index = 0;
    MESSAGE_TYPE message_type = {};
    MESSAGE_FLAGS message_flags = {};
};

struct Packet_Info {
    uint64_t packet_index = 0;
    uint64_t packet_count = 0;
};

struct Packet_Header : public Message_Info, public Packet_Info {};

constexpr size_t PACKET_SIZE = 1'384;
constexpr size_t PAYLOAD_SIZE = PACKET_SIZE - sizeof(Packet_Header);

static_assert(sizeof(Packet_Header) == 32);

struct Outbound_Message : public Message_Info {
    std::vector<std::byte> payload;
    uint64_t packet_count = 0;

    Outbound_Message(uint64_t message_index, MESSAGE_TYPE message_type, MESSAGE_FLAGS message_flags);
    Outbound_Message(uint64_t message_index, MESSAGE_TYPE message_type, MESSAGE_FLAGS message_flags, std::vector<std::byte> &&payload);
    std::vector<std::byte> get_packet(uint64_t packet_index);
};

struct Inbound_Message : public Message_Info {
    std::vector<std::byte> payload;
    std::vector<bool> packet_statuses;
    uint64_t packet_count = 0;

    Inbound_Message(uint64_t message_index, MESSAGE_TYPE message_type, MESSAGE_FLAGS message_flags, uint64_t packet_count);
    void put_packet(uint64_t packet_index, std::span<const std::byte> packet_payload);
    bool complete() const;
};

struct Index_Tracking {
    uint64_t lowest_unhandled = 0;
    std::vector<uint64_t> handled;

    void reset();
    bool is_handled(uint64_t index) const;
    void handle(uint64_t index);
};

struct Message_Manager {
    Application_t *application = nullptr;
    Connection_t *connection = nullptr;
    std::vector<Outbound_Message> outbound_messages;
    std::vector<Inbound_Message> inbound_messages;
    uint64_t next_message_index = 0;

    Index_Tracking outbound_indices;
    Index_Tracking inbound_indices;

    bool client_ready_received = false;

    Message_Manager(Application_t *application, Connection_t *connection);
    uint64_t get_next_message_index();
    void reset();
    void send_handshake();

    void send(std::vector<std::byte> &&application_data_buffer);

    void receive(std::span<const std::byte> packet_buffer);
    void receive_handshake(std::span<const std::byte> packet_buffer);
};