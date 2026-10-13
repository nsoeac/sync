#pragma once

#include "config.hpp"
#include "window.hpp"
#include "renderer.hpp"
#include "connection.hpp"
#include "decoder.hpp"

#include "declaration.hpp"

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
    Application(Wrapper *wrapper, Config &config);
    void on_connected();
    void receive(std::span<const std::byte> buffer);
    void send(Application_Header header, std::span<const std::byte> payload);
};

struct Wrapper {
    Connection_Manager connection_manager;
    Message_Manager<Application, Connection> message_manager;
    Application application;
    [[nodiscard]] NV12_Render_State create_nv12_render_state(uint32_t width, uint32_t height, std::string_view name = "");
    Wrapper(Config &config);
};