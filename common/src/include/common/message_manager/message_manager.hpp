#pragma once

#include "index_tracking.hpp"

#include <common/application/event.hpp>
#include <common/base.hpp>
#include <common/log.hpp>
#include <common/synchronisation.hpp>
#include <common/queue.hpp>
#include <common/thread.hpp>
#include <common/meta.hpp>
#include <common/variant_map.hpp>
#include <common/wait_pool.hpp>

namespace lib {

namespace mm {

namespace detail {

#if defined(_MSC_VER)
inline constexpr char MODULE_NAME[] = "Message Manager";
#else
inline constexpr char MODULE_NAME[] = "sync.Message_Manager";
#endif

using Module_Logger_Type = Module_Logger<MODULE_NAME, Log_Level::Verbose>;

}

namespace msg {

struct Buffer {
    std::vector<std::byte> buffer;

    Buffer(std::vector<std::byte> &&buffer) : buffer{ std::move(buffer) } {}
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

inline constexpr size_t STREAM_MAX_PACKET_COUNT = 64;

struct Inplace_Index_Tracking {
    Packet_Index lowest_unhandled = 0;
    inplace_vector<Packet_Index, STREAM_MAX_PACKET_COUNT> handled;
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
    Index_Tracking<Message_ID, std::vector<Message_ID>> indices;
    Message_ID highest_index_encountered_plus_one = 0;
    void mark_seen(Message_ID message_index);
    bool message_index_not_encountered(Message_ID message_index) const;
    std::vector<Inbound_Message>::iterator get(const Packet_Header &header, std::span<const std::byte> payload);
private:
    static void put_packet(Inbound_Message &message, const Packet_Header &header, std::span<const std::byte> payload);
    Inbound_Message create_inbound(const Packet_Header &header);
};

namespace Outbound {

struct Burst : Message_Info {
    std::vector<std::byte> payload;
    uint64_t packet_count = 0;
    std::span<const std::byte> packet_span(Packet_Index packet_index) const;
};

struct Stream : Message_Info {
    using payload_type = inplace_vector<std::byte, PAYLOAD_SIZE>;
    using index_tracking_type = Index_Tracking<Packet_Index, inplace_vector<Packet_Index, STREAM_MAX_PACKET_COUNT>>;

    struct Storage {
        // Returns true if there's space for another.
        [[nodiscard]] bool add_payload(const payload_type &buffer);
        // Returns true if there's space for a payload afterwards.
        [[nodiscard]] bool handle_payload_index(Packet_Index packet_index);
        [[nodiscard]] payload_type get_payload(Packet_Index packet_index);
    private:
        Packet_Index next_packet_index = 0;
        inplace_vector<Packet_Index, STREAM_MAX_PACKET_COUNT> packet_indices;
        inplace_vector<inplace_vector<std::byte, PAYLOAD_SIZE>, STREAM_MAX_PACKET_COUNT> payloads;
    };

    Stream(Message_ID message_id) : Message_Info{ message_id, Message_Type::Application_Data } {
        not_full_event.signal();
    }

    void add_payload(const payload_type &buffer) {
        lock lock{ mutex };
        if (!storage.add_payload(buffer)) {
            not_full_event.reset();
        }
    }

    [[nodiscard]] payload_type get_payload(Packet_Index packet_index) {
        lock lock{ mutex };
        return storage.get_payload(packet_index);
    }

    void mark_payload_received(Packet_Index packet_index) {
        // This is only used by Message_Manager, so it doesn't need to be synchronised.
        indices.handle(packet_index);
        lock lock{ mutex };
        if (storage.handle_payload_index(packet_index)) {
            not_full_event.signal();
        }
    }

    const lib::event &synchronisation_handle() const {
        // This is only used by the consumer, so it doesn't need to be synchronised.
        return not_full_event;
    }
private:
    Storage storage;
    index_tracking_type indices;
    lib::mutex mutex;
    lib::event not_full_event;
};

struct State : detail::Module_Logger_Type {
    variant_map<Message_ID, Burst, Stream> messages;
    Message_ID next_message_index = 0;
    Burst &create_burst(Message_Type type, std::span<const std::byte> payload);
    std::pair<Message_ID, std::reference_wrapper<Stream>> create_stream(); // Has to be application data.
    bool handled(Message_ID message_index) const;
    void handle(Message_ID message_index);

    template <typename T>
    T &get(Message_ID message_index);
private:
    Index_Tracking<Message_ID, std::vector<Message_ID>> indices;
};

}

struct Handle {
    struct Storage {
        Storage();
        [[nodiscard]] std::span<std::byte> next_write_span();
        void finish_write(size_t bytes_written, bool complete);
        [[nodiscard]] std::span<const std::byte> next_read_span();
        void finish_read();
        [[nodiscard]] handle_type producer_synchronisation_handle() const;
        [[nodiscard]] handle_type consumer_synchronisation_handle() const;
        [[nodiscard]] bool complete() const;
    private:
        // TODO: Make this account for non-interval-aligned tail_byte when writing the head variant.
        std::span<std::byte> get_tail_interval();
        bool full() const;
        bool empty() const;
        static constexpr size_t PACKET_COUNT = 64;
        static constexpr size_t INTERVAL_SIZE = PAYLOAD_SIZE;
        static constexpr size_t BUFFER_SIZE = INTERVAL_SIZE * PACKET_COUNT;
        std::array<Packet_Index, PACKET_COUNT> unacknowledged_packet_indices; // TODO: Unused
        Packet_Index head = 0;
        Packet_Index tail = 0;
        size_t tail_byte = 0;
        std::array<std::byte, BUFFER_SIZE> buffer;
        mutex mutex;
        event not_empty_event;
        event not_full_event;
        bool pending_write = false;
        bool pending_read = false;
        bool complete_ = false;
        bool non_interval_sized_span_returned = false;
    };

    Handle(struct Message_Manager *message_manager, Message_ID message_index);
    struct Message_Manager *const message_manager;
    const Message_ID message_index;
};

struct Response_Handle : Handle {
    Response_Handle(Handle handle);
    Storage storage;
};

struct Request_Handle : Handle {
    Request_Handle(Handle handle) : Handle{ handle } {}
    void buffer_consumed(Packet_Index packet_index);
    Storage storage;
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
    void write_packet_header(Message_Type message_type);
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
    void handle_acknowledgement(std::span<const std::byte> payload);
    void handle_stream_update(const Stream::Updated &event);
    [[nodiscard]] std::span<const std::byte> get_packet(Outbound::Burst &message, Packet_Index packet_index);
};

}

}