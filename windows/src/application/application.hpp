#pragma once

#include "handle_pool.hpp"
#include "../window.hpp"
#include "../renderer/renderer.hpp"
#include "../connection.hpp"
#include "../decoder.hpp"
#include "layout_base.hpp"
#include "text_field.hpp"

static constexpr Vec4F BLACK{ 0.0f, 0.0f, 0.0f, 1.0f };
static constexpr Vec4F LIGHT_GREY{ 0.8f, 0.8f, 0.8f, 1.0f };
static constexpr Vec4F WHITE{ 1.0f, 1.0f, 1.0f, 1.0f };
static constexpr Vec4F RED{ 1.0f, 0.0f, 0.0f, 1.0f };
static constexpr uint32_t OUTER_MARGIN = 4;
static constexpr uint32_t PADDING = 2;
static constexpr otf::Format format{ 12, 96 };
static constexpr uint32_t BORDER_THICKNESS = 1;
static constexpr Vec4F RADIUS{ 3.0f, 3.0f, 3.0f, 3.0f };
static constexpr uint32_t EXPECTED_TEXT_HEIGHT = 12 * 96 / 72;
static constexpr uint32_t LINE_HEIGHT = EXPECTED_TEXT_HEIGHT + 2 * PADDING + 2 * BORDER_THICKNESS + 2;
static constexpr uint32_t TEXT_PAD = (LINE_HEIGHT - EXPECTED_TEXT_HEIGHT) / 2;
static constexpr Vec2U32 TEXT_PADDING{ TEXT_PAD, TEXT_PAD };
static constexpr auto ANIMATION_DURATION = 100ms;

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
    std::vector<layout::Element_Variant> elements;

    size_t next_index = 0;

    template <typename T, typename... Ts>
    T &add_child(auto &parent, Ts &&...args) {
        size_t index = next_index++;
        elements.push_back(T{ index, std::forward<Ts>(args)... });
        parent.children.push_back(index);
        return std::get<T>(elements.back());
    }

    template <typename T>
    T &get_element(size_t index) {
        return std::get<T>(elements[index]);
    }

    layout::Element_Variant &get_element_variant(size_t index) {
        return elements[index];
    }

    bool any_child_has_special_sizing(layout::Children &children) {
        auto element_has_special_sizing = [](auto &element) -> bool {
            if constexpr (has_layout(element)) {
                return layout::has_special_sizing(element);
            } else {
                return false;
            }
        };

        return std::ranges::any_of(children, [&](size_t element_index) {
            return std::visit(element_has_special_sizing, get_element_variant(element_index));
        });
    }

    template <typename F>
    size_t count_children(layout::Children &children, F criterion) {
        return std::ranges::count_if(children, [&](size_t element_index) {
            return std::visit(criterion, get_element_variant(element_index));
        });
    }

    size_t count_children_with_horizontal_grow(layout::Children &children) {
        auto element_has_horizontal_grow = [](auto &element) -> bool {
            if constexpr (has_layout(element)) {
                return std::holds_alternative<layout::Grow>(element.layout.sizing.horizontal);
            } else {
                return false;
            }
        };

        return count_children(children, element_has_horizontal_grow);
    }

    size_t count_children_with_vertical_grow(layout::Children &children) {
        auto element_has_vertical_grow = [](auto &element) -> bool {
            if constexpr (has_layout(element)) {
                return std::holds_alternative<layout::Grow>(element.layout.sizing.vertical);
            } else {
                return false;
            }
        };

        return count_children(children, element_has_vertical_grow);
    }

    struct Click {
        size_t hash;
        Click(size_t hash);
    };

    using UI_Event = std::variant<Click>;

    Atomic_Queue<Connection_Event, 64> connection_events;
    Pool pool;
    Vec2I32 last_mouse_position{ INT32_MIN, INT32_MIN };
    size_t mouse_down_hash = 0;
    Actual_Application actual_application;

    // Initialised in order.
    Wrapper *wrapper;
    Window window{ wrapper };
    Renderer renderer{ wrapper };
    Decoder decoder{ wrapper };
    UI ui;
    Application(Wrapper *wrapper);
    void send(Application_Header header, std::span<const std::byte> payload);
    [[nodiscard]] Frame_State handle_window_events();
    void loop();
private:
    void draw_file_list(Frame_State &frame_state, RectI32 canvas);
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