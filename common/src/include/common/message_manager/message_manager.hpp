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

}

struct Outbound_Handle {
    Outbound_Handle(struct Message_Manager &manager, Outbound::Stream &message);
    void add_payload(std::span<const std::byte> buffer, bool finished);
    const lib::event &write_event() const;
    struct Message_Manager &manager;
    Outbound::Stream &message;
};

struct Message_Manager : detail::Module_Logger_Type {
    Message_Manager(Connection_ID id, Application_Events &application_events);
    Unbounded_Signal_Queue<msg::message_in> events_in;
    Signal_Queue<Packet, 64> packets_out;
    Application_Events &application_events;
    Outbound_Handle &create_outbound_handle();
    Connection_ID id() const;
private:
    struct New_Packet_Writer {
        Message_Manager &manager;
        const Message_Type message_type;
        size_t packets_sent = 0;

        New_Packet_Writer(Message_Manager &manager, Message_Type message_type) :
            manager{ manager },
            message_type{ message_type } {
            assert(manager.send_buffer.empty());
        }

        ~New_Packet_Writer() {
            if (!manager.send_buffer.empty()) {
                drain();
            }

            if (packets_sent != 0) {
                print_info("Sent {} {} packets", packets_sent, message_type);
            }
        }

        size_t remaining() const {
            return manager.send_buffer.capacity() - manager.send_buffer.size();
        }

        void make_space(size_t byte_count) {
            if (remaining() < byte_count) {
                drain();
            }

            assert(remaining() >= byte_count);
        }

        template <typename T>
        void write(const T &value) {
            ensure_header_written();
            write_value(manager.send_buffer, value);
        }
    private:
        void drain() {
            assert(!manager.send_buffer.empty());
            // TODO: Make it just send send_buffer without taking this argument.
            manager.send();
            packets_sent++;
        }

        void ensure_header_written() {
            if (manager.send_buffer.empty()) {
                manager.write_single_shot_packet_header(message_type);
            }
        }
    };

    std::map<Stream::Descriptor, std::reference_wrapper<Inbound::Stream>> inbound_streams;
    Connection_ID id_;
    std::map<Message_ID, Outbound_Handle> handles;
    static threads::return_type thread_entry(threads::argument_type argument);
    void send();
    void send_burst(std::span<const std::byte> payload);
    void handle_inbound(std::span<const std::byte> payload);
    void request_missing_packets();
    std::span<std::byte> get_payload_buffer();
    void write_single_shot_packet_header(Message_Type message_type);
    mutex mutex;
    Packet send_buffer;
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
    void send_existing_packet(Outbound::Burst &message, Packet_Index packet_index);
    void request_partially_missing_burst(New_Packet_Writer &writer, Inbound::Burst &message);
    void request_partially_missing_stream(New_Packet_Writer &writer, Inbound::Stream &message);
    void request_completely_missing_messages(New_Packet_Writer &writer);

    template <std::ranges::contiguous_range R>
    void send_packet(Message_ID id, Message_Type type, Packet_Index packet_index, uint64_t packet_count, const R &payload);
};

}

}