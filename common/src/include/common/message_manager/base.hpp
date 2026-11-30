#pragma once

#include <common/container.hpp>
#include <common/application/base.hpp>
#include <common/log.hpp>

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

using packet_type = inplace_vector<std::byte, PACKET_SIZE>;
using payload_type = inplace_vector<std::byte, PAYLOAD_SIZE>;

inline constexpr size_t STREAM_MAX_PACKET_COUNT = 64;

template <std::ranges::contiguous_range R>
packet_type write_packet(Message_ID id, Message_Type type, uint64_t packet_count, Packet_Index packet_index, const R &payload) {
    Packet_Header header{ { id, type }, packet_index, packet_count };
    packet_type packet;
    std::ranges::copy(lib::wrap(header), std::back_inserter(packet));
    std::ranges::copy(payload, std::back_inserter(packet));
    return packet;
}

}

}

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
        case Application_Stream: return "Application Stream";
        case Acknowledgement_Stream: return "Acknowledgement Stream";
        }
        throw std::runtime_error(std::format("Attempting to stringify unexpected message type {}", static_cast<std::underlying_type_t<lib::mm::Message_Type>>(message_type)));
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
struct std::formatter<lib::mm::Packet_Header> {
    constexpr auto parse(auto &context) {
        return context.begin();
    }

    constexpr auto format(const lib::mm::Packet_Header &header, auto &context) const {
        return std::format_to(context.out(), "{{ message: {}, packet_index: {}, packet_count: {} }}", header.message, header.packet_index, header.packet_count);
    }
};