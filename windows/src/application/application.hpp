#pragma once

#include "handle_pool.hpp"
#include "../window.hpp"
#include "../renderer/renderer.hpp"
#include "../connection.hpp"
#include "../decoder.hpp"
#include "layout_base.hpp"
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

struct Element_Reference {
    size_t index;
    Element_Reference(auto &element_variant) : index{ std::visit([](auto &element) { return element.index; }, element_variant) } {}
};

struct Application {
    std::vector<layout::Element_Variant> elements;

    size_t next_index = 0;

    template <typename T>
        requires layout::Element_Type<T>
    T &get_element(const Element_Reference &reference) {
        return std::get<T>(elements[reference.index]);
    }

    template <typename T>
        requires layout::Element_Type<T>
    T &get_element(size_t element_index) {
        return std::get<T>(elements[element_index]);
    }

    template <typename T, typename... Ts>
    Element_Reference create_element(Ts &&...args) {
        size_t index = next_index++;
        elements.push_back(T{ index, std::forward<Ts>(args)... });
        return Element_Reference{ elements.back() };
    }

    template <typename F>
    bool any_child(const layout::Has_Children auto &parent, F functor) {
        auto do_f = [&functor](const auto &element) -> bool { return functor(element); };

        for (size_t child_index : parent.children) {
            const auto &variant = get_element_variant(child_index);
            if (std::visit(do_f, variant)) {
                return true;
            }
        }

        return false;
    }

    template <typename F>
    bool any_child_with_layout(const layout::Has_Children auto &parent, F functor) {
        return any_child(
            parent,
            [&functor](const auto &element) -> bool {
                if constexpr (has_layout(element)) {
                    return functor(element);
                } else {
                    return false;
                }
            });
    }

    template <typename F>
    bool no_child_with_layout(const layout::Has_Children auto &parent, F functor) {
        return !any_child_with_layout(parent, functor);
    }

    template <typename F>
    bool all_children_with_layout(const layout::Has_Children auto &parent, F functor) {
        auto do_f = [&functor](const auto &element) -> bool { return functor(element); };

        for (size_t child_index : parent.children) {
            const auto &variant = get_element_variant(child_index);
            if (!std::visit(do_f, variant)) {
                return false;
            }
        }

        return true;
    }

    template <typename F>
    void for_each_child(layout::Has_Children auto &parent, F f) {
        for (size_t child_index : parent.children) {
            auto &variant = get_element_variant(child_index);
            std::visit([&f](auto &element) { f(element); }, variant);
        }
    }

    template <typename F>
    void for_each_child_with_layout(layout::Has_Children auto &parent, F f) {
        for (size_t child_index : parent.children) {
            auto &variant = get_element_variant(child_index);
            std::visit(
                [&f](layout::Element_Type auto &element) {
                    if constexpr (layout::has_layout(element)) {
                        f(element);
                    }
                },
                variant);
        }
    }

    void add_child_impl(const Element_Reference &parent, const Element_Reference &child) {
        std::visit(
            [&child](auto &element) {
                using T = std::decay_t<decltype(element)>;
                if constexpr (std::same_as<T, layout::Row> || std::same_as<T, layout::Column>) {
                    element.children.push_back(child.index);
                } else {
                    throw std::runtime_error("Can't add child to this element type");
                }
            },
            elements[parent.index]);
    }

    template <typename T, typename... Ts>
    Element_Reference add_child(const Element_Reference &parent, Ts &&...args) {
        Element_Reference child = create_element<T>(std::forward<Ts>(args)...);
        add_child_impl(parent, child);
        return child;
    }

    layout::Element_Variant &get_element_variant(size_t index) {
        return elements[index];
    }

    size_t count_children_with_unsized_grow(layout::Children &children, bool horizontal) {
        auto element_has_unsized_grow = [&](auto &element) -> bool {
            if constexpr (has_layout(element)) {
                if (horizontal) {
                    return std::holds_alternative<layout::Grow>(element.layout.sizing.horizontal) && element.layout.dirty_width();
                } else {
                    return std::holds_alternative<layout::Grow>(element.layout.sizing.vertical) && element.layout.dirty_height();
                }
            } else {
                return false;
            }
        };

        return std::ranges::count_if(children, [&](size_t element_index) {
            return std::visit(element_has_unsized_grow, get_element_variant(element_index));
        });
    }

    size_t count_children_with_grow(layout::Children &children, bool horizontal) {
        auto element_has_grow = [&](auto &element) -> bool {
            if constexpr (has_layout(element)) {
                if (horizontal) {
                    return std::holds_alternative<layout::Grow>(element.layout.sizing.horizontal);
                } else {
                    return std::holds_alternative<layout::Grow>(element.layout.sizing.vertical);
                }
            } else {
                return false;
            }
        };

        return std::ranges::count_if(children, [&](size_t element_index) {
            return std::visit(element_has_grow, get_element_variant(element_index));
        });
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
    size_t main_row_element_index = layout::create_main_row(*this);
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