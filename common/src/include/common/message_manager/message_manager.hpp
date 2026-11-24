#pragma once

#include <common/base.hpp>
#include <common/utility/utility.hpp>
#include <common/log/log.hpp>
#include <common/synchronisation.hpp>
#include <common/queue.hpp>
#include <common/thread.hpp>
#include <common/meta.hpp>
#include <common/variant_map.hpp>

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

using messages_in = lib::pack<Send, Receive, Request_Missing_Packets>;
using message_in = lib::variant_helper<messages_in>::type;

struct Completed_Message : Buffer {};

using messages_out = lib::pack<Completed_Message, Send>;
using message_out = lib::variant_helper<messages_out>::type;

}

using Message_Index = uint64_t;
using Packet_Index = uint64_t;

enum class Message_Type : uint64_t {
    Null,
    Application_Data,
    Acknowledgement,
    Request_Missing_Packets,
    Application_Stream,
};

struct Message_Info {
    Message_Index index = 0;
    Message_Type type = Message_Type::Null;
};

struct Packet_Header {
    Message_Info message;
    Packet_Index packet_index = 0;
    uint64_t packet_count = 0;
};

static constexpr size_t PAYLOAD_SIZE = PACKET_SIZE - sizeof(Packet_Header);
static_assert(sizeof(Packet_Header) == 32);

struct Index_Tracking {
    Message_Index lowest_unhandled = 0;
    std::vector<Message_Index> handled;
    void reset();
    bool is_handled(Message_Index message_index) const;
    void handle(Message_Index message_index);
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
    Message_Index highest_index_encountered_plus_one = 0;
    void reset();
    void mark_seen(Message_Index message_index);
    bool message_index_not_encountered(Message_Index message_index) const;
    std::vector<Inbound_Message>::iterator get(const Packet_Header &header, std::span<const std::byte> payload);
private:
    static void put_packet(Inbound_Message &message, const Packet_Header &header, std::span<const std::byte> payload);
    Inbound_Message create_inbound(const Packet_Header &header);
};

inline constexpr size_t STREAM_MAX_PACKET_COUNT = 64;

struct Stream_Map {
    using payload_type = inplace_vector<std::byte, PAYLOAD_SIZE>;

    void add_packet(Packet_Index packet_index, std::vector<std::byte> &&buffer) {
        if (buffer.size() > payload_type::capacity()) {
            throw std::runtime_error("Payload too large");
        }

        auto packet_index_it = std::ranges::lower_bound(packet_indices, packet_index);
        if ((packet_index_it == packet_indices.end()) || (*packet_index_it != packet_index)) {
            assert(packet_indices.size() != packet_indices.capacity()); // There should be an external check to prevent this to begin with.
            size_t index = std::distance(packet_indices.begin(), packet_index_it);
            packet_indices.insert(packet_index_it, packet_index);
            payload_type &payload = payloads[index];
            payload.assign_range(buffer);
        } else {
            if constexpr (DEBUG) {
                if (*packet_index_it == packet_index) {
                    assert(std::ranges::equal(payloads[std::distance(packet_indices.begin(), packet_index_it)], buffer));
                }
            }
        }
    }

    void remove_packet(Packet_Index packet_index) {
        auto packet_index_it = std::ranges::lower_bound(packet_indices, packet_index);
        if ((packet_index_it != packet_indices.end()) && (*packet_index_it == packet_index)) {
            auto payload_it = payloads.begin() + std::distance(packet_indices.begin(), packet_index_it);
            packet_indices.erase(packet_index_it);
            payloads.erase(payload_it);
        }
    }
private:
    inplace_vector<Packet_Index, STREAM_MAX_PACKET_COUNT> packet_indices;
    inplace_vector<inplace_vector<std::byte, PAYLOAD_SIZE>, STREAM_MAX_PACKET_COUNT> payloads;
};

namespace Outbound {

struct Burst : Message_Info {
    std::vector<std::byte> payload;
    uint64_t packet_count = 0;
    std::span<const std::byte> packet_span(Packet_Index packet_index) const;
};

struct Stream : Message_Info {
    Stream_Map storage;
    std::optional<uint64_t> packet_count = 0; // Add when finished.
    Packet_Index next_packet_index = 0;
};

struct State : detail::Module_Logger_Type {
    variant_map<Message_Index, Burst, Stream> messages;
    Message_Index next_message_index = 0;
    void reset();
    Burst &create_burst(Message_Type type, std::span<const std::byte> payload);
    Burst &get(Message_Index message_index);
    bool handled(Message_Index message_index) const;
    void handle(Message_Index message_index);
private:
    Index_Tracking indices;
};

}

struct Message_Manager_Handle_Storage {
    Message_Manager_Handle_Storage() {
        not_full_event.signal();
    }

    std::span<std::byte> next_write_span() {
        lock lock{ mutex };

        if (full()) {
            throw std::runtime_error("Next write span requeted while queue is full");
        }

        if (pending_write) {
            throw std::runtime_error("Pending write");
        }

        if (non_interval_sized_span_returned) {
            throw std::runtime_error("The last write was not the size of a full interval - should this handle have finished?");
        }

        pending_write = true;

        std::span<std::byte> interval = get_tail_interval();
        return interval;
    }

    void finish_write(size_t bytes_written) {
        lock lock{ mutex };

        if (!pending_write) {
            throw std::runtime_error("No write was pending");
        }

        if (bytes_written > INTERVAL_SIZE) {
            throw std::invalid_argument(std::format("Invalid number of bytes written ({} is greater than interval size {})", bytes_written, INTERVAL_SIZE));
        }

        if (bytes_written < INTERVAL_SIZE) {
            non_interval_sized_span_returned = true;
        }

        pending_write = false;

        if (empty()) {
            not_empty_event.signal();
        }

        ++tail;
        tail_byte += bytes_written;

        if (full()) {
            not_full_event.reset();
        }
    }

    std::span<const std::byte> next_read_span() {
        lock lock{ mutex };

        if (empty()) {
            throw std::runtime_error("Can't get read span while empty");
        }

        if (pending_read) {
            throw std::runtime_error("Pending read");
        }

        size_t start = (head * INTERVAL_SIZE) % BUFFER_SIZE;
        size_t end = std::min(start + INTERVAL_SIZE, tail_byte) % BUFFER_SIZE;

        size_t bytes_read = end - start;
        if (bytes_read > INTERVAL_SIZE) {
            throw std::runtime_error("Invalid state");
        }

        return std::span<const std::byte>{ buffer.begin() + start, buffer.begin() + end };
    }

    void finish_read() {
        lock lock{ mutex };

        if (!pending_read) {
            throw std::runtime_error("No read was pending");
        }

        if (full()) {
            not_full_event.signal();
        }

        pending_read = false;
        ++head;

        if (empty()) {
            not_empty_event.reset();
        }
    }

    handle_type producer_synchronisation_handle() const {
        return not_full_event.base();
    }
private:
    // TODO: Make this account for non-interval-aligned tail_byte when writing the head variant.
    std::span<std::byte> get_tail_interval() {
        static_assert(even<PACKET_COUNT>);
        size_t interval_index = tail & (PACKET_COUNT - 1);
        std::span<std::byte> interval{ buffer.begin() + INTERVAL_SIZE * interval_index, INTERVAL_SIZE };
        return interval;
    }

    bool full() const {
        return (tail - head) == PACKET_COUNT;
    }

    bool empty() const {
        return tail == head;
    }

    static constexpr size_t PACKET_COUNT = 64;
    static constexpr size_t INTERVAL_SIZE = PAYLOAD_SIZE;
    static constexpr size_t BUFFER_SIZE = INTERVAL_SIZE * PACKET_COUNT;
    std::array<Packet_Index, PACKET_COUNT> unacknowledged_packet_indices;
    Packet_Index head = 0;
    Packet_Index tail = 0;
    size_t tail_byte = 0;
    std::array<std::byte, BUFFER_SIZE> buffer;
    mutex mutex;
    event not_empty_event;
    event not_full_event;
    bool pending_write = false;
    bool pending_read = false;
    bool non_interval_sized_span_returned = false;
};

struct Message_Manager_Handle {
    Message_Manager_Handle(struct Message_Manager *message_manager, Message_Index message_index, size_t message_manager_generation) : message_manager{ message_manager }, message_index{ message_index }, message_manager_generation{ message_manager_generation } {}

    handle_type producer_synchronisation_handle() const {
        return storage.producer_synchronisation_handle();
    }
private:
    Message_Manager_Handle_Storage storage;
    struct Message_Manager *const message_manager;
    const Message_Index message_index;
    const size_t message_manager_generation;
};

struct Message_Manager : detail::Module_Logger_Type {
    Message_Manager();
    Unbounded_Signal_Queue<msg::message_in> messages_in;
    Signal_Queue<msg::message_out, 64> messages_out;
    void set();
    void reset();
private:
    std::atomic<size_t> generation = 0;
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
    Outbound::State outbound;
    void loop();
    void acknowledge(Message_Index message_index);
    void handle_missing_packets_request(Reader &reader);
    void handle_application_data(const Packet_Header &header, std::span<const std::byte> payload);
    void handle_acknowledgement(Reader &reader);
    [[nodiscard]] std::span<const std::byte> get_packet(Outbound::Burst &message, Packet_Index packet_index);
};

}

}