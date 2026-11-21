#pragma once

#include <common/base.hpp>
#include <common/utility/utility.hpp>
#include <common/log/log.hpp>
#include <common/synchronisation.hpp>
#include <common/queue.hpp>
#include <common/thread.hpp>

namespace lib {

namespace mm {

namespace detail {

#if defined(_MSC_VER)
inline constexpr char MODULE_NAME[] = "Message Manager";
#else
inline constexpr char MODULE_NAME[] = "sync.Message_Manager";
#endif

inline constexpr Log_Level LOG_LEVEL = Log_Level::Debug;

using Module_Logger_Type = Module_Logger<MODULE_NAME, LOG_LEVEL>;

}

namespace msg {

struct Buffer {
    std::vector<std::byte> buffer;

    Buffer(std::vector<std::byte> &&buffer) : buffer{ std::move(buffer) } {}
};

struct Send : Buffer {};

struct Receive : Buffer {};

struct Request_Missing_Packets {};

using messages_in = type_list<Send, Receive, Request_Missing_Packets>;
using message_in = variant_helper<messages_in>::type;

struct Completed_Message : Buffer {};

using messages_out = type_list<Completed_Message, Send>;
using message_out = variant_helper<messages_out>::type;

}

using Message_Index = uint64_t;

enum class Message_Type : uint64_t {
    Null,
    Application_Data,
    Acknowledgement,
    Request_Missing_Packets,
};

struct Message_Info {
    Message_Index index = 0;
    Message_Type type = Message_Type::Null;
};

struct Packet_Header {
    Message_Info message;
    uint64_t packet_index = 0;
    uint64_t packet_count = 0;
};

static constexpr size_t PAYLOAD_SIZE = PACKET_SIZE - sizeof(Packet_Header);
static_assert(sizeof(Packet_Header) == 32);

struct Index_Tracking {
    uint64_t lowest_unhandled = 0;
    std::vector<uint64_t> handled;
    void reset();
    bool is_handled(uint64_t index) const;
    void handle(uint64_t index);
};

struct Inbound_Message : Message_Info {
    std::vector<std::byte> payload;
    std::vector<bool> packet_statuses;
    uint64_t packet_count = 0;
    bool complete() const;
    size_t remaining() const;
};

struct Inbound_State : detail::Module_Logger_Type {
    std::vector<Inbound_Message> messages;
    Index_Tracking indices;
    uint64_t highest_index_encountered_plus_one = 0;
    void reset();
    void mark_seen(uint64_t index);
    bool message_index_not_encountered(uint64_t message_index) const;
    std::vector<Inbound_Message>::iterator get(const Packet_Header &header, std::span<const std::byte> payload);
private:
    static void put_packet(Inbound_Message &message, const Packet_Header &header, std::span<const std::byte> payload);
    Inbound_Message create_inbound(const Packet_Header &header);
};

struct Outbound_Message : Message_Info {
    std::vector<std::byte> payload;
    uint64_t packet_count = 0;
    std::span<const std::byte> packet_span(uint64_t packet_index) const;
};

struct Outbound_State : detail::Module_Logger_Type {
    std::vector<Outbound_Message> messages;
    Message_Index next_message_index = 0;
    void reset();
    Outbound_Message &create(Message_Type type, std::span<const std::byte> payload);
    Outbound_Message &get(Message_Index message_index);
    bool handled(Message_Index message_index) const;
    void handle(Message_Index message_index);
private:
    Index_Tracking indices;
};

struct Message_Manager : detail::Module_Logger_Type {
    Message_Manager();
    Unbounded_Signal_Queue<msg::message_in> messages_in;
    Signal_Queue<msg::message_out, 64> messages_out;
    void set();
    void reset();
private:
    static threads::return_type thread_entry(threads::argument_type argument);
    void send_data(std::span<const std::byte> span);
    void handle_outbound(std::span<const std::byte> payload);
    void handle_inbound(std::span<const std::byte> payload);
    void request_missing_packets();
    mutex mutex;
    jthread thread;
    std::span<std::byte> get_payload_buffer();
    void write_packet_header(Message_Type message_type);
    std::vector<std::byte> send_buffer = std::vector<std::byte>(PACKET_SIZE);
    Inbound_State inbound;
    Outbound_State outbound;
    void loop();
    void acknowledge(uint64_t message_index);
    void handle_missing_packets_request(Reader &reader);
    void handle_application_data(const Packet_Header &header, std::span<const std::byte> payload);
    void handle_acknowledgement(Reader &reader);
    [[nodiscard]] std::span<const std::byte> get_packet(Outbound_Message &message, uint64_t index);
};

}

}