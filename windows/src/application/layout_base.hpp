#pragma once

static constexpr Vec4F BLACK{ 0.0f, 0.0f, 0.0f, 1.0f };
static constexpr Vec4F LIGHT_GREY{ 0.8f, 0.8f, 0.8f, 1.0f };
static constexpr Vec4F WHITE{ 1.0f, 1.0f, 1.0f, 1.0f };
static constexpr Vec4F RED{ 1.0f, 0.0f, 0.0f, 1.0f };
static constexpr uint32_t OUTER_MARGIN = 4;
static constexpr uint32_t PADDING = 2;
static constexpr otf::Format FONT_FORMAT{ 12, 96 };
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
    Fixed(uint32_t value) : value{ value } {}
};

using Sizing = std::variant<Grow, Special, Fixed, Fit>;
using Children = std::vector<size_t>; // Indices.

struct Sizing_2D {
    Sizing horizontal;
    Sizing vertical;
};

struct Layout {
    Sizing_2D sizing;
    Vec2U32 dims{};
    Vec2I32 pos{};
    uint32_t margin = 0;
    uint32_t padding = 0;
    bool dirty_width = true;
    bool dirty_height = true;
    bool dirty_pos = true;

    bool dirty() const {
        return dirty_dims() || dirty_pos;
    }

    bool dirty_dims() const {
        return dirty_width || dirty_height;
    }
};

inline Layout create_window_layout(uint32_t width, uint32_t height) {
    Layout layout;
    layout.dims = { width, height };
    layout.dirty_width = false;
    layout.dirty_height = false;
    layout.dirty_pos = false;
    return layout;
}

inline bool is_generic_sizing(const Sizing &sizing) {
    auto overloads = Overloads{
        [&](const Grow &) { return true; },
        [&](const Fixed &) { return true; },
        [](const auto &) { return false; }
    };

    return std::visit(overloads, sizing);
}

inline void do_default_horizontal_sizing(const Layout &parent, Layout &layout) {
    auto overloads = Overloads{
        [&](const Grow &) {
            layout.dims.x = parent.dims.x - layout.margin * 2;
        },
        [&](const Fixed &fixed) {
            layout.dims.x = fixed.value + layout.margin * 2;
        },
        [](const auto &) {
            throw std::runtime_error("Invalid default sizing variant");
        }
    };

    if (!parent.dirty_width && layout.dirty_width) {
        std::visit(overloads, layout.sizing.horizontal);
        layout.dirty_width = false;
    }
}

inline void do_default_vertical_sizing(const Layout &parent, Layout &layout) {
    auto overloads = Overloads{
        [&](const Grow &) {
            layout.dims.y = parent.dims.y - layout.margin * 2;
        },
        [&](const Fixed &fixed) {
            layout.dims.y = fixed.value + layout.margin * 2;
        },
        [](const auto &) {
            throw std::runtime_error("Invalid default sizing variant");
        }
    };

    if (!parent.dirty_height && layout.dirty_height) {
        std::visit(overloads, layout.sizing.vertical);
        layout.dirty_height = false;
    }
}

inline void do_default_layout(const Layout &parent, Layout &layout) {
    if (!layout.dirty_width && !layout.dirty_height) {
        layout.pos = parent.pos + Vec2I32{ static_cast<int32_t>(layout.margin), static_cast<int32_t>(layout.margin) };
        layout.dirty_pos = false;
    }
}

struct Row {
    size_t index;
    Layout layout;
    Children children;

    Row(size_t index) : index{ index } {}

    void do_sizing(Application &application, const Layout &parent);
    void do_layout(Application &application, const Layout &parent);
};

struct Column {
    size_t index;
    Layout layout;
    Children children;

    Column(size_t index) : index{ index } {}

    void do_sizing(Application &application, const Layout &parent);
    void do_layout(Application &application, const Layout &parent);
};

struct Checkbox {
    size_t index;
    Layout layout;

    Checkbox(size_t index) : index{ index } {}

    void do_sizing(Application &application, const Layout &parent);
};

struct Text {
    size_t index;
    Layout layout;
    std::string_view text;
    Text(size_t index) : index{ index } {}
    void do_sizing(Application &application, const Layout &parent);
};

struct Video {
    size_t index;
    Layout layout;
    std::optional<NV12_Render_State> *render_state;
    Video(size_t index, std::optional<NV12_Render_State> *render_state) : index{ index }, render_state{ render_state } {}
    void do_sizing(Application &application, const Layout &parent);
};

using Element_Variant = std::variant<Row, Column, Video, Checkbox, Text>;

template <typename T>
concept Has_Do_Sizing = requires(T &element, Application &application, const Layout &parent) {
    { element.do_sizing(application, parent) } -> std::same_as<void>;
};

template <typename T>
concept Has_Layout = requires(T &element) {
    { element.layout } -> std::same_as<Layout &>;
};

consteval bool has_layout(const auto &element) {
    using T = std::decay_t<decltype(element)>;
    return layout::Has_Layout<T>;
}

void do_generic_sizing(auto &element, const Layout &parent) {
    if (is_generic_sizing(element.layout.sizing.horizontal)) {
        do_default_horizontal_sizing(parent, element.layout);
    }

    if (is_generic_sizing(element.layout.sizing.vertical)) {
        do_default_vertical_sizing(parent, element.layout);
    }
}

void do_default_sizing(auto &element, Application &application, const Layout &parent) {
    using T = std::decay_t<decltype(element)>;
    if constexpr (Has_Do_Sizing<T>) {
        element.do_sizing(application, parent);
    } else if constexpr (Has_Layout<T>) {
        if (!parent.dirty_height) {
            do_default_vertical_sizing(parent.dims, element.layout);
        }
        if (!parent.dirty_width) {
            do_default_horizontal_sizing(parent.dims, element.layout);
        }
    }
}

inline bool is_special_sizing(Sizing sizing) {
    return std::holds_alternative<Special>(sizing)
        || std::holds_alternative<Fixed>(sizing);
}

void do_special_sizing(auto &element, Application &application, const Layout &parent) {
    if constexpr (has_layout(element)) {
        if (is_special_sizing(element.layout.sizing.horizontal)
            || is_special_sizing(element.layout.sizing.vertical)) {
            element.do_sizing(application, parent);
        }
    }
}

size_t create_main_row(Application &application);

}