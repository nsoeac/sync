#pragma once

#include "base.hpp"
#include "outbound.hpp"
#include "inbound.hpp"

#include <common/application/event.hpp>
#include <common/synchronisation.hpp>
#include <common/queue.hpp>
#include <common/thread.hpp>
#include <common/meta.hpp>
#include <common/wait_pool.hpp>
#include <common/stream.hpp>

#pragma region Packet Writer

template <typename Drain_Function>
struct Packet_Writer : private lib::writer {
    using writer::position;
    using writer::put;
    using writer::remaining;
    size_t packets_sent = 0;
    Drain_Function drain_function;

    Packet_Writer(std::span<std::byte> buffer, Drain_Function drain_function) :
        writer{ buffer },
        drain_function{ drain_function } {}

    void drain() {
        drain_function(std::distance(buffer.begin(), this->head));
        this->head = buffer.begin();
        packets_sent++;
    }

    void ensure_can_put(size_t byte_count) {
        if (!can_put(byte_count)) {
            drain();
        }
    }
};

#pragma endregion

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
using messages_in = lib::pack<Send, Receive, Request_Missing_Packets, Stream::Updated, Stream::Completed, Stream::Cancelled>;
using message_in = lib::variant_helper<messages_in>::type;

struct Completed_Message : Buffer {};
using messages_out = lib::pack<Completed_Message, Send>;
using message_out = lib::variant_helper<messages_out>::type;

}

struct Outbound_Handle {
    Outbound_Handle(struct Message_Manager &manager, Outbound::Stream &message);
    void add_payload(std::span<const std::byte> buffer, bool finished);
    const lib::event &write_event() const;
    struct Message_Manager &manager;
    Outbound::Stream &message;
};

struct Inbound_Handle {
    Inbound_Handle(struct Message_Manager &manager, Inbound::Stream &message);
    payload_type take_payload();
    const lib::event &read_event() const;
    struct Message_Manager &manager;
    Inbound::Stream &message;
};

struct Message_Manager : detail::Module_Logger_Type {
    Message_Manager(Connection_ID id, Application_Events &application_events);
    Unbounded_Signal_Queue<msg::message_in> events_in;
    Signal_Queue<msg::message_out, 64> messages_out;
    Application_Events &application_events;
    Outbound_Handle &create_outbound_handle();
    Connection_ID id() const;
private:
    std::map<Stream::Descriptor, Inbound_Handle> inbound_handles;
    Connection_ID id_;
    std::map<Message_ID, Outbound_Handle> handles;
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
    Inbound::State inbound;
    Outbound::State outbound;
    jthread thread;
    void loop();
    void acknowledge(Message_ID message_index);
    void handle_missing_packets_request(std::span<const std::byte> payload);
    void handle_application_data(const Packet_Header &header, std::span<const std::byte> payload);
    void handle_application_stream(const Packet_Header &header, std::span<const std::byte> payload);
    void handle_acknowledgement(std::span<const std::byte> payload);
    void handle_stream_acknowledgement(std::span<const std::byte> payload);
    void handle_stream_update(const Stream::Updated &event);
    void complete_inbound_stream(Connection_ID id, Message_ID message_id);
    [[nodiscard]] std::span<const std::byte> get_packet(Outbound::Burst &message, Packet_Index packet_index);

    template <typename Drain_Function>
    void request_partially_missing_burst(Packet_Writer<Drain_Function> &writer, Inbound::Burst &message);

    template <typename Drain_Function>
    void request_partially_missing_stream(Packet_Writer<Drain_Function> &writer, Inbound::Stream &message);

    template <typename Drain_Function>
    void request_completely_missing_messages(Packet_Writer<Drain_Function> &writer);
};

}

}