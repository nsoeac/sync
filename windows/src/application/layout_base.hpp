#pragma once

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

using Sizing = std::variant<Grow, Special, Fixed, Fit>;
using Children = std::vector<size_t>; // Indices.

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
    void set_width(uint32_t width);
    void set_height(uint32_t height);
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
private:
    Vec2I32 pos_{};
    Vec2U32 dims_{};
    bool dirty_width_ = true;
    bool dirty_height_ = true;
    bool dirty_pos_ = true;
};

struct Row {
    static constexpr std::string_view type_name = "Row"sv;
    size_t index;
    Layout layout;
    Children children; // TODO: Move children to an array at the Application-level.
    Row(size_t index);
    void do_layout(Manager &manager, const Layout &parent);
};

struct Column {
    static constexpr std::string_view type_name = "Column"sv;
    size_t index;
    Layout layout;
    Children children;
    Column(size_t index);
    void do_layout(Manager &manager, const Layout &parent);
};

struct Checkbox {
    static constexpr std::string_view type_name = "Checkbox"sv;
    size_t index;
    Layout layout;
    Checkbox(size_t index);
};

struct Text {
    static constexpr std::string_view type_name = "Text"sv;
    size_t index;
    Layout layout;
    std::string_view text;
    Text(size_t index);
    void do_vertical_sizing(Manager &manager, const Layout &parent);
};

struct Video {
    static constexpr std::string_view type_name = "Video"sv;
    size_t index;
    Layout layout;
    std::optional<NV12_Render_State> *render_state;
    Video(size_t index, std::optional<NV12_Render_State> *render_state);
    void do_horizontal_sizing(Manager &manager, const Layout &parent);
};

template <typename... Ts>
struct type_list {};

using Elements = type_list<Row, Column, Video, Checkbox, Text>;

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

using Variant = variant_helper<Elements>::type;

template <typename T>
concept Element = variant_helper<Elements>::contains_type<T>();

template <typename T>
concept Has_Do_Horizontal_Sizing = requires(T &element, Manager &manager, const Layout &parent) {
    Element<T>;
    { element.do_horizontal_sizing(manager, parent) } -> std::same_as<void>;
};

template <typename T>
consteval bool has_do_horizontal_sizing(const T &) {
    return Has_Do_Horizontal_Sizing<T>;
}

template <typename T>
concept Has_Do_Vertical_Sizing = requires(T &element, Manager &manager, const Layout &parent) {
    Element<T>;
    { element.do_vertical_sizing(manager, parent) } -> std::same_as<void>;
};

template <typename T>
consteval bool has_do_vertical_sizing(const T &) {
    return Has_Do_Vertical_Sizing<T>;
}

template <typename T>
concept Has_Do_Layout = requires(T &element, Manager &manager, const Layout &parent) {
    Element<T>;
    { element.do_layout(manager, parent) } -> std::same_as<void>;
};

template <typename T>
consteval bool has_do_layout(const T &) {
    return Has_Do_Layout<T>;
}

template <typename T>
concept Row_Or_Column = std::same_as<T, Row> || std::same_as<T, Column>;

template <Element T>
consteval bool row_or_column(const T &) {
    return Row_Or_Column<T>;
}

template <Row_Or_Column T>
uint32_t get_base_grow_dimension_for_children(const T &element) {
    if constexpr (std::same_as<T, Row>) {
        assert(!element.layout.dirty_width());
        return element.layout.inner_width();
    } else {
        assert(!element.layout.dirty_height());
        return element.layout.inner_height();
    }
}

template <Row_Or_Column T, Element U>
bool is_unsized_grow_child(T &, U &child) {
    if constexpr (std::same_as<T, Row>) {
        return std::holds_alternative<Grow>(child.layout.sizing.horizontal) && child.layout.dirty_width();
    } else {
        return std::holds_alternative<Grow>(child.layout.sizing.vertical) && child.layout.dirty_height();
    }
}

template <Row_Or_Column T, Element U>
bool child_blocks_grow_sizing(T &, U &child) {
    if constexpr (std::same_as<T, Row>) {
        return !std::holds_alternative<Grow>(child.layout.sizing.horizontal) && child.layout.dirty_width();
    } else {
        return !std::holds_alternative<Grow>(child.layout.sizing.vertical) && child.layout.dirty_height();
    }
}

using Element_Reference = size_t;

struct Manager {
    Application *application;

    template <Element T>
    T &get(const Element_Reference &reference) {
        return std::get<T>(elements[reference]);
    }

    template <Element T, typename... Ts>
    Element_Reference create_element(Ts &&...args) {
        size_t index = next_index++;
        elements.push_back(T{ index, std::forward<Ts>(args)... });
        return Element_Reference{ index };
    }

    template <Element T, typename... Ts>
    Element_Reference add_child(const Element_Reference &parent, Ts &&...args) {
        Element_Reference child = create_element<T>(std::forward<Ts>(args)...);
        add_child_impl(parent, child);
        return child;
    }

    template <typename F>
    bool any_child(const Row_Or_Column auto &parent, F functor) {
        auto do_f = [&functor](const auto &element) -> bool { return functor(element); };

        for (size_t child_index : parent.children) {
            const auto &variant = get_variant(child_index);
            if (std::visit(do_f, variant)) {
                return true;
            }
        }

        return false;
    }

    template <typename F>
    bool no_child(const Row_Or_Column auto &parent, F functor) {
        return !any_child(parent, functor);
    }

    template <typename F>
    bool all_children(const Row_Or_Column auto &parent, F functor) {
        auto do_f = [&functor](const auto &element) -> bool { return functor(element); };

        for (size_t child_index : parent.children) {
            const auto &variant = get_variant(child_index);
            if (!std::visit(do_f, variant)) {
                return false;
            }
        }

        return true;
    }

    template <typename F>
    void for_each_child(Row_Or_Column auto &parent, F functor) {
        for (size_t child_index : parent.children) {
            auto &variant = get_variant(child_index);
            std::visit([&functor](auto &element) { functor(element); }, variant);
        }
    }

    template <Row_Or_Column T, typename F>
    size_t count_children(T &element, F functor) {
        return std::ranges::count_if(element.children, [&](size_t index) {
            return std::visit([&](auto &child) { return functor(child); }, get_variant(index));
        });
    }

    template <Row_Or_Column T>
    void size_child_elements(T &element) {
        const uint32_t base_grow_dimension = get_base_grow_dimension_for_children(element);

        auto dirty_non_fit_dim = [](auto &child) {
            return child.layout.dirty_dims()
                && !(std::holds_alternative<Fit>(child.layout.sizing.horizontal) || std::holds_alternative<Fit>(child.layout.sizing.vertical));
        };

        auto get_adjusted_grow_dimension_for_children = [&]() {
            uint32_t grow_dimension = base_grow_dimension;

            for_each_child(element, [&](auto &child) {
                if (is_unsized_grow_child(element, child)) {
                    if (std::same_as<T, Row>) {
                        assert(!element.layout.dirty_width());
                        grow_dimension -= element.layout.width();
                    } else {
                        assert(!element.layout.dirty_height());
                        grow_dimension -= element.layout.height();
                    }
                }
            });

            return grow_dimension;
        };

        auto do_dynamic_grow = [&]() {
            assert(can_do_dynamic_grow_for_children(element));

            uint32_t grow_dimension = get_adjusted_grow_dimension_for_children();
            size_t unsized_count = count_children(element, [&](auto &child) { return is_unsized_grow_child(element, child); });
            assert(unsized_count > 0);

            for_each_child(element, [&](auto &child) {
                if (is_unsized_grow_child(element, child)) {
                    child.layout.set_width(static_cast<uint32_t>(grow_dimension / unsized_count--));
                    grow_dimension -= child.layout.width();
                }
            });

            assert(unsized_count == 0);
        };

        // Do non-Fit sizing.

        while (any_child(element, dirty_non_fit_dim)) {
            for_each_child(element, [&](auto &child) { do_trivial_sizing(element, child); });

            if (can_do_dynamic_grow_for_children(element)) {
                do_dynamic_grow();
            }

            for_each_child(element, [&](auto &child) {
                if constexpr (row_or_column(child)) {
                    size_child_elements(child);
                }
            });
        }

        // Do Fit sizing.

        if (std::same_as<T, Row> && std::holds_alternative<Fit>(element.layout.sizing.horizontal)) {
            assert(all_children(element, [](auto &child) { return !child.layout.dirty_width(); }));

            uint32_t width = 0;
            for_each_child(element, [&](auto &child) { width += child.layout.width(); });
            element.layout.set_width(width);
        }

        if (!std::same_as<T, Row> && std::holds_alternative<Fit>(element.layout.sizing.vertical)) {
            assert(all_children(element, [](auto &child) { return !child.layout.dirty_height(); }));

            uint32_t height = 0;
            for_each_child(element, [&](auto &child) { height += child.layout.height(); });
            element.layout.set_height(height);
        }
    }

    template <Row_Or_Column T, Element U>
    void do_trivial_sizing(T &element, U &child) {
        std::string width_string;
        std::string height_string;

        if (child.layout.dirty_width()) {
            if constexpr (has_do_horizontal_sizing(child)) {
                child.do_horizontal_sizing(*this, element.layout);
                width_string = std::format("Special horizontal sizing: {}", child.layout.width());
            } else if (!std::same_as<T, Row> && std::holds_alternative<Grow>(child.layout.sizing.horizontal)) {
                child.layout.set_width(element.layout.width());
                width_string = std::format("Grow horizontal sizing: {}", child.layout.width());
            } else if (std::holds_alternative<Fixed>(child.layout.sizing.horizontal)) {
                child.layout.set_width(std::get<Fixed>(child.layout.sizing.horizontal).value);
                width_string = std::format("Fixed horizontal sizing: {}", child.layout.width());
            }
        }

        if (child.layout.dirty_height()) {
            if constexpr (has_do_vertical_sizing(child)) {
                child.do_vertical_sizing(*this, element.layout);
                height_string = std::format("Special vertical sizing: {}", child.layout.height());
            } else if (std::same_as<T, Row> && std::holds_alternative<Grow>(child.layout.sizing.vertical)) {
                child.layout.set_height(element.layout.height());
                height_string = std::format("Grow vertical sizing: {}", child.layout.height());
            } else if (std::holds_alternative<Fixed>(child.layout.sizing.vertical)) {
                child.layout.set_height(std::get<Fixed>(child.layout.sizing.vertical).value);
                height_string = std::format("Fixed vertical sizing: {}", child.layout.height());
            }
        }

        std::string parent_width = element.layout.dirty_width() ? " (has dirty width)" : std::format(" (width: {})", element.layout.width());
        std::string parent_height = element.layout.dirty_height() ? " (dirty height)" : std::format(" (height: {})", element.layout.height());
        if (!width_string.empty() || !height_string.empty()) {
            std::println("Trivial sizing for {} whose parent is {} {}{}", child, element, parent_width, parent_height);
            if (!width_string.empty()) std::println("\t{}", width_string);
            if (!height_string.empty()) std::println("\t{}", height_string);
        } else {
            std::println("Trivial sizing for {} whose parent is {} {}{} (no change)", child, element, parent_width, parent_height);
        }
    }

    template <Row_Or_Column T>
    bool can_do_dynamic_grow_for_children(T &element) {
        bool any_child_blocks = any_child(element, [&](auto &child) -> bool {
            bool blocks = child_blocks_grow_sizing(element, child);

            if (blocks) {
                std::println("Child {} blocks grow sizing for {}", child.index, element.index);
            }

            return blocks;
        });
        return !any_child_blocks;
    }

    template <Element T>
    void reset_layout(T &element) {
        element.layout.reset();

        if constexpr (row_or_column(element)) {
            for_each_child(element, [this](auto &child) { reset_layout(child); });
        }
    }

    Manager(Application *application);
    void reset_layout(const Element_Reference &element_reference);
    void add_child_impl(const Element_Reference &parent, const Element_Reference &child);
    Variant &get_variant(const Element_Reference &element_reference);
    void size_elements(const Vec2U32 &dimensions, const Element_Reference &base_element);
private:
    std::vector<Variant> elements;
    size_t next_index = 0;
};

size_t create_main_row(Application &application);

}

template <layout::Element T>
struct std::formatter<T> {
    constexpr auto parse(auto &context) {
        return context.begin();
    }

    constexpr auto format(const T &element, auto &context) const {
        return std::format_to(context.out(), "{{ type: {}, index: {} }}", T::type_name, element.index);
    }
};