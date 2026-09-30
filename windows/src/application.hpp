#pragma once

#include "config.hpp"
#include "window.hpp"
#include "renderer.hpp"
#include "connection.hpp"
#include "decoder.hpp"
#include "message_manager/message_manager.hpp"

struct Header {
    int64_t frame_index;
    int64_t timestamp;
};

struct Message {
    Header header;
    std::span<const std::byte> buffer;
    std::span<const std::byte> contents;
};

struct Saved_Message {
    Header header;
    std::vector<std::byte> buffer;
    std::span<std::byte> contents;
};

struct Application {
    HANDLE shutdown_event = NULL;
    Window window;
    Renderer renderer;
    Decoder decoder;
    Connection_Manager connection_manager;
    HANDLE connection_manager_thread = NULL;
    Message_Manager message_manager;

    static constexpr bool print_frame_debug_strings = false;
    bool decoding_started = false;
    std::vector<Saved_Message> saved_messages;

    Application(Config &config);
    Message create_message(std::span<const std::byte> message_buffer);
    Saved_Message create_saved_message(Message message);
    Decoding::Message create_decoding_message(Saved_Message &&saved_message);
    void on_connected();
    void receive(std::span<const std::byte> message_payload);
};

template <>
struct std::formatter<Header> {
    constexpr auto parse(auto &context) {
        return context.begin();
    }

    constexpr auto format(const Header &header, std::format_context &context) const {
        return std::format_to(context.out(), "{{ frame_index: {}, timestamp: {} }}", header.frame_index, header.timestamp);
    }
};