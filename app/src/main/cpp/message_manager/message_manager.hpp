#pragma once

#include "types.hpp"
#include "utility.hpp"

#include <span>
#include <vector>
#include <format>
#include <algorithm>
#include <variant>
#include <cassert>
#include <mutex>

#if defined(PACKET_HANDLING_PLATFORM_WINDOWS) || defined(PACKET_HANDLING_PLATFORM_ANDROID)
struct Application;
struct Connection;
using Application_t = struct Application;
using Connection_t = struct Connection;
#elif defined(PACKET_HANDLING_PLATFORM_NONE)
struct Application_Example {
    void handle_payload(std::span<const std::byte> message_payload) { std::ignore = message_payload; }
    void on_connect() {}
};

struct Connection_Example {
    bool connected = false;
    bool is_server = false;
    void start(Connection_Settings connection_settings) { std::ignore = connection_settings; }
    void connect_to_server(uint16_t port) { std::ignore = port; }
    void connect_to_client() {}
    void send(std::span<const std::byte> packet_buffer) { std::ignore = packet_buffer; }
    void send_handshake(std::span<const std::byte> packet_buffer) { std::ignore = packet_buffer; }
    uint16_t get_port() { return 0; }
};

using Application_t = Application_Example;
using Connection_t = Connection_Example;
#else
#error "Expected a packet handling platform define
#endif

enum MESSAGE_TYPE : uint32_t {
    MESSAGE_TYPE_HANDSHAKE = 1, // From the client to the server. The server responds with a port in the payload.
    MESSAGE_TYPE_CLIENT_READY = 2, // No response.
    MESSAGE_TYPE_APPLICATION_DATA = 3, // No response.
    MESSAGE_TYPE_REQUEST_MISSING_PACKETS = 4, // No response.
    MESSAGE_TYPE_ACKNOWLEDGEMENT = 5,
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
    [[nodiscard]] std::vector<std::byte> get_packet(uint64_t packet_index);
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
    void send_handshake();
    void send(std::vector<std::byte> &&application_data_buffer);
    void receive(std::span<const std::byte> packet_buffer);
    void receive_handshake(std::span<const std::byte> packet_buffer);
    void request_missing_packets();
private:
    Application_t *application = nullptr;
    Connection_t *connection = nullptr;

    Messages_State<Inbound_Message> inbound;
    Messages_State<Outbound_Message> outbound;

    std::atomic<uint64_t> next_message_index = 0;
    bool client_ready_received = false;

    void acknowledge(uint64_t message_index);
    uint64_t get_next_message_index();
    void reset();
    void handle_missing_packets_request(Reader &reader);
    void handle_application_data(const Packet_Header &packet_header, std::span<const std::byte> packet_payload);
    void handle_acknowledgement(Reader &reader);
};

#pragma region Formatters
template <>
struct std::formatter<MESSAGE_FLAGS> {
    constexpr auto parse(auto &context) {
        return context.begin();
    }

    auto format(MESSAGE_FLAGS message_flags, auto &context) const {
        std::variant<std::string, std::string_view> variant = stringify(message_flags);
        if (std::holds_alternative<std::string>(variant)) {
            return std::format_to(context.out(), "{}", std::get<std::string>(variant));
        } else {
            assert(std::holds_alternative<std::string_view>(variant));
            return std::format_to(context.out(), "{}", std::get<std::string_view>(variant));
        }
    }

    static std::string_view stringify_single(MESSAGE_FLAGS individual_message_flag) {
        assert(std::popcount(static_cast<std::underlying_type_t<decltype(individual_message_flag)>>(individual_message_flag)) == 1);
        switch (individual_message_flag) {
        case MESSAGE_FLAG_RESPONSE: return "Response";
        default:
            auto value = static_cast<std::underlying_type_t<decltype(individual_message_flag)>>(individual_message_flag);
            throw std::runtime_error(std::format("Attempting to stringify unexpected message flag {}", value));
        }
    }

    static std::variant<std::string, std::string_view> stringify(MESSAGE_FLAGS message_flags) {
        int bits_set = std::popcount(static_cast<std::underlying_type_t<decltype(message_flags)>>(message_flags));
        if (bits_set == 0) {
            return std::string_view("None");
        } else if (bits_set == 1) {
            return stringify_single(message_flags);
        } else {
            std::string string;
            for (unsigned bit_index = 0; bit_index < (sizeof(MESSAGE_FLAGS) * CHAR_BIT); bit_index++) {
                std::underlying_type_t<MESSAGE_FLAGS> selector = 1 << bit_index;
                if (static_cast<std::underlying_type_t<decltype(message_flags)>>(message_flags) & selector) {
                    if (string.empty()) {
                        string.append(stringify_single(static_cast<MESSAGE_FLAGS>(selector)));
                    } else {
                        string.append(", ").append(stringify_single(static_cast<MESSAGE_FLAGS>(selector)));
                    }
                }
            }
            return string;
        }
    }
};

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
        case MESSAGE_TYPE_HANDSHAKE: return "Handshake";
        case MESSAGE_TYPE_CLIENT_READY: return "Client Ready";
        case MESSAGE_TYPE_APPLICATION_DATA: return "Application Data";
        case MESSAGE_TYPE_REQUEST_MISSING_PACKETS: return "Request Missing Packets";
        case MESSAGE_TYPE_ACKNOWLEDGEMENT: return "Acknowledgement";
        default: {
            auto value = static_cast<std::underlying_type_t<decltype(message_type)>>(message_type);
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
        return std::format_to(context.out(), "{{ message_index: {}, message_type: {}, message_flags: {} }}", message_info.message_index, message_info.message_type, message_info.message_flags);
    }
};

template <>
struct std::formatter<Packet_Info> {
    constexpr auto parse(auto &context) {
        return context.begin();
    }

    auto format(const Packet_Info &packet_info, auto &context) const {
        return std::format_to(context.out(), "{{ packet_index: {}, packet_count: {} }}", packet_info.packet_index, packet_info.packet_count);
    }
};
#pragma endregion