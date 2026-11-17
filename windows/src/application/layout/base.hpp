#pragma once

template <typename... Ts>
struct type_list {};

template <typename Type_List>
struct variant_helper;

template <typename... Ts>
struct variant_helper<type_list<Ts...>> {
    using type = std::variant<Ts...>;

    template <typename T>
    static consteval bool contains_type() {
        return (std::is_same_v<std::remove_cvref_t<T>, Ts> || ...);
    }
};

static constexpr Vec4F BLACK{ 0.0f, 0.0f, 0.0f, 1.0f };
static constexpr Vec4F LIGHT_GREY{ 0.8f, 0.8f, 0.8f, 1.0f };
static constexpr Vec4F WHITE{ 1.0f, 1.0f, 1.0f, 1.0f };
static constexpr Vec4F RED{ 1.0f, 0.0f, 0.0f, 1.0f };
static constexpr Vec4F BLUE{ 0.0f, 0.0f, 1.0f, 1.0f };
static constexpr uint32_t OUTER_MARGIN = 4;
static constexpr uint32_t PADDING = 2;
static constexpr uint32_t BORDER_THICKNESS = 1;
static constexpr Vec4F RADIUS{ 3.0f, 3.0f, 3.0f, 3.0f };
static constexpr uint32_t EXPECTED_TEXT_HEIGHT = 12 * 96 / 72;
static constexpr uint32_t LINE_HEIGHT = EXPECTED_TEXT_HEIGHT + 2 * PADDING + 2 * BORDER_THICKNESS + 2;
static constexpr uint32_t TEXT_PAD = (LINE_HEIGHT - EXPECTED_TEXT_HEIGHT) / 2;
static constexpr Vec2U32 TEXT_PADDING{ TEXT_PAD, TEXT_PAD };
static constexpr auto ANIMATION_DURATION = 100ms;
static constexpr std::string_view FONT_NAME = "segoeui.ttf";
static constexpr uint32_t ANIMATION_GRANULARITY = 1'024;

struct Application;

namespace layout {

struct Manager;

struct Grow {};
struct Special {};
struct Fit {};
struct Fixed {
    uint32_t value;
    Fixed(uint32_t value);
};

using Sizings = type_list<Grow, Special, Fixed, Fit>;
using Sizing = variant_helper<Sizings>::type;

template <typename T>
concept Sizing_Type = variant_helper<Sizings>::contains_type<T>();

struct Sizing_2D {
    Sizing horizontal;
    Sizing vertical;
};

struct Layout {
    static constexpr std::string_view type_name = "Layout"sv;
    Sizing_2D sizing;
    uint32_t margin = 0;
    uint32_t padding = 0;
    void set_pos(const Vec2I32 &pos);
    void set_dims(const Vec2U32 &dims);
    void set_inner_width(uint32_t width);
    void set_inner_height(uint32_t width);
    void set_width(uint32_t width);
    void set_height(uint32_t height);
    void mark_children_clean();
    bool dirty_child() const;
    Vec2I32 pos() const;
    Vec2U32 dims() const;
    uint32_t width() const;
    uint32_t height() const;
    void reset();
    bool dirty() const;
    bool dirty_pos() const;
    bool dirty_dims() const;
    bool dirty_width() const;
    bool dirty_height() const;
    RectI32 rect() const;
    uint32_t inner_width() const;
    uint32_t inner_height() const;
    uint32_t offset() const;
private:
    Vec2I32 pos_{};
    Vec2U32 dims_{};
    bool dirty_width_ = true;
    bool dirty_height_ = true;
    bool dirty_pos_ = true;
    bool dirty_child_ = true; // Sizing only.
};

struct Row {
    static constexpr std::string_view type_name = "Row"sv;
    size_t id;
    Layout layout;
    Row(size_t id);
};

struct Column {
    static constexpr std::string_view type_name = "Column"sv;
    size_t id;
    Layout layout;
    Column(size_t id);
};

struct Checkbox {
    static constexpr std::string_view type_name = "Checkbox"sv;
    size_t id;
    Layout layout;
    void (*on_click)(struct Application *, void *) = nullptr;
    void *user_data = nullptr;
    std::chrono::steady_clock::time_point hover_start{};
    bool checked = false;
    RectI32 get_rect() const;
    Checkbox(size_t id);
};

struct Text {
    static constexpr std::string_view type_name = "Text"sv;
    size_t id;
    Layout layout;
    std::string_view text;
    Text(size_t id);
    void do_vertical_sizing(Manager &manager, const Layout &parent);
};

struct Video {
    static constexpr std::string_view type_name = "Video"sv;
    size_t id;
    Layout layout;
    std::optional<NV12_Render_State> *render_state;
    Video(size_t id, std::optional<NV12_Render_State> *render_state);
    void do_horizontal_sizing(Manager &manager, const Layout &parent);
};

struct Button {
    static constexpr std::string_view type_name = "Button"sv;
    size_t id;
    Layout layout;
    std::string_view text;
    void (*on_click)(struct Application *, void *) = nullptr;
    void *user_data = nullptr;
    std::chrono::steady_clock::time_point hover_start{};
    bool pressed = false;
    Button(size_t id);
    void do_horizontal_sizing(Manager &manager, const Layout &parent_layout);
    void do_vertical_sizing(Manager &manager, const Layout &parent_layout);
};

struct Scrollable_List {
    static constexpr std::string_view type_name = "Scrollable List"sv;
    size_t id;
    Layout layout;
    std::vector<uint32_t> child_inner_heights;
    std::string_view (*get_string_view)(struct Application *, void *, size_t) = nullptr;
    void (*populate_child_inner_heights)(struct Application *, Scrollable_List *, void *) = nullptr;
    bool (*did_contents_change)(struct Application *, Scrollable_List *, void *) = nullptr;
    void *(*define_user_data)(struct Application *, Scrollable_List *, void *, size_t) = nullptr;
    void *user_data = nullptr;
    size_t first_child_index = 0;
    std::vector<uint32_t> child_end_offsets;
    int32_t scroll_offset = 0;
    Scrollable_List(size_t id) : id{ id } {}
private:
    friend struct Manager;
    int32_t last_scroll_offset = 0;
    uint32_t last_inner_width = 0;
    bool children_can_be_sized = false;
};

using Elements = type_list<Row, Column, Video, Checkbox, Text, Button, Scrollable_List>;
using Variant = variant_helper<Elements>::type;

template <typename T>
concept Element = variant_helper<Elements>::contains_type<T>();

template <typename T>
concept Has_Children = Element<T> && (std::same_as<T, Row> || std::same_as<T, Column> || std::same_as<T, Scrollable_List>);

template <typename T>
concept Scrollable = requires(T &element) {
    Element<T>;
    { element.scroll_offset } -> std::same_as<int32_t &>;
};

// Used for distinguishing between whether the children of elements like Scrollable_List should be laid out as though the parent was a row or column.
template <typename T>
concept Row_Like = Has_Children<T> && std::same_as<T, Row>;

template <typename T>
concept Hoverable = requires(T &element) {
    { element.hover_start } -> std::same_as<std::chrono::steady_clock::time_point &>;
};

template <typename T>
concept Has_Do_Horizontal_Sizing = requires(T &element, Manager &manager, const Layout &parent) {
    Element<T>;
    { element.do_horizontal_sizing(manager, parent) } -> std::same_as<void>;
};

template <typename T>
concept Has_Do_Vertical_Sizing = requires(T &element, Manager &manager, const Layout &parent) {
    Element<T>;
    { element.do_vertical_sizing(manager, parent) } -> std::same_as<void>;
};

template <typename T>
concept Clickable = requires(T &element) {
    Element<T>;
    { element.on_click } -> std::same_as<void (*&)(struct Application *, void *)>;
};

template <bool Horizontal, typename T>
concept Has_Do_Sizing = (Horizontal && Has_Do_Horizontal_Sizing<T>) || (!Horizontal && Has_Do_Vertical_Sizing<T>);

template <typename T>
concept Has_Do_Layout = requires(T &element, Manager &manager, const Layout &parent) {
    Element<T>;
    { element.do_layout(manager, parent) } -> std::same_as<void>;
};

template <Element T>
RectI32 get_hit_test_rect(const T &element) {
    if constexpr (std::same_as<T, Checkbox>) {
        return element.get_rect();
    } else {
        return element.layout.rect();
    }
}

template <bool Horizontal>
[[nodiscard]] bool blocks_fit_sizing(const Element auto &element) {
    if constexpr (Horizontal) {
        return element.layout.dirty_width() && !std::holds_alternative<Grow>(element.layout.sizing.horizontal);
    } else {
        return element.layout.dirty_height() && !std::holds_alternative<Grow>(element.layout.sizing.vertical);
    }
}

template <bool Horizontal>
[[nodiscard]] bool part_of_fit_size(const Element auto &element) {
    if constexpr (Horizontal) {
        return !element.layout.dirty_width() && !std::holds_alternative<Grow>(element.layout.sizing.horizontal); // Second condition is implicit.
    } else {
        return !element.layout.dirty_height() && !std::holds_alternative<Grow>(element.layout.sizing.vertical);
    }
}

template <bool Horizontal>
void set_size(Element auto &element, uint32_t size) {
    if constexpr (Horizontal) {
        element.layout.set_width(size);
    } else {
        element.layout.set_height(size);
    }
}

template <bool Horizontal>
[[nodiscard]] uint32_t get_size(const Element auto &element) {
    if constexpr (Horizontal) {
        return element.layout.width();
    } else {
        return element.layout.height();
    }
}

template <bool Horizontal>
[[nodiscard]] uint32_t get_inner_size(const Element auto &element) {
    if constexpr (Horizontal) {
        return element.layout.inner_width();
    } else {
        return element.layout.inner_height();
    }
}

template <bool Horizontal>
[[nodiscard]] void do_sizing(const Has_Children auto &parent, Manager &manager, Element auto &element) {
    if constexpr (Horizontal) {
        return element.do_horizontal_sizing(manager, parent.layout);
    } else {
        return element.do_vertical_sizing(manager, parent.layout);
    }
}

template <bool Horizontal>
[[nodiscard]] bool dirty_size(const Element auto &element) {
    if constexpr (Horizontal) {
        return element.layout.dirty_width();
    } else {
        return element.layout.dirty_height();
    }
}

template <bool Horizontal, Sizing_Type U>
[[nodiscard]] bool has_sizing(const Element auto &element) {
    if constexpr (Horizontal) {
        return std::holds_alternative<U>(element.layout.sizing.horizontal);
    } else {
        return std::holds_alternative<U>(element.layout.sizing.vertical);
    }
}

template <bool Horizontal, Sizing_Type U>
[[nodiscard]] const U &get_sizing(const Element auto &element) {
    if constexpr (Horizontal) {
        return std::get<U>(element.layout.sizing.horizontal);
    } else {
        return std::get<U>(element.layout.sizing.vertical);
    }
}

template <bool Horizontal>
void account_for_child_while_grow_sizing(const Element auto &element, uint32_t &size, size_t &count) {
    if (dirty_size<Horizontal>(element)) {
        if (has_sizing<Horizontal, Grow>(element)) {
            ++count;
        }
    } else {
        size -= get_size<Horizontal>(element);
    }
}

template <bool Horizontal>
std::string_view Alignment_String = Horizontal ? "Horizontal"sv : "Vertical"sv;

template <bool Horizontal>
std::string_view Dimension_String = Horizontal ? "Width"sv : "Height"sv;

namespace detail {

constexpr char LAYOUT_MANAGER_MODULE_NAME[] = "Layout Manager";
constexpr char CHILD_VIEW_MODULE_NAME[] = "Child View";
constexpr char CHILD_VIEW_ITERATOR_MODULE_NAME[] = "Child View Iterator";
constexpr Log_Level LOG_LEVEL = Log_Level::Debug;

}

struct Reference {
    size_t id = 0;
    Reference() = default;
    explicit Reference(size_t id);
    std::strong_ordering operator<=>(const Reference &other) const;
    bool operator==(const Reference &other) const;

    template <Element T>
    Reference(const T &element);
private:
    static bool valid_reference(size_t id);
};

struct Manager : public Module_Logger<detail::LAYOUT_MANAGER_MODULE_NAME, detail::LOG_LEVEL> {
    Application *application;

    template <Element T>
    [[nodiscard]] T &get(Reference reference);

    template <Element T, typename... Ts>
    [[nodiscard]] Reference create_element(Ts &&...args);

    template <Element T, typename... Ts>
    [[nodiscard]] Reference add_child(Reference parent, Ts &&...args);

    template <typename F>
    void for_each_child(Has_Children auto &parent, F functor);

    Manager(Application *application);
    void reset_layout(Reference element_reference);
    void size_elements(const Vec2U32 &dimensions, Reference base_element);
    void layout_elements(Reference base_element);
    Variant &get_variant(Reference reference);
    void remove_children(Reference reference);

    struct Parent_Child_Reference {
        Reference parent;
        Reference child;
        Parent_Child_Reference(Reference parent, Reference child);
        std::strong_ordering operator<=>(const Parent_Child_Reference &right) const;
        bool operator==(const Parent_Child_Reference &right) const;
    };
private:
    struct Storage {
        template <Element T>
        [[nodiscard]] T &get(Reference reference) {
            Variant &variant = get_variant(reference);
            T &element = std::get<T>(variant);
            return element;
        }

        template <Element T, typename... Ts>
        [[nodiscard]] Reference create(Ts &&...args) {
            Reference reference = next_available_reference();
            elements.insert_or_assign(reference, T{ reference.id, std::forward<Ts>(args)... });
            return reference;
        }

        template <Element T, typename... Ts>
        [[nodiscard]] Reference create_child(Reference parent_reference, Ts &&...args) {
            Reference child_reference = create<T>(std::forward<Ts>(args)...);
            relations.insert({ parent_reference, child_reference });
            return child_reference;
        }

        [[nodiscard]] Variant &get_variant(Reference reference) {
            return *elements.at(reference);
        }

        void remove_children(Reference reference) {
            add_children_to_elements_pending_deletion(reference);
            remove_elements_pending_deletion();
        }

        void remove_element(Reference reference) {
            remove_children(reference);
            nullify_element(reference);

            // Remove relations where this element is the child.

            for (auto it = relations.begin(); it != relations.end();) {
                auto &pair = *it;
                if (pair.second == reference) {
                    it = relations.erase(it);
                } else {
                    ++it;
                }
            }
        }

        [[nodiscard]] auto child_reference_range(Reference reference) {
            return relations.equal_range(reference);
        }
    private:
        void add_children_to_elements_pending_deletion(Reference reference) {
            auto [start, end] = relations.equal_range(reference);
            for (auto it = start; it != end; ++it) {
                Reference child_reference = (*it).second;
                elements_pending_deletion.push_back(child_reference);
                add_children_to_elements_pending_deletion(child_reference);
            }

            relations.erase(start, end);
        }

        void nullify_element(Reference reference) {
            std::optional<Variant> &optional = elements.at(reference);
            optional = std::nullopt;
        }

        void remove_elements_pending_deletion() {
            for (Reference reference : elements_pending_deletion) {
                nullify_element(reference);
            }
            elements_pending_deletion.clear();
        }

        [[nodiscard]] Reference next_available_reference() {
            for (auto &pair : elements) {
                if (!pair.second.has_value()) {
                    return pair.first;
                }
            }

            print_debug("Manager storage expanded to {} element(s)", next_id);

            Reference new_reference{ next_id++ };
            auto [iterator, insert_result] = elements.insert_or_assign(new_reference, std::nullopt);
            assert(insert_result);

            return new_reference;
        }

        size_t next_id = 1; // Reserve 0 for invalid values.
        std::vector<Reference> elements_pending_deletion;
        std::map<Reference, std::optional<Variant>> elements;
        std::multimap<Reference, Reference> relations;
    };

    struct Child_View : std::ranges::view_interface<Child_View>, public Module_Logger<detail::CHILD_VIEW_MODULE_NAME, detail::LOG_LEVEL> {
        Child_View() = default;
        Child_View(std::multimap<Reference, Reference>::iterator begin, std::multimap<Reference, Reference>::iterator end);
    private:
        struct Iterator : public Module_Logger<detail::CHILD_VIEW_ITERATOR_MODULE_NAME, detail::LOG_LEVEL> {
            Iterator(std::multimap<Reference, Reference>::iterator begin, std::multimap<Reference, Reference>::iterator end);
            Reference operator*() const;
            Iterator &operator++();
            bool operator==(const Iterator &other) const;
            std::multimap<Reference, Reference>::iterator current_;
            const std::multimap<Reference, Reference>::iterator end_;
            const Reference parent;
        private:
            void to_next_valid();
        };
        const std::multimap<Reference, Reference>::iterator begin_;
        const std::multimap<Reference, Reference>::iterator end_;
        const Reference parent;
    public:
        Iterator begin() const;
        Iterator end() const;
    };

    void remove_element(Reference reference);
    void size_element(Scrollable_List &element);
    Storage storage;

    template <Element T>
    Child_View child_view(const T &parent);

    template <typename F>
    bool any_child(const Has_Children auto &parent, F functor);

    template <typename F>
    bool no_child(const Has_Children auto &parent, F functor);

    template <typename F>
    bool all_children(const Has_Children auto &parent, F functor);

    template <Has_Children T, typename F>
    size_t count_children(T &element, F functor);

    template <Element T>
    void reset_element(T &element);

    template <Has_Children T>
    void layout_children(T &element);

    template <Has_Children T>
    [[nodiscard]] bool size_child_elements(T &element, bool base_case = true);

    template <Has_Children T, Element U>
    [[nodiscard]] bool do_trivial_sizing(T &element, U &child);

    template <Has_Children T>
    [[nodiscard]] bool size_grow_child_elements(T &element);

    template <Has_Children T>
    [[nodiscard]] bool size_fit_element(T &element);

    template <bool Horizontal, Has_Children T>
    [[nodiscard]] bool size_fit_element_inner(T &element);

    template <bool Horizontal>
    [[nodiscard]] static bool blocks_grow_sizing(const Element auto &element);

    template <bool Horizontal, typename T>
    static void do_base_sizing(T &element, const Vec2U32 &dimensions);
};

bool hovered(const layout::Checkbox &checkbox);
void forward_click_to_application(struct Application *app, void *user_data);

}

template <layout::Element T>
struct std::formatter<T> {
    constexpr auto parse(auto &context) {
        return context.begin();
    }

    constexpr auto format(const T &element, auto &context) const {
        return std::format_to(context.out(), "{}{{ index: {} }}", T::type_name, element.id);
    }
};

template <>
struct std::formatter<layout::Reference> {
    constexpr auto parse(auto &context) {
        return context.begin();
    }

    constexpr auto format(const layout::Reference &reference, auto &context) const {
        return std::format_to(context.out(), "Reference{{ id: {} }}", reference.id);
    }
};

template <>
struct std::formatter<layout::Manager::Parent_Child_Reference> {
    constexpr auto parse(auto &context) {
        return context.begin();
    }

    constexpr auto format(const layout::Manager::Parent_Child_Reference &reference, auto &context) const {
        return std::format_to(context.out(), "Parent_Child_Reference{{ parent: {}, child: {} }}", reference.parent, reference.child);
    }
};

#include "base.tpp"