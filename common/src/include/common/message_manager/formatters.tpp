constexpr auto std::formatter<lib::mm::MESSAGE_TYPE>::parse(auto &context) {
    return context.begin();
}

constexpr auto std::formatter<lib::mm::MESSAGE_TYPE>::format(lib::mm::MESSAGE_TYPE message_type, auto &context) const {
    return std::format_to(context.out(), "{}", stringify(message_type));
}

constexpr std::string_view std::formatter<lib::mm::MESSAGE_TYPE>::stringify(lib::mm::MESSAGE_TYPE message_type) {
    using enum lib::mm::MESSAGE_TYPE;
    switch (message_type) {
    case MESSAGE_TYPE_APPLICATION_DATA: return "Application Data";
    case MESSAGE_TYPE_REQUEST_MISSING_PACKETS: return "Request Missing Packets";
    case MESSAGE_TYPE_ACKNOWLEDGEMENT: return "Acknowledgement";
    default:
        throw std::runtime_error(std::format("Attempting to stringify unexpected message type {}", static_cast<std::underlying_type_t<lib::mm::MESSAGE_TYPE>>(message_type)));
    }
}

constexpr auto std::formatter<lib::mm::Message_Info>::parse(auto &context) {
    return context.begin();
}

constexpr auto std::formatter<lib::mm::Message_Info>::format(const lib::mm::Message_Info &message_info, auto &context) const {
    return std::format_to(context.out(), "{{ message_index: {}, message_type: {} }}", message_info.index, message_info.type);
}

constexpr auto std::formatter<lib::mm::Packet_Info>::parse(auto &context) {
    return context.begin();
}

constexpr auto std::formatter<lib::mm::Packet_Info>::format(const lib::mm::Packet_Info &packet_info, auto &context) const {
    return std::format_to(context.out(), "{{ packet_index: {}, packet_count: {} }}", packet_info.index, packet_info.count);
}

constexpr auto std::formatter<lib::mm::Packet_Header>::parse(auto &context) {
    return context.begin();
}

constexpr auto std::formatter<lib::mm::Packet_Header>::format(const lib::mm::Packet_Header &h, auto &context) const {
    return std::format_to(context.out(), "{{ message: {}, packet: {} }}", h.message, h.packet);
}