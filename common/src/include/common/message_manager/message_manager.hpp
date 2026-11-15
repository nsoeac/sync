#pragma once

#include <common/base.hpp>
#include <common/utility/utility.hpp>
#include <common/log/log.hpp>

namespace lib {

namespace mm {

template <typename T>
concept Connection_Type = requires(T *connection, std::span<const std::byte> buffer, std::vector<std::byte> message_data) {
    { connection->send(buffer) } -> std::same_as<void>;
    { connection->handle_completed_message(std::move(message_data)) } -> std::same_as<void>;
};

enum MESSAGE_TYPE : uint64_t {
    MESSAGE_TYPE_APPLICATION_DATA = 1,
    MESSAGE_TYPE_ACKNOWLEDGEMENT,
    MESSAGE_TYPE_REQUEST_MISSING_PACKETS,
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

static constexpr size_t PAYLOAD_SIZE = PACKET_SIZE - sizeof(Packet_Header);
static_assert(sizeof(Packet_Header) == 32);

struct Outbound_Message {
    Message_Info info;
    std::vector<std::byte> payload;
    uint64_t packet_count = 0;
    std::span<const std::byte> packet_span(uint64_t packet_index) const;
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

struct Inbound_State {
    std::vector<Inbound_Message> messages;
    Index_Tracking indices;
    uint64_t highest_index_encountered_plus_one = 0;
    void reset();
    void mark_seen(uint64_t index);
    bool message_index_not_encountered(uint64_t message_index) const;
};

struct Outbound_State {
    std::vector<Outbound_Message> messages;
    Index_Tracking indices;
    std::atomic<uint64_t> next_message_index = 0;
    void reset();
};

struct Packet_Writer : private Writer {
    using Writer::position;
    using Writer::put;
    using Writer::remaining;
    Packet_Writer(std::span<std::byte> buffer);
    size_t packets_sent = 0;
    template <typename F>
    void drain(F drain_functor);
    template <typename F>
    void ensure_can_put(size_t byte_count, F drain_functor);
};

namespace detail {

#if defined(_MSC_VER)
inline constexpr char MESSAGE_MANAGER_MODULE_NAME[] = "Message Manager";
#else
inline constexpr char MESSAGE_MANAGER_MODULE_NAME[] = "msg_mgr";
#endif

inline constexpr Log_Level LOG_LEVEL = Log_Level::Debug;

}

template <Connection_Type Connection>
struct Message_Manager : Module_Logger<detail::MESSAGE_MANAGER_MODULE_NAME, detail::LOG_LEVEL> {
    std::vector<std::byte> send_buffer = std::vector<std::byte>(PACKET_SIZE);
    Message_Manager(Connection *connection);
    void send_application_data(std::span<const std::byte> buffer);
    void receive(std::span<const std::byte> payload);
    std::span<std::byte> get_payload_buffer();
    void write_packet_header(const MESSAGE_TYPE &message_type);
    void request_missing_packets();
    void reset();
private:
    Connection *connection = nullptr;
    Inbound_State inbound;
    Outbound_State outbound;
    void acknowledge(uint64_t message_index);
    uint64_t get_next_message_index();
    void handle_missing_packets_request(Packet_Header &header, Reader &reader);
    void handle_application_data(const Packet_Header &header, std::span<const std::byte> payload);
    void handle_acknowledgement(Packet_Header &header, Reader &reader);
    Outbound_Message create_outbound(MESSAGE_TYPE type, std::span<const std::byte> payload);
    Inbound_Message create_inbound(const Packet_Header &header) const;
    void put_packet(Inbound_Message &message, const Packet_Header &header, std::span<const std::byte> payload);
    [[nodiscard]] std::span<const std::byte> get_packet(Outbound_Message &message, uint64_t index);
};

}

}

template <>
struct std::formatter<lib::mm::MESSAGE_TYPE> {
    constexpr auto parse(auto &context) {
        return context.begin();
    }

    constexpr auto format(lib::mm::MESSAGE_TYPE message_type, auto &context) const {
        return std::format_to(context.out(), "{}", stringify(message_type));
    }
private:
    static constexpr std::string_view stringify(lib::mm::MESSAGE_TYPE message_type) {
        using enum lib::mm::MESSAGE_TYPE;
        switch (message_type) {
        case MESSAGE_TYPE_APPLICATION_DATA: return "Application Data";
        case MESSAGE_TYPE_REQUEST_MISSING_PACKETS: return "Request Missing Packets";
        case MESSAGE_TYPE_ACKNOWLEDGEMENT: return "Acknowledgement";
        default:
            throw std::runtime_error(std::format("Attempting to stringify unexpected message type {}", static_cast<std::underlying_type_t<lib::mm::MESSAGE_TYPE>>(message_type)));
        }
    }
};

template <>
struct std::formatter<lib::mm::Message_Info> {
    constexpr auto parse(auto &context) {
        return context.begin();
    }

    constexpr auto format(const lib::mm::Message_Info &message_info, auto &context) const {
        return std::format_to(context.out(), "{{ message_index: {}, message_type: {} }}", message_info.index, message_info.type);
    }
};

template <>
struct std::formatter<lib::mm::Packet_Info> {
    constexpr auto parse(auto &context) {
        return context.begin();
    }

    constexpr auto format(const lib::mm::Packet_Info &packet_info, auto &context) const {
        return std::format_to(context.out(), "{{ packet_index: {}, packet_count: {} }}", packet_info.index, packet_info.count);
    }
};

template <>
struct std::formatter<lib::mm::Packet_Header> {
    constexpr auto parse(auto &context) {
        return context.begin();
    }

    constexpr auto format(const lib::mm::Packet_Header &h, auto &context) const {
        return std::format_to(context.out(), "{{ message: {}, packet: {} }}", h.message, h.packet);
    }
};

#include "message_manager.tpp"