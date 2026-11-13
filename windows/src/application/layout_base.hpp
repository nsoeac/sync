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
    void do_layout(Application &application, const Layout &parent);
};

struct Column {
    static constexpr std::string_view type_name = "Column"sv;
    size_t index;
    Layout layout;
    Children children;
    Column(size_t index);
    void do_layout(Application &application, const Layout &parent);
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
    void do_vertical_sizing(Application &application, const Layout &parent);
};

struct Video {
    static constexpr std::string_view type_name = "Video"sv;
    size_t index;
    Layout layout;
    std::optional<NV12_Render_State> *render_state;
    Video(size_t index, std::optional<NV12_Render_State> *render_state);
    void do_horizontal_sizing(Application &application, const Layout &parent);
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
concept Has_Do_Horizontal_Sizing = requires(T &element, Application &application, const Layout &parent) {
    Element<T>;
    { element.do_horizontal_sizing(application, parent) } -> std::same_as<void>;
};

template <typename T>
consteval bool has_do_horizontal_sizing(const T &) {
    return Has_Do_Horizontal_Sizing<T>;
}

template <typename T>
concept Has_Do_Vertical_Sizing = requires(T &element, Application &application, const Layout &parent) {
    Element<T>;
    { element.do_vertical_sizing(application, parent) } -> std::same_as<void>;
};

template <typename T>
consteval bool has_do_vertical_sizing(const T &) {
    return Has_Do_Vertical_Sizing<T>;
}

template <typename T>
concept Has_Do_Layout = requires(T &element, Application &application, const Layout &parent) {
    Element<T>;
    { element.do_layout(application, parent) } -> std::same_as<void>;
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