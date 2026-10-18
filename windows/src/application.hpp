#pragma once

#include "config.hpp"
#include "window.hpp"
#include "renderer/renderer.hpp"
#include "connection.hpp"
#include "decoder.hpp"
#include "font/font.hpp"

#include "declaration.hpp"

struct Glyph_Descriptor {
    otf::Glyph_Layout layout;
    std::optional<Texture_Reference> texture;
    Glyph_Descriptor(otf::Glyph_Layout layout, std::optional<Texture_Reference> texture);
};

struct Glyph_Manager {
    otf::Map<uint32_t, uint32_t> code_point_to_glyph_index;
    otf::Map<uint32_t, Glyph_Descriptor> glyph_index_to_glyph_descriptor;
    Renderer *renderer;
    Glyph_Manager(Renderer *renderer);
    static otf::Glyph get_glyph(otf::Font_Resource &resource, uint32_t point_size, uint32_t dpi, uint32_t code_point, uint32_t glyph_index);
    Glyph_Descriptor &glyph_descriptor(uint32_t code_point);
    void rasterise(otf::Font_Resource &font_resource, uint32_t code_point);
    void rasterise(otf::Font_Resource &font_resource, const std::vector<uint32_t> &code_points);
    void render(Vec2I32 &cursor, uint32_t code_point, Vec4F colour);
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
    w32::handle connection_manager_thread = NULL;
    Wrapper *wrapper = nullptr;
    otf::Font_Resource font_resource;
    Glyph_Manager gm;
    Application(Wrapper *wrapper, Config &config, otf::Font_Resource &&font_resource);
    void on_connected();
    void receive(std::span<const std::byte> buffer);
    void send(Application_Header header, std::span<const std::byte> payload);
    void initialise_connection_manager(Config& config);
};

Application create_application(Wrapper *wrapper, Config &config);

struct Wrapper {
    Connection_Manager connection_manager;
    Message_Manager<Application, Connection> message_manager;
    Application application;
    [[nodiscard]] NV12_Render_State create_nv12_render_state(uint32_t width, uint32_t height, std::string_view name = "");
    Wrapper(Config &config);
};