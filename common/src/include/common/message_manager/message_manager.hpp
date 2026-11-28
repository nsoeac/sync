#pragma once

#include "base.hpp"
#include "index_tracking.hpp"
#include "outbound.hpp"

#include <common/application/event.hpp>
#include <common/base.hpp>
#include <common/synchronisation.hpp>
#include <common/queue.hpp>
#include <common/thread.hpp>
#include <common/meta.hpp>
#include <common/variant_map.hpp>
#include <common/wait_pool.hpp>

namespace lib {

namespace mm {

namespace msg {

struct Buffer {
    std::vector<std::byte> buffer;
    Buffer(std::vector<std::byte> &&buffer);
};

struct Send : Buffer {};
struct Receive : Buffer {};
struct Request_Missing_Packets {};
using messages_in = lib::pack<Send, Receive, Request_Missing_Packets, Stream::Updated>;
using message_in = lib::variant_helper<messages_in>::type;

struct Completed_Message : Buffer {};
using messages_out = lib::pack<Completed_Message, Send>;
using message_out = lib::variant_helper<messages_out>::type;

}

struct Inbound_Message : Message_Info {
    std::vector<std::byte> payload;
    std::vector<bool> packet_statuses;
    uint64_t packet_count = 0;
    bool complete() const;
    size_t remaining() const;
};

struct Inbound_State : detail::Module_Logger_Type {
    std::vector<Inbound_Message> messages;
    Index_Tracking<Message_ID, std::vector<Message_ID>> indices;
    Message_ID highest_index_encountered_plus_one = 0;
    void mark_seen(Message_ID message_index);
    bool message_index_not_encountered(Message_ID message_index) const;
    std::vector<Inbound_Message>::iterator get(const Packet_Header &header, std::span<const std::byte> payload);
private:
    static void put_packet(Inbound_Message &message, const Packet_Header &header, std::span<const std::byte> payload);
    Inbound_Message create_inbound(const Packet_Header &header);
};

struct Response_Handle {
    Response_Handle(struct Message_Manager &manager, Outbound::Stream &message);
    void add_payload(std::span<const std::byte> buffer, bool finished);
    const lib::event &write_event() const;
    struct Message_Manager &manager;
    Outbound::Stream &message;
};

struct Message_Manager : detail::Module_Logger_Type {
    Message_Manager(Connection_ID id);
    Unbounded_Signal_Queue<msg::message_in> messages_in;
    Signal_Queue<msg::message_out, 64> messages_out;
    Response_Handle &create_response_handle();
    Connection_ID id() const;
private:
    Connection_ID id_;
    std::map<Message_ID, Response_Handle> handles;
    static threads::return_type thread_entry(threads::argument_type argument);
    void send_data(std::span<const std::byte> span);
    void send_burst(std::span<const std::byte> payload);
    void handle_inbound(std::span<const std::byte> payload);
    void request_missing_packets();
    std::span<std::byte> get_payload_buffer();
    void write_single_shot_packet_header(Message_Type message_type);
    mutex mutex;
    std::vector<std::byte> send_buffer = std::vector<std::byte>(PACKET_SIZE);
    wait_pool<2> wait_pool;
    Inbound_State inbound;
    Outbound::State outbound;
    jthread thread;
    void loop();
    void acknowledge(Message_ID message_index);
    void handle_missing_packets_request(std::span<const std::byte> payload);
    void handle_application_data(const Packet_Header &header, std::span<const std::byte> payload);
    void handle_application_stream(const Packet_Header &header, std::span<const std::byte> payload);
    void handle_acknowledgement(std::span<const std::byte> payload);
    void handle_stream_update(const Stream::Updated &event);
    [[nodiscard]] std::span<const std::byte> get_packet(Outbound::Burst &message, Packet_Index packet_index);
};

}

}