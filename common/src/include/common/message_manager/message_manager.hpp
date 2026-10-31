#pragma once

#include <common/base.hpp>
#include <common/utility/utility.hpp>
#include <common/log/log.hpp>

namespace lib {

namespace mm {

template <typename T>
concept Connection_Type = requires(T *connection, std::span<const std::byte> buffer) {
    { connection->send(buffer) } -> std::same_as<void>;
    { connection->handle_completed_message(buffer) } -> std::same_as<void>;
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
    void drain(F drain_functor) {
        std::span<std::byte> written{ buffer.begin(), this->head };
        drain_functor(written);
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

}

}

#pragma region Formatters
template <>
struct std::formatter<lib::mm::MESSAGE_TYPE> {
    constexpr auto parse(auto &context) {
        return context.begin();
    }

    auto format(lib::mm::MESSAGE_TYPE message_type, auto &context) const {
        return std::format_to(context.out(), "{}", stringify(message_type));
    }

    static std::string_view stringify(lib::mm::MESSAGE_TYPE message_type) {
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

    auto format(const lib::mm::Message_Info &message_info, auto &context) const {
        return std::format_to(context.out(), "{{ message_index: {}, message_type: {} }}", message_info.index, message_info.type);
    }
};

template <>
struct std::formatter<lib::mm::Packet_Info> {
    constexpr auto parse(auto &context) {
        return context.begin();
    }

    auto format(const lib::mm::Packet_Info &packet_info, auto &context) const {
        return std::format_to(context.out(), "{{ packet_index: {}, packet_count: {} }}", packet_info.index, packet_info.count);
    }
};

template <>
struct std::formatter<lib::mm::Packet_Header> {
    constexpr auto parse(auto &context) {
        return context.begin();
    }

    auto format(const lib::mm::Packet_Header &h, auto &context) const {
        return std::format_to(context.out(), "{{ message: {}, packet: {} }}", h.message, h.packet);
    }
};
#pragma endregion

namespace lib {

namespace mm {

template <Connection_Type Connection>
struct Message_Manager {
    std::vector<std::byte> send_buffer = std::vector<std::byte>(PACKET_SIZE);

    Message_Manager(Connection *connection) : connection(connection) {}

    void send_application_data(std::span<const std::byte> buffer) {
        print_verbose("Message_Manager::send: Sending {}-byte payload", buffer.size());

        Outbound_Message message = create_outbound(MESSAGE_TYPE_APPLICATION_DATA, buffer);
        for (uint64_t i = 0; i < message.packet_count; i++) {
            std::span<const std::byte> packet_data = get_packet(message, i);
            connection->send(packet_data);
        }

        outbound.messages.push_back(std::move(message));
    }

    void receive(std::span<const std::byte> payload) {
        Reader reader(payload);
        Packet_Header header;
        reader.read(&header);

        print_verbose("Received {} bytes: {}", payload.size(), header);

        switch (header.message.type) {
        case MESSAGE_TYPE_APPLICATION_DATA:
            return handle_application_data(header, reader.remaining_span());
        case MESSAGE_TYPE_REQUEST_MISSING_PACKETS:
            return handle_missing_packets_request(header, reader);
        case MESSAGE_TYPE_ACKNOWLEDGEMENT:
            return handle_acknowledgement(header, reader);
        default:
            throw std::runtime_error(std::format("Unidentified message type {}", static_cast<std::underlying_type_t<MESSAGE_TYPE>>(header.message.type)));
        }
    }

    std::span<std::byte> get_payload_buffer() {
        return std::span{ std::next(send_buffer.begin(), sizeof(Packet_Header)), send_buffer.end() };
    }

    void write_packet_header(const MESSAGE_TYPE &message_type) {
        Packet_Header header;
        header.message.index = get_next_message_index();
        header.message.type = message_type;
        header.packet.count = 1;
        header.packet.index = 0;
        std::ranges::copy(wrap(header), send_buffer.begin());
    }

    void request_missing_packets() {
        auto drain_func = [&](std::span<const std::byte> packet) {
            write_packet_header(MESSAGE_TYPE_REQUEST_MISSING_PACKETS);
            connection->send(packet);
        };

        Packet_Writer writer{ get_payload_buffer() };

        auto message_completely_missing = [&](uint64_t message_index) { return inbound.message_index_not_encountered(message_index); };
        auto request_completely_missing_message = [&](uint64_t message_index) {
            static constexpr size_t SIZE_REQUIRED = sizeof(uint64_t) + sizeof(uint64_t); // Message index and packet index count (-1).;
            writer.ensure_can_put(SIZE_REQUIRED, drain_func);
            writer.put(message_index);
            writer.put(static_cast<uint64_t>(-1));
            print_debug("Requesting entirety of message index {}", message_index);
        };
        auto request_partially_missing_message = [&](Inbound_Message &message) {
            static constexpr size_t SIZE_REQUIRED = sizeof(uint64_t) + sizeof(uint64_t) + sizeof(uint64_t); // Message index and packet index count of at least 1 and packet indices.
            uint64_t indices_remaining = std::ranges::count(message.packet_statuses, false);
            uint64_t indices_remaining_this_packet = 0;
            auto missing_packet_indices = std::ranges::iota_view(message.packet_count) | std::views::filter([&message](uint64_t packet_index) { return !message.packet_statuses[packet_index]; });
            for (uint64_t packet_index : missing_packet_indices) {
                if (indices_remaining_this_packet == 0) {
                    writer.ensure_can_put(SIZE_REQUIRED, drain_func);
                    writer.put(message.info.index);
                    indices_remaining_this_packet = std::min(indices_remaining, (writer.remaining() - sizeof(uint64_t)) / sizeof(uint64_t));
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
            print_info("Message_Manager::request_missing_packets: Sent {} packets in respect of missing packet indices", writer.packets_sent);
        }
    }
private:
    Connection *connection = nullptr;
    Inbound_State inbound;
    Outbound_State outbound;

    void acknowledge(uint64_t message_index) {
        auto drain_func = [&](std::span<const std::byte> packet) {
            write_packet_header(MESSAGE_TYPE_ACKNOWLEDGEMENT);
            connection->send(packet);
        };

        print_info("Message index {} is complete", message_index);

        uint64_t start_index = inbound.indices.lowest_unhandled;
        inbound.indices.handle(message_index);
        uint64_t end_index = inbound.indices.lowest_unhandled;

        if (start_index == end_index) {
            print_verbose("Message_Manager::acknowledge: Can't acknowledge message index {} because the next unacknowledged message index is {}", message_index, inbound.indices.lowest_unhandled);
            return;
        }

        print_info("Acknowledging messages {} through {}", start_index, end_index);

        Packet_Writer writer(get_payload_buffer());

        for (uint64_t message_index : std::ranges::iota_view(start_index, end_index)) {
            writer.ensure_can_put(sizeof(uint64_t), drain_func);
            writer.put(message_index);
        }

        if (writer.position() != 0) {
            writer.drain(drain_func);
        }

        print_verbose("Message_Manager::acknowledge: Acknowledged {} messages; next unacknowledged message index is {}", end_index - start_index, inbound.indices.lowest_unhandled);
    }

    uint64_t get_next_message_index() {
        uint64_t message_index = outbound.next_message_index.fetch_add(1);
        return message_index;
    }

    void handle_missing_packets_request(Packet_Header &header, Reader &reader) {
        auto ensure_can_read = [&](size_t byte_count, std::string_view reason_for_failure) {
            if (!(reader.remaining() >= byte_count)) {
                throw std::runtime_error(std::format("Reading missing packet request failed (expected to be able to read {} bytes but {} are available): {}", byte_count, reader.remaining(), reason_for_failure));
            }
        };

        auto get_message = [&](uint64_t message_index) -> Outbound_Message & {
            auto message_it = std::ranges::find(outbound.messages, message_index, [](const Outbound_Message &o) { return o.info.index; });
            if (message_it != outbound.messages.end()) {
                return *message_it;
            } else {
                throw std::runtime_error(std::format("Message_Manager::handle_missing_packets_request: Outbound message {} is missing", message_index));
            }
        };

        auto resend_entire_message = [&](uint64_t message_index) {
            if (outbound.indices.is_handled(message_index)) {
                print_warn("Message_Manager::handle_missing_packets_request: Message {} requested in full but already acknowledged by other party", message_index);
                return;
            }

            Outbound_Message &message = get_message(message_index);
            for (uint64_t packet_index : std::ranges::iota_view(message.packet_count)) {
                std::span<const std::byte> packet = get_packet(message, packet_index);
                connection->send(packet);
            }

            print_verbose("Message_Manager::handle_missing_packets_request: Resent message {} in full", message.info);
        };

        auto resend_specified_packets = [&](uint64_t message_index, uint64_t packet_index_count) {
            size_t read_size = sizeof(uint64_t) * packet_index_count;
            ensure_can_read(read_size, std::format("Not enough data for packet index count {}", packet_index_count));

            if (outbound.indices.is_handled(message_index)) {
                reader.advance(read_size);
                print_warn("Message_Manager::handle_missing_packets_request: Message {} requested in full but already acknowledged by other party", message_index);
                return;
            }

            Outbound_Message &message = get_message(message_index);
            for (uint64_t i : std::ranges::iota_view(packet_index_count)) {
                uint64_t packet_index = reader.get<uint64_t>();
                std::span<const std::byte> packet = get_packet(message, packet_index);
                connection->send(packet);
            }

            print_verbose("Message_Manager::handle_missing_packets_request: Resent {} packets for message {} in full", packet_index_count, message.info);
        };

        while (reader.remaining() > 0) {
            ensure_can_read(sizeof(uint64_t) * 2, "Failed while reading message index and packet index count");
            uint64_t message_index = reader.get<uint64_t>();
            uint64_t packet_index_count = reader.get<uint64_t>();
            bool for_entire_message = packet_index_count == static_cast<uint64_t>(-1);
            if (for_entire_message) {
                resend_entire_message(message_index);
            } else {
                resend_specified_packets(message_index, packet_index_count);
            }
        }

        inbound.indices.handle(header.message.index);
    }

    void handle_application_data(const Packet_Header &header, std::span<const std::byte> payload) {
        if (header.message.index >= inbound.highest_index_encountered_plus_one) {
            inbound.highest_index_encountered_plus_one = header.message.index + 1;
        }

        auto it = std::ranges::find(inbound.messages, header.message.index, [](const Inbound_Message &m) { return m.info.index; });
        if (it == inbound.messages.end()) {
            if (inbound.indices.is_handled(header.message.index)) {
                print_verbose("Message_Manager::handle_application_data: Client ready received");
                return;
            }

            Inbound_Message message = create_inbound(header);
            put_packet(message, header, payload);
            if (message.complete()) {
                print_info("Inplace completion of message index {}", message.info.index);
                acknowledge(message.info.index);
                connection->handle_completed_message(message.payload);
            } else {
                auto insert_it = std::ranges::lower_bound(inbound.messages, header.message.index, std::less<>(), [](const Inbound_Message &m) { return m.info.index; });
                inbound.messages.insert(insert_it, std::move(message));
            }
        } else {
            Inbound_Message &message = *it;
            put_packet(message, header, payload);
            if (message.complete()) {
                print_info("Completion of message index {}", message.info.index);
                acknowledge(message.info.index);
                connection->handle_completed_message(message.payload);
                inbound.messages.erase(it);
            } else {
                print_info("{} packets remain for message index {}", message.remaining(), message.info.index);
            }
        }
    }

    void handle_acknowledgement(Packet_Header &header, Reader &reader) {
        while (reader.remaining() > 0) {
            if (reader.remaining() < sizeof(uint64_t)) {
                throw std::runtime_error(std::format("Message_Manager::handle_acknowledgement: Expected to be able to read {} bytes but only {} bytes remain in acknowledgement packet", sizeof(uint64_t), reader.remaining()));
            }

            uint64_t message_index = reader.get<uint64_t>();
            outbound.indices.handle(message_index);

            auto it = std::ranges::find(outbound.messages, message_index, [](const Outbound_Message &m) { return m.info.index; });
            if (it != outbound.messages.end()) {
                outbound.messages.erase(it);
                print_verbose("Message_Manager::handle_acknowledgement: Removed outbound message index {} and associated message data", message_index);
            } else {
                print_warn("Message_Manager::handle_acknowledgement: Removed outbound message index {} but no message data was found", message_index);
            }
        }

        inbound.indices.handle(header.message.index);
    }

    Outbound_Message create_outbound(MESSAGE_TYPE type, std::span<const std::byte> payload) {
        if (payload.empty()) {
            throw std::runtime_error(std::format("Shouldn't create empty outbound message"));
        }

        Outbound_Message message;
        message.payload = std::vector<std::byte>(payload.begin(), payload.end());
        message.info.index = get_next_message_index();
        message.info.type = type;
        message.packet_count = (payload.size() / PAYLOAD_SIZE) + ((payload.size() % PAYLOAD_SIZE) > 0);
        return message;
    }

    Inbound_Message create_inbound(const Packet_Header &header) const {
        if (header.packet.count == 0) {
            throw std::runtime_error("Expected non-zero packet count");
        }

        Inbound_Message message;
        message.info = header.message;
        message.packet_count = header.packet.count;
        message.payload.resize(header.packet.count * PAYLOAD_SIZE);
        message.packet_statuses.resize(header.packet.count);
        print_verbose("Inbound_Message::Inbound_Message:: {} ({} bytes)", message.info, message.payload.size());
        return message;
    }

    void put_packet(Inbound_Message &message, const Packet_Header &header, std::span<const std::byte> payload) {
        if (header.packet.index >= message.packet_count) {
            throw std::runtime_error(std::format("Inbound_Message::put_packet: Packet index {} is greater or equal to packet count {}", header.packet.index, message.packet_count));
        }

        if (!message.packet_statuses[header.packet.index]) {
            message.packet_statuses[header.packet.index] = true;
        } else {
            return;
        }

        bool is_last_packet = header.packet.index == (message.packet_count - 1);
        size_t write_start = header.packet.index * PAYLOAD_SIZE;
        size_t write_end = is_last_packet ? (write_start + payload.size()) : (write_start + PAYLOAD_SIZE);
        if (is_last_packet) {
            print_info("Got last packet for {}; size is {}", message.info, write_end);
            message.payload.resize(write_end);
        }

        std::ranges::copy(payload, message.payload.begin() + write_start);
    }

    [[nodiscard]] std::span<const std::byte> get_packet(Outbound_Message &message, uint64_t index) {
        if (index >= message.packet_count) {
            throw std::runtime_error(std::format("Packet index {} is greater or equal to packet count {} (requested for message index {})", index, message.packet_count, message.info.index));
        }

        Writer writer(send_buffer);
        Packet_Header header;
        header.message = message.info;
        header.packet.index = index;
        header.packet.count = message.packet_count;

        writer.put(&header, sizeof(header));

        std::span<const std::byte> buffer = message.packet_span(index);
        writer.put(buffer.data(), buffer.size());
        std::span<const std::byte> packet{ send_buffer.begin(), writer.position() };
        return packet;
    }
};

}

}