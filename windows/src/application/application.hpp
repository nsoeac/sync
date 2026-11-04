#pragma once

#include "../window.hpp"
#include "../renderer/renderer.hpp"
#include "../connection.hpp"
#include "../decoder.hpp"
#include "../font/font.hpp"
#include "text_field.hpp"
#include "event.hpp"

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
    Frame_State(Vec2I32 mouse_position);
    [[nodiscard]] bool hovered(size_t hash);
};

struct Box {
    RectI32 rect;
    size_t hash;
    void (*on_click)(struct Application *, Box *);
    bool hovered;

    Box(Frame_State &frame_state, std::string_view name, RectI32 rect, void (*on_click)(struct Application *, Box *)) :
        rect{ rect },
        hash{ std::hash<std::string_view>{}(name) },
        on_click{ on_click },
        hovered{ frame_state.hovered(hash) } {}
};

struct Checkbox : Box {
    bool checked;

    Checkbox(Frame_State &frame_state, std::string_view name, RectI32 rect, bool checked, void (*on_click)(struct Application *, Box *)) :
        Box{ frame_state, name, rect, on_click },
        checked{ checked } {}
};

using Element = std::variant<Box, Checkbox>;

struct UI {
    Text_Field text_field;
    std::vector<Element> elements;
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

struct Glyph_Draw_Descriptor {
    RectI32 rect;
    uint32_t srv_index;
    Glyph_Draw_Descriptor(RectI32 rect, uint32_t srv_index);
};

struct Text_Draw_State {
    size_t line_count = 1;
    std::vector<Glyph_Draw_Descriptor> glyph_descriptors;
    Vec2I32 cursor;
    size_t line_start_index = 0;
    const RectI32 &container;
    const Alignment &alignment;
    std::span<const uint32_t> code_points;
    Font_State &state;
    Glyph_State &glyph_state;
    Text_Draw_State(Font_State &font_state, Glyph_State &glyph_state, std::span<const uint32_t> code_points, const RectI32 &container, const Alignment &alignment);
    void process_glyph(struct Font_Manager &fm, size_t i);
    void do_horizontal_layout(int32_t line_width, std::span<Glyph_Draw_Descriptor> gdds);
    void do_vertical_layout();
};

struct Font_Manager {
    friend struct Text_Draw_State;
    Renderer *renderer;
    std::map<std::string, Font_State, std::less<>> fonts;
    Font_Manager(Renderer *renderer);
    void draw_text_field(std::string_view font_filename, otf::Format &format, Text_Field &text, RectI32 container, Vec4F colour);
    void draw_text(std::string_view font_filename, otf::Format &format, std::string_view text, Alignment alignment, RectI32 container, Vec4F colour);
    void draw_text_by_code_points(std::string_view font_filename, otf::Format &format, std::span<const uint32_t> code_points, Alignment alignment, RectI32 container, Vec4F colour);
private:
    Font_State &get_font_state(std::string_view font_filename);
    Glyph_Descriptor &get_glyph_descriptor(uint32_t code_point, Font_State &state, Glyph_State &glyph_state);
    Glyph_State &get_glyph_state(Font_State &font_state, otf::Format &format);
};

struct Actual_Application {
    static constexpr std::string_view CONNECT_AUTOMATICALLY_TEXT = "Connect automatically";
    bool connect_automatically = false;
    bool connected = false;
    sockaddr_in connected_address{};
    bool directory_entries_received = false;
    std::string directory_path;
    std::vector<Directory_Entry> directory_entries;
};

struct Application {
    struct Click {
        size_t hash;
        Click(size_t hash);
    };

    using UI_Event = std::variant<Click>;

    Atomic_Queue<Connection_Event, 64> connection_events;

    Vec2I32 last_mouse_position{ INT32_MIN, INT32_MIN };
    size_t mouse_down_hash = 0;
    Actual_Application actual_application;

    // Initialised in order.
    otf::Format format{ 12, 96 };
    Wrapper *wrapper;
    Window window{ wrapper };
    Renderer renderer{ wrapper };
    Decoder decoder{ wrapper };
    Font_Manager fm{ &renderer };
    UI ui;
    Application(Wrapper *wrapper);
    void send(Application_Header header, std::span<const std::byte> payload);
    [[nodiscard]] Frame_State handle_window_events();
    void loop();
private:
    void draw_file_browser(Frame_State &frame_state, RectI32 canvas);
    void draw_left_side(Frame_State &frame_state, RectI32 canvas);
    void handle_connection_events();
};

struct Wrapper {
    lib::event stop_event;

    Connection_Manager connection_manager;
    Application application;

    [[nodiscard]] NV12_Render_State create_nv12_render_state(uint32_t width, uint32_t height, std::string_view name = "");
    Wrapper(Config &config);
};