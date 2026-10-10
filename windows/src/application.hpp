#pragma once

#include "config.hpp"
#include "window.hpp"
#include "renderer.hpp"
#include "connection.hpp"
#include "decoder.hpp"

#include "declaration.hpp"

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

enum Service : uint8_t {
    SERVICE_VIDEO = 1,
    SERVICE_FILES = 2,
};

enum Message_Type : uint8_t {
    MESSAGE_TYPE_REQUEST = 0x1,
    MESSAGE_TYPE_RESPONSE = 0x2,
    FILES_FLAG_HOME_DIRECTORY = 0x4,
};

struct Application_Header {
    Service service;
    Message_Type message_type;
};

struct Application {
    HANDLE shutdown_event = NULL;
    Window window;
    Renderer renderer;
    Decoder decoder;
    w32::Handle connection_manager_thread = NULL;
    Wrapper *wrapper = nullptr;

    static constexpr bool print_frame_debug_strings = false;
    bool decoding_started = false;
    std::vector<Saved_Message> saved_messages;

    Application(Wrapper *wrapper, Config &config);
    Message create_message(std::span<const std::byte> message_buffer);
    Saved_Message create_saved_message(Message message);
    Decoding::Message create_decoding_message(Saved_Message &&saved_message);
    void on_connected();
    void receive(std::span<const std::byte> buffer);
    void receive_video(std::span<const std::byte> payload);
    void send(Application_Header header, std::span<const std::byte> payload);
};

struct Wrapper {
    Connection_Manager connection_manager;
    Message_Manager<Application, Connection> message_manager;
    Application application;
    Wrapper(Config &config);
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