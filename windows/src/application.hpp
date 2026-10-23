#pragma once

#include "config.hpp"
#include "window.hpp"
#include "renderer/renderer.hpp"
#include "connection.hpp"
#include "decoder.hpp"
#include "font/font.hpp"
#include "text_field.hpp"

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

struct UI {
    Text text_field;
    void handle_text_input(uint32_t code_point);
};

struct Application {
    w32::handle shutdown_event;
    Window window;
    Renderer renderer;
    Decoder decoder;
    Wrapper *wrapper = nullptr;
    otf::Font_Resource font_resource;
    Glyph_Manager gm;
    UI ui;
    Application(Wrapper *wrapper, Config &config, otf::Font_Resource &&font_resource);
    void on_connected();
    void receive(std::span<const std::byte> buffer);
    void send(Application_Header header, std::span<const std::byte> payload);
    void handle_window_events();
    void loop();
};

Application create_application(Wrapper *wrapper, Config &config);

struct Wrapper {
    Connection_Manager connection_manager;
    Message_Manager<Application, Connection> message_manager;
    Application application;
    [[nodiscard]] NV12_Render_State create_nv12_render_state(uint32_t width, uint32_t height, std::string_view name = "");
    Wrapper(Config &config);
};