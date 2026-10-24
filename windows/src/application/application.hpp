#pragma once

#include "../config.hpp"
#include "../window.hpp"
#include "../renderer/renderer.hpp"
#include "../connection.hpp"
#include "../decoder.hpp"
#include "../font/font.hpp"
#include "text_field.hpp"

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

struct Frame_State {
    Vec2I32 mouse_position;
    size_t hovered_hash = SIZE_MAX;

    Frame_State(Vec2I32 mouse_position) : mouse_position{ mouse_position } {}

    [[nodiscard]] bool hovered(size_t hash) {
        if (hash == hovered_hash) {
            hovered_hash = SIZE_MAX;
            return true;
        }
        return false;
    }
};

struct Checkbox {
    static constexpr Vec2U32 DIMENSIONS{ 16, 16 };
    bool checked;
    bool hovered = false;
    Vec2I32 position;
    size_t hash;

    Checkbox(std::string_view name, Vec2I32 position, Frame_State &frame_state, bool checked = false) : position(position), checked(checked), hash(std::hash<std::string_view>{}(name)) {
        if (frame_state.hovered(hash)) {
            hovered = true;
        }
    }

    [[nodiscard]] RectI32 rect() const {
        RectI32 result{
            position.x,
            position.y,
            static_cast<int32_t>(position.x + DIMENSIONS.x),
            static_cast<int32_t>(position.y + DIMENSIONS.y),
        };
        return result;
    }
};

struct UI {
    Text_Field text_field;
    std::vector<Checkbox> elements; // Will be a variant.
    void handle_text_input(uint32_t code_point);
};

struct Glyph_Descriptor {
    otf::Glyph_Layout layout;
    uint32_t srv_index;
    Glyph_Descriptor(otf::Glyph_Layout layout, uint32_t srv_index);
    Glyph_Descriptor(otf::Glyph_Layout layout);
};

struct Glyph_State {
    Map<uint32_t, Glyph_Descriptor> glyph_index_to_glyph_descriptor;
    otf::Metrics metrics;
    Glyph_State(otf::Metrics metrics);
};

struct Font_State {
    otf::Font font;
    std::map<uint32_t, uint32_t> code_point_to_glyph_index;
    std::map<otf::Format, Glyph_State> format_to_glyph_state;
    Font_State(otf::Font &&font);
};

struct Font_Manager {
    Renderer *renderer;
    std::map<std::string, Font_State, std::less<>> fonts;
    Font_Manager(Renderer *renderer);
    Font_State &get_font_state(std::string_view font_filename);
    void draw_text_field(std::string_view font_filename, otf::Format &format, Text_Field &text, RectI32 container, Vec4F colour);
private:
    Glyph_Descriptor &get_glyph_descriptor(uint32_t code_point, Font_State &state, Glyph_State &glyph_state);
    Glyph_State &get_glyph_state(Font_State &font_state, otf::Format &format);
    static void do_vertical_layout(RectI32 &container, Paragraph_Alignment paragraph_alignment, int32_t text_bottom, std::span<RectI32> rects);
    static void do_horizontal_layout(RectI32 container, Text_Alignment text_alignment, int32_t text_width, std::span<RectI32> rects);
};

struct Application {
    w32::handle shutdown_event;
    Vec2I32 last_mouse_position{ INT32_MIN, INT32_MIN };
    Window window;
    Renderer renderer;
    Decoder decoder;
    Wrapper *wrapper = nullptr;
    Font_Manager fm;
    UI ui;
    Application(Wrapper *wrapper, Config &config);
    void on_connected();
    void receive(std::span<const std::byte> buffer);
    void send(Application_Header header, std::span<const std::byte> payload);
    [[nodiscard]] Frame_State handle_window_events();
    void loop();
};

struct Wrapper {
    Connection_Manager connection_manager;
    Message_Manager<Application, Connection> message_manager;
    Application application;
    [[nodiscard]] NV12_Render_State create_nv12_render_state(uint32_t width, uint32_t height, std::string_view name = "");
    Wrapper(Config &config);
};

Application create_application(Wrapper *wrapper, Config &config);