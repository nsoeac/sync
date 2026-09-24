#pragma once

#include "utility.hpp"

template <typename T>
concept Message_Manager_Type = requires(T message_manager, std::span<const std::byte> buffer, uint16_t mtu) {
    { message_manager.receive(buffer) } -> std::same_as<void>; // From connection.
    { message_manager.send(buffer) } -> std::same_as<void>; // From application.
    { message_manager.on_connect(mtu) } -> std::same_as<void>; // From connection.
    { message_manager.send_heartbeat() } -> std::same_as<void>; // From connection.
};

template <typename T>
concept Application_Type = requires(T application, std::span<const std::byte> buffer) {
    { application.receive(buffer) } -> std::same_as<void>;
    { application.on_connect() } -> std::same_as<void>;
};

template <typename T>
concept Connection_Type = requires(T connection, std::span<const std::byte> buffer) {
    { connection.send(buffer) } -> std::same_as<void>;
    { connection.handle_heartbeat() } -> std::same_as<void>;
};

#if defined(PACKET_HANDLING_PLATFORM_WINDOWS) || defined(PACKET_HANDLING_PLATFORM_ANDROID)
struct Application;
struct Connection;
using Application_t = struct Application;
using Connection_t = struct Connection;
#elif defined(PACKET_HANDLING_PLATFORM_NONE)
struct Application_Example {
    void receive(std::span<const std::byte> message_payload) { std::ignore = message_payload; }
    void on_connect() {}
};

struct Connection_Example {
    void send(std::span<const std::byte> packet_buffer) { std::ignore = packet_buffer; }
    void handle_heartbeat() {}
};

using Application_t = Application_Example;
using Connection_t = Connection_Example;
#else
#error Expected a packet handling platform define
#endif

enum MESSAGE_TYPE : uint64_t {
    MESSAGE_TYPE_APPLICATION_DATA = 1,
    MESSAGE_TYPE_ACKNOWLEDGEMENT,
    MESSAGE_TYPE_REQUEST_MISSING_PACKETS,
    MESSAGE_TYPE_HEARTBEAT,
};

struct Message_Info {
    uint64_t index = 0;
    MESSAGE_TYPE type = {};
};

struct Packet_Info {
    uint64_t index = 0;
    uint64_t count = 0;
};

struct Packet_Header {
    Message_Info message;
    Packet_Info packet;
};

static_assert(sizeof(Packet_Header) == 32);

struct Outbound_Message {
    Message_Info info;
    std::vector<std::byte> payload;
    uint64_t packet_count = 0;
};

struct Inbound_Message {
    Message_Info info;
    std::vector<std::byte> payload;
    std::vector<bool> packet_statuses;
    uint64_t packet_count = 0;
    bool complete() const;
    size_t remaining() const;
};

struct Index_Tracking {
    uint64_t lowest_unhandled = 0;
    std::vector<uint64_t> handled;

    void reset();
    bool is_handled(uint64_t index) const;
    void handle(uint64_t index);
};

template <typename T>
    requires(std::same_as<T, Inbound_Message> || std::same_as<T, Outbound_Message>)
struct Messages_State {
    std::mutex mutex;
    std::vector<T> messages;
    Index_Tracking indices;

    void reset() {
        messages.clear();
        indices.reset();
    }
};

struct Message_Manager {
    Message_Manager(Application_t *application, Connection_t *connection);
    void on_connect(uint16_t mtu);
    void send(std::span<const std::byte> buffer);
    void receive(std::span<const std::byte> buffer);
    void request_missing_packets();
    void send_heartbeat();
private:
    // Per-instance.

    Application_t *application = nullptr;
    Connection_t *connection = nullptr;

    // Per-connection.

    uint16_t packet_size = 0;
    uint16_t payload_size = 0;
    Messages_State<Inbound_Message> inbound;
    uint64_t highest_inbound_encountered_plus_one = 0;
    Messages_State<Outbound_Message> outbound;
    std::atomic<uint64_t> next_message_index = 0;

    void acknowledge(uint64_t message_index);
    uint64_t get_next_message_index();
    void handle_missing_packets_request(Reader &reader);
    void handle_application_data(const Packet_Header &packet_header, std::span<const std::byte> packet_payload);
    void handle_acknowledgement(Reader &reader);
    Outbound_Message create_outbound(MESSAGE_TYPE type, std::span<const std::byte> payload);
    Inbound_Message create_inbound(const Packet_Header &header) const;
    void put_packet(Inbound_Message &message, const Packet_Header &header, std::span<const std::byte> payload);
    [[nodiscard]] std::vector<std::byte> get_packet(Outbound_Message &message, uint64_t index) const;
};

#pragma region Formatters
template <>
struct std::formatter<MESSAGE_TYPE> {
    constexpr auto parse(auto &context) {
        return context.begin();
    }

    auto format(MESSAGE_TYPE message_type, auto &context) const {
        return std::format_to(context.out(), "{}", stringify(message_type));
    }

    static std::string_view stringify(MESSAGE_TYPE message_type) {
        switch (message_type) {
        case MESSAGE_TYPE_APPLICATION_DATA: return "Application Data";
        case MESSAGE_TYPE_REQUEST_MISSING_PACKETS: return "Request Missing Packets";
        case MESSAGE_TYPE_ACKNOWLEDGEMENT: return "Acknowledgement";
        case MESSAGE_TYPE_HEARTBEAT: return "Heartbeat";
        default: {
            auto value = static_cast<std::underlying_type_t<MESSAGE_TYPE>>(message_type);
            throw std::runtime_error(std::format("Attempting to stringify unexpected message type {}", value));
        }
        }
    }
};

template <>
struct std::formatter<Message_Info> {
    constexpr auto parse(auto &context) {
        return context.begin();
    }

    auto format(const Message_Info &message_info, auto &context) const {
        return std::format_to(context.out(), "{{ message_index: {}, message_type: {} }}", message_info.index, message_info.type);
    }
};

template <>
struct std::formatter<Packet_Info> {
    constexpr auto parse(auto &context) {
        return context.begin();
    }

    auto format(const Packet_Info &packet_info, auto &context) const {
        return std::format_to(context.out(), "{{ packet_index: {}, packet_count: {} }}", packet_info.index, packet_info.count);
    }
};

template <>
struct std::formatter<Packet_Header> {
    constexpr auto parse(auto &context) {
        return context.begin();
    }

    auto format(const Packet_Header &h, auto &context) const {
        return std::format_to(context.out(), "{{ message: {}, packet: {} }}", h.message, h.packet);
    }
};
#pragma endregion