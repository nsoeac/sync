#pragma once

#include "handle_pool.hpp"
#include "../window.hpp"
#include "../renderer/renderer.hpp"
#include "../connection.hpp"
#include "../decoder.hpp"
#include "layout/layout.hpp"
#include "text_field.hpp"

static constexpr otf::Format FONT_FORMAT{ 12, 96 };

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

struct Frame_State;

template <typename T>
concept Has_Hover_Start = requires(T &t) {
    { t.hover_start } -> std::same_as<std::chrono::steady_clock::time_point &>;
};

struct Checkbox {
    size_t hash;
    RectI32 rect;
    void (*on_click)(struct Application *, void *);
    std::chrono::steady_clock::time_point hover_start{};
    bool checked = false;
    Checkbox(Frame_State &frame_state, std::string_view name, RectI32 rect, void (*on_click)(struct Application *, void *), bool checked);
    void render(Frame_State &frame_state, Renderer &renderer) const;
};

struct Button {
    size_t hash;
    RectI32 rect;
    Vec4F colour;
    void (*on_click)(struct Application *, void *);
    std::chrono::steady_clock::time_point hover_start{};
    void *user_data;
    Button(Frame_State &frame_state, std::string_view name, RectI32 rect, void (*on_click)(struct Application *, void *), Vec4F colour, void *user_data);
    void render(Frame_State &frame_state, Renderer &renderer) const;
};

using Element = std::variant<Checkbox, Button>;

struct Frame_State {
    const std::vector<Element> &previous_elements;
    Vec2I32 mouse_position;
    size_t hovered_hash = 0;
    std::chrono::steady_clock::time_point now = std::chrono::steady_clock::now();
    Frame_State(Vec2I32 mouse_position, const std::vector<Element> &previous_elements);
    [[nodiscard]] bool hovered(size_t hash);
};

struct UI {
    Text_Field text_field;
    std::vector<Element> previous_elements;
    std::vector<Element> elements;
    void handle_text_input(uint32_t code_point);
    std::vector<Window::Event> events_copy; // TODO: This duplicates the old UI state for the new UI state.

    uint32_t list_scroll_offset = 0;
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
    Pool pool;
    Vec2I32 last_mouse_position{ INT32_MIN, INT32_MIN };
    size_t mouse_down_hash = 0;
    layout::Reference mouse_down_element;
    Actual_Application actual_application;

    // Initialised in order.
    Wrapper *wrapper;
    Window window{ wrapper };
    Renderer renderer{ wrapper };
    Decoder decoder{ wrapper };
    UI ui;
    layout::Manager layout_manager{ this };
    layout::References layout = layout::create_main_row(*this);
    Application(Wrapper *wrapper);
    void send(Application_Header header, std::span<const std::byte> payload);
    [[nodiscard]] Frame_State handle_window_events();
    void loop();
private:
    void NEW_UI_render(const Frame_State &frame_state, layout::Reference element_reference);
    void NEW_UI_handle_ui_events(Frame_State &frame_state, layout::Reference element_reference);
    void draw_file_list(Frame_State &frame_state, RectI32 canvas);
    void draw_left_side(Frame_State &frame_state, RectI32 canvas);
    void handle_connection_events();
    void NEW_UI_update_file_list();

    template <layout::Element T>
    void handle_mouse_movement(const Frame_State &frame_state, const Vec2I32 &mouse_position, T &element, bool &hit_absorbed);

    template <layout::Element T>
    void handle_mouse_down(const Frame_State &frame_state, const Vec2I32 &mouse_position, T &element, bool &hit_absorbed);

    template <layout::Element T>
    void handle_mouse_up(const Frame_State &frame_state, const Vec2I32 &mouse_position, T &element, bool &hit_absorbed);
};

struct Wrapper {
    lib::event stop_event;

    Connection_Manager connection_manager;
    Application application;

    [[nodiscard]] NV12_Render_State create_nv12_render_state(uint32_t width, uint32_t height, std::string_view name = "");
    Wrapper(Config &config);
};