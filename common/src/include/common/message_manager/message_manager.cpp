#include "message_manager.hpp"

#include <common/stream.hpp>

#pragma region Packet Writer

struct Packet_Writer : private lib::writer {
    using writer::position;
    using writer::put;
    using writer::remaining;
    size_t packets_sent = 0;

    Packet_Writer(std::span<std::byte> buffer) : writer{ buffer } {}

    template <typename F>
    void drain(F drain_functor) {
        drain_functor(std::distance(buffer.begin(), this->head));
        this->head = buffer.begin();
        packets_sent++;
    }

    template <typename F>
    void ensure_can_put(size_t byte_count, F drain_functor) {
        if (!can_put(byte_count)) {
            drain(drain_functor);
        }
    }
};

#pragma endregion

#pragma region Formatters

template <>
struct std::formatter<lib::mm::Message_Type> {
    constexpr auto parse(auto &context) {
        return context.begin();
    }

    auto format(lib::mm::Message_Type message_type, auto &context) const {
        return std::format_to(context.out(), "{}", stringify(message_type));
    }
private:
    static std::string_view stringify(lib::mm::Message_Type message_type) {
        using enum lib::mm::Message_Type;
        switch (message_type) {
        case Null: return "Null";
        case Application_Data: return "Application Data";
        case Acknowledgement: return "Acknowledgement";
        case Request_Missing_Packets: return "Request Missing Packets";
        default: {
            throw std::runtime_error(std::format("Attempting to stringify unexpected message type {}", static_cast<std::underlying_type_t<lib::mm::Message_Type>>(message_type)));
        }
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
struct std::formatter<lib::mm::Outbound::Burst> {
    constexpr auto parse(auto &context) {
        return context.begin();
    }

    constexpr auto format(const lib::mm::Outbound::Burst &message, auto &context) const {
        return std::format_to(context.out(), "{}", static_cast<const lib::mm::Message_Info &>(message));
    }
};

template <>
struct std::formatter<lib::mm::Inbound_Message> {
    constexpr auto parse(auto &context) {
        return context.begin();
    }

    constexpr auto format(const lib::mm::Inbound_Message &message, auto &context) const {
        return std::format_to(context.out(), "{}", static_cast<const lib::mm::Message_Info &>(message));
    }
};

template <>
struct std::formatter<lib::mm::Packet_Header> {
    constexpr auto parse(auto &context) {
        return context.begin();
    }

    constexpr auto format(const lib::mm::Packet_Header &header, auto &context) const {
        return std::format_to(context.out(), "{{ message: {}, packet_index: {}, packet_count: {} }}", header.message, header.packet_index, header.packet_count);
    }
};

#pragma endregion

namespace lib {

namespace mm {

void Index_Tracking::reset() {
    lowest_unhandled = 0;
    handled.clear();
}

bool Index_Tracking::is_handled(Message_Index message_index) const {
    if (message_index < lowest_unhandled) {
        return true;
    }

    return std::ranges::binary_search(handled, message_index);
}

void Index_Tracking::handle(Message_Index index) {
    if (is_handled(index)) {
        return;
    }

    if (index == lowest_unhandled) {
        lowest_unhandled++;
    } else {
        auto it = std::ranges::lower_bound(handled, index);
        handled.insert(it, index);
    }

    auto it = std::ranges::find_if(handled, [this](auto index) {
        if (index == lowest_unhandled) {
            lowest_unhandled++;
            return true;
        } else {
            return false;
        }
    });

    auto right_subrange = std::ranges::rotate(handled, it);
    handled.resize(std::distance(handled.begin(), right_subrange.begin()));
}

bool Inbound_Message::complete() const {
    return std::ranges::all_of(packet_statuses, std::identity());
}

size_t Inbound_Message::remaining() const {
    return packet_count - std::ranges::count(packet_statuses, true);
}

void Inbound_State::reset() {
    messages.clear();
    indices.reset();
    highest_index_encountered_plus_one = 0;
}

void Inbound_State::mark_seen(Message_Index message_index) {
    if (message_index >= highest_index_encountered_plus_one) {
        highest_index_encountered_plus_one = message_index + 1;
    }
}

bool Inbound_State::message_index_not_encountered(Message_Index message_index) const {
    if (indices.is_handled(message_index)) {
        return false;
    }

    return !std::ranges::binary_search(messages, message_index, {}, &Inbound_Message::index);
}

Inbound_Message Inbound_State::create_inbound(const Packet_Header &header) {
    if (header.packet_count == 0) {
        throw std::runtime_error("Expected non-zero packet count");
    }

    Inbound_Message message;
    static_cast<Message_Info &>(message) = header.message;
    message.packet_count = header.packet_count;
    message.payload.resize(header.packet_count * PAYLOAD_SIZE);
    message.packet_statuses.resize(header.packet_count);
    print_verbose("Inbound message: {} ({} bytes)", message, message.payload.size());
    return message;
}

void Inbound_State::put_packet(Inbound_Message &message, const Packet_Header &header, std::span<const std::byte> payload) {
    if (header.packet_index >= message.packet_count) {
        throw std::runtime_error(std::format("Inbound_Message::put_packet: Packet index {} is greater or equal to packet count {}", header.packet_index, message.packet_count));
    }

    if (!message.packet_statuses[header.packet_index]) {
        message.packet_statuses[header.packet_index] = true;
    } else {
        return;
    }

    bool is_last_packet = header.packet_index == (message.packet_count - 1);
    size_t write_start = header.packet_index * PAYLOAD_SIZE;
    size_t write_end = is_last_packet ? (write_start + payload.size()) : (write_start + PAYLOAD_SIZE);
    if (is_last_packet) {
        print_verbose("Got last packet for {}; size is {}", message, write_end);
        message.payload.resize(write_end);
    }

    std::ranges::copy(payload, message.payload.begin() + write_start);
}

std::vector<Inbound_Message>::iterator Inbound_State::get(const Packet_Header &header, std::span<const std::byte> payload) {
    if (indices.is_handled(header.message.index)) {
        return messages.end();
    }

    auto it = binary_find(messages, header.message.index, &Inbound_Message::index);

    if (it == messages.end()) {
        if (header.packet_count == 0) {
            throw std::runtime_error("Expected non-zero packet count");
        }

        Inbound_Message message = create_inbound(header);
        it = std::ranges::lower_bound(messages, header.message.index, {}, &Inbound_Message::index);
        it = messages.insert(it, std::move(message));
    }

    Inbound_Message &message = *it;
    put_packet(message, header, payload);
    return it;
}

namespace Outbound {

std::span<const std::byte> Burst::packet_span(Packet_Index packet_index) const {
    size_t start = packet_index * PAYLOAD_SIZE;
    bool is_last_packet = packet_index == (packet_count - 1);
    size_t end = is_last_packet ? payload.size() : (start + PAYLOAD_SIZE);
    size_t size = end - start;
    return std::span{ std::next(payload.begin(), start), size };
}

void State::reset() {
    messages.clear();
    indices.reset();
    next_message_index = 0;
}

void State::handle(Message_Index message_index) {
    indices.handle(message_index);

    if (messages.erase(message_index)) {
        print_verbose("Removed outbound message index {} and associated message data", message_index);
    } else {
        print_warn("Removed outbound message index {} but no message data was found", message_index);
    }
}

Burst &State::create_burst(Message_Type type, std::span<const std::byte> payload) {
    if (payload.empty()) {
        throw std::runtime_error(std::format("Shouldn't create empty outbound message"));
    }

    Burst message;
    message.payload = std::vector<std::byte>(payload.begin(), payload.end());
    message.index = next_message_index++;
    message.type = type;
    message.packet_count = (payload.size() / PAYLOAD_SIZE) + ((payload.size() % PAYLOAD_SIZE) > 0);

    auto it = messages.set<Burst>(message.index, std::move(message));
    return (*it).second;
}

void Stream::Storage::add_packet(Packet_Index packet_index, std::vector<std::byte> &&buffer) {
    if (buffer.size() > payload_type::capacity()) {
        throw std::runtime_error("Payload too large");
    }

    auto packet_index_it = std::ranges::lower_bound(packet_indices, packet_index);
    if ((packet_index_it == packet_indices.end()) || (*packet_index_it != packet_index)) {
        assert(packet_indices.size() != packet_indices.capacity()); // There should be an external check to prevent this to begin with.
        size_t payload_index = std::distance(packet_indices.begin(), packet_index_it);
        packet_indices.insert(packet_index_it, packet_index);
        payload_type &payload = payloads[payload_index];
        payload.assign_range(buffer);
    } else {
        if constexpr (DEBUG) {
            if (*packet_index_it == packet_index) {
                assert(std::ranges::equal(payloads[std::distance(packet_indices.begin(), packet_index_it)], buffer));
            }
        }
    }
}

void Stream::Storage::remove_packet(Packet_Index packet_index) {
    auto packet_index_it = std::ranges::lower_bound(packet_indices, packet_index);
    if ((packet_index_it != packet_indices.end()) && (*packet_index_it == packet_index)) {
        auto payload_it = payloads.begin() + std::distance(packet_indices.begin(), packet_index_it);
        packet_indices.erase(packet_index_it);
        payloads.erase(payload_it);
    }
}

std::pair<Message_Index, std::reference_wrapper<Stream>> State::create_stream() {
    auto it = messages.emplace<Stream>(next_message_index++);
    Message_Index message_index = (*it).first;
    Stream &stream = (*it).second;
    return std::make_pair<Message_Index, std::reference_wrapper<Stream>>(std::forward<Message_Index>(message_index), stream);
}

Burst &State::get(Message_Index message_index) {
    // TODO: Make this work for streams as well.
    Burst &message = messages.get<Burst>(message_index);
    return message;
}

bool State::handled(Message_Index message_index) const {
    return indices.is_handled(message_index);
}

}

Handle::Storage::Storage() {
    not_full_event.signal();
}

std::span<std::byte> Handle::Storage::next_write_span() {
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

void Handle::Storage::finish_write(size_t bytes_written) {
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

std::span<const std::byte> Handle::Storage::next_read_span() {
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

void Handle::Storage::finish_read() {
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

handle_type Handle::Storage::producer_synchronisation_handle() const {
    return not_full_event.base();
}

handle_type Handle::Storage::consumer_synchronisation_handle() const {
    return not_empty_event.base();
}

std::span<std::byte> Handle::Storage::get_tail_interval() {
    static_assert(even<PACKET_COUNT>);
    size_t interval_index = tail & (PACKET_COUNT - 1);
    std::span<std::byte> interval{ buffer.begin() + INTERVAL_SIZE * interval_index, INTERVAL_SIZE };
    return interval;
}

bool Handle::Storage::full() const {
    return (tail - head) == PACKET_COUNT;
}

bool Handle::Storage::empty() const {
    return tail == head;
}

Handle::Handle(struct Message_Manager *message_manager, Message_Index message_index, size_t message_manager_generation) : message_manager{ message_manager }, message_index{ message_index }, message_manager_generation{ message_manager_generation } {}

Response_Handle::Response_Handle(Handle handle) : Handle{ handle } {}

Response_Handle *Message_Manager::create_response_handle() {
    lock lock{ mutex };

    // TODO: This is for producers only for now.
    std::pair<Message_Index, Outbound::Stream &> create_result = outbound.create_stream();
    auto emplace_result = handles.try_emplace(create_result.first, Handle{ this, create_result.first, generation.load(std::memory_order_relaxed) });

    if (!emplace_result.second) {
        throw std::runtime_error("Failed to emplace stream");
    }

    auto &it = *emplace_result.first;
    Response_Handle &handle = it.second;
    return &handle;
}

void Request_Handle::buffer_consumed(Packet_Index packet_index) {
    this->message_manager->messages_in.push(msg::Stream_Buffer_Consumed{ this->message_index, packet_index });
}

Message_Manager::Message_Manager() {}

void Message_Manager::send_data(std::span<const std::byte> packet) {
    messages_out.push(msg::Send{ std::vector<std::byte>{ packet.begin(), packet.end() } });
}

void Message_Manager::handle_outbound(std::span<const std::byte> payload) {
    print_verbose("Sending {}-byte payload", payload.size());

    Outbound::Burst &message = outbound.create_burst(Message_Type::Application_Data, payload);
    for (Packet_Index i = 0; i < message.packet_count; i++) {
        std::span<const std::byte> packet_data = get_packet(message, i);
        send_data(packet_data);
    }
}

void Message_Manager::handle_inbound(std::span<const std::byte> payload) {
    reader reader(payload);
    Packet_Header header;
    reader.read(&header);

    print_verbose("Received {} bytes: {}", payload.size(), header);

    inbound.mark_seen(header.message.index);

    using enum Message_Type;
    switch (header.message.type) {
    case Application_Data:
        handle_application_data(header, reader.remaining_span());
        break;
    case Request_Missing_Packets:
        handle_missing_packets_request(reader.remaining_span());
        inbound.indices.handle(header.message.index);
        break;
    case Acknowledgement:
        handle_acknowledgement(reader.remaining_span());
        inbound.indices.handle(header.message.index);
        break;
    default:
        throw std::runtime_error(std::format("Unidentified message type {}", header.message.type));
    }
}

std::span<std::byte> Message_Manager::get_payload_buffer() {
    return std::span{ std::next(send_buffer.begin(), sizeof(Packet_Header)), send_buffer.end() };
}

void Message_Manager::write_packet_header(Message_Type message_type) {
    Packet_Header header;
    header.message.index = outbound.next_message_index++;
    header.message.type = message_type;
    header.packet_count = 1;
    header.packet_index = 0;
    std::ranges::copy(wrap(header), send_buffer.begin());
}

void Message_Manager::reset() {
    lock lock{ mutex };

    print_debug("Reset");

    thread.join();

    print_debug("Reset complete");

    inbound.reset();
    outbound.reset();
}

void Message_Manager::request_missing_packets() {
    auto drain_func = [&](size_t payload_byte_count) {
        write_packet_header(Message_Type::Request_Missing_Packets);
        std::span<const std::byte> packet{ send_buffer.begin(), sizeof(Packet_Header) + payload_byte_count };
        send_data(packet);
    };

    Packet_Writer writer{ get_payload_buffer() };

    auto message_completely_missing = [&](Message_Index message_index) {
        return inbound.message_index_not_encountered(message_index);
    };
    auto request_completely_missing_message = [&](Message_Index message_index) {
        static constexpr size_t SIZE_REQUIRED = sizeof(Message_Index) + sizeof(uint64_t); // Message index and packet index count (-1).
        writer.ensure_can_put(SIZE_REQUIRED, drain_func);
        writer.put(message_index);
        writer.put(static_cast<uint64_t>(-1));
        print_debug("Requesting entirety of message index {}", message_index);
    };
    auto request_partially_missing_message = [&](Inbound_Message &message) {
        static constexpr size_t SIZE_REQUIRED = sizeof(Message_Index) + sizeof(uint64_t) + sizeof(Packet_Index); // Message index and packet index count of at least 1 and packet indices.
        uint64_t indices_remaining = std::ranges::count(message.packet_statuses, false);
        uint64_t indices_remaining_this_packet = 0;
        auto missing_packet_indices = std::ranges::iota_view(0llu, message.packet_count) | std::views::filter([&message](Packet_Index packet_index) { return !message.packet_statuses[packet_index]; });
        for (Packet_Index packet_index : missing_packet_indices) {
            print_debug("Requesting packet {} from message {}", packet_index, message.index);
            if (indices_remaining_this_packet == 0) {
                writer.ensure_can_put(SIZE_REQUIRED, drain_func);
                writer.put(message.index);
                indices_remaining_this_packet = std::min(indices_remaining, (writer.remaining() - sizeof(uint64_t)) / sizeof(Packet_Index));
                writer.put(indices_remaining_this_packet);
            }

            writer.put(packet_index);
            indices_remaining_this_packet--;
            indices_remaining--;
        }
    };

    auto completely_missing_messages = std::ranges::iota_view(inbound.indices.lowest_unhandled, inbound.highest_index_encountered_plus_one) | std::views::filter(message_completely_missing);
    std::ranges::for_each(completely_missing_messages, request_completely_missing_message);

    std::ranges::for_each(inbound.messages, request_partially_missing_message);

    if (writer.position() != 0) {
        writer.drain(drain_func);
    }

    if (writer.packets_sent > 0) {
        print_info("Sent {} packets in respect of missing packet indices", writer.packets_sent);
    }
}

void Message_Manager::acknowledge(Message_Index message_index) {
    auto drain_func = [&](size_t payload_byte_count) {
        write_packet_header(Message_Type::Acknowledgement);
        std::span<const std::byte> packet{ send_buffer.begin(), sizeof(Packet_Header) + payload_byte_count };
        send_data(packet);
    };

    Message_Index start_index = inbound.indices.lowest_unhandled;
    inbound.indices.handle(message_index);
    Message_Index end_index = inbound.indices.lowest_unhandled;

    if (start_index == end_index) {
        print_verbose("Can't acknowledge message index {} because the next unacknowledged message index is {}", message_index, inbound.indices.lowest_unhandled);
        return;
    }

    print_verbose("Acknowledging messages {} through {}", start_index, end_index);

    Packet_Writer writer(get_payload_buffer());

    for (Message_Index current_message_index : std::ranges::iota_view(start_index, end_index)) {
        writer.ensure_can_put(sizeof(Message_Index), drain_func);
        writer.put(current_message_index);
    }

    if (writer.position() != 0) {
        writer.drain(drain_func);
    }

    print_verbose("Acknowledged {} messages; next unacknowledged message index is {}", end_index - start_index, inbound.indices.lowest_unhandled);
}

void Message_Manager::handle_missing_packets_request(std::span<const std::byte> payload) {
    reader reader{ payload };
    while (reader.remaining() > 0) {
        reader.ensure_can_read(sizeof(Message_Index) + sizeof(uint64_t), "Failed while reading message index and packet index count");

        Message_Index message_index = reader.get<Message_Index>();
        uint64_t packet_index_count = reader.get<uint64_t>();

        bool resend_entire_message = packet_index_count == static_cast<uint64_t>(-1);

        if (resend_entire_message) {
            if (outbound.handled(message_index)) {
                print_warn("Message {} requested in full but already acknowledged by other party", message_index);
                continue;
            }

            Outbound::Burst &message = outbound.get(message_index);
            for (Packet_Index packet_index : std::ranges::iota_view(0llu, message.packet_count)) {
                std::span<const std::byte> packet = get_packet(message, packet_index);
                send_data(packet);
            }

            print_verbose("Resent message {} in full", message);
        } else {
            size_t read_size = sizeof(Packet_Index) * packet_index_count;
            reader.ensure_can_read(read_size, "Not enough data for packet index count {}", packet_index_count);

            if (outbound.handled(message_index)) {
                reader.advance(read_size);
                print_warn("Message {} requested in full but already acknowledged by other party", message_index);
                continue;
            }

            Outbound::Burst &message = outbound.get(message_index);
            for (uint64_t i = 0; i < packet_index_count; ++i) {
                Packet_Index packet_index = reader.get<Packet_Index>();
                std::span<const std::byte> packet = get_packet(message, packet_index);
                send_data(packet);
            }

            print_verbose("Resent {} packets for {} in full", packet_index_count, message);
        }
    }
}

void Message_Manager::handle_application_data(const Packet_Header &header, std::span<const std::byte> payload) {
    auto it = inbound.get(header, payload);

    if (it == inbound.messages.end()) {
        print_verbose("Already handled message index {}", header.message.index);
        return;
    }

    Inbound_Message &message = *it;
    if (message.complete()) {
        print_verbose("Completion of{}", message);
        acknowledge(message.index);
        messages_out.push(msg::Completed_Message{ std::move(message.payload) });
        inbound.messages.erase(it);
    } else {
        print_verbose("{} packets remain for message index {}", message.remaining(), message.index);
    }
}

void Message_Manager::handle_acknowledgement(std::span<const std::byte> payload) {
    reader reader{ payload };
    while (reader.remaining() > 0) {
        reader.ensure_can_read(sizeof(Message_Index), "No message index");
        Message_Index message_index = reader.get<Message_Index>();
        outbound.handle(message_index);
    }
}

[[nodiscard]] std::span<const std::byte> Message_Manager::get_packet(Outbound::Burst &message, Packet_Index packet_index) {
    if (packet_index >= message.packet_count) {
        throw std::runtime_error(std::format("Packet index {} is greater or equal to packet count {} (requested for message index {})", packet_index, message.packet_count, message.index));
    }

    lib::writer writer{ send_buffer };
    Packet_Header header;
    header.message = static_cast<Message_Info &>(message);
    header.packet_index = packet_index;
    header.packet_count = message.packet_count;

    writer.put(&header, sizeof(header));

    std::span<const std::byte> buffer = message.packet_span(packet_index);
    writer.put(buffer.data(), buffer.size());
    std::span<const std::byte> packet{ send_buffer.begin(), writer.position() };
    return packet;
}

void Message_Manager::loop() {
    auto handlers = overloads{
        [this](msg::Receive &event) {
            print_debug("Received {} bytes of data", event.buffer.size());
            handle_inbound(std::move(event.buffer));
        },
        [this](msg::Send &event) {
            print_debug("Sending {} bytes of application data", event.buffer.size());
            handle_outbound(std::move(event.buffer));
        },
        [this](msg::Request_Missing_Packets) {
            request_missing_packets();
        },
        [](msg::Stream_Buffer_Consumed &) {
            throw std::runtime_error("TODO");
        }
    };

    wait_pool.add(0, thread);
    wait_pool.add(1, messages_in.synchronisation_handle());

    while (true) {
        uint32_t wait_result = wait_pool.wait();
        switch (wait_result) {
        case 0: {
            print_debug("Stop token set");
            goto FINISHED;
        }
        case 1: {
            msg::message_in message_in = messages_in.pop();
            std::visit(handlers, message_in);
            break;
        }
        default: {
            throw std::runtime_error("Invalid wait result");
        }
        }
    }
FINISHED:;
}

void Message_Manager::set() {
    lock lock{ mutex };
    print_debug("Set");
    thread = jthread{ &Message_Manager::thread_entry, this, "Msg Mgr" };
}

threads::return_type Message_Manager::thread_entry(threads::argument_type argument) {
    Message_Manager *object = reinterpret_cast<Message_Manager *>(argument);
    object->loop();
    return {};
}

}

}