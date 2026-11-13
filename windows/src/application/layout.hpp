#pragma once

#include "application.hpp"

namespace layout {

#pragma region New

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

template <Row_Or_Column T>
bool can_do_dynamic_grow_for_children(Application &app, T &element) {
    bool any_child_blocks = app.any_child(element, [&](auto &child) -> bool {
        bool blocks = child_blocks_grow_sizing(element, child);

        if (blocks) {
            std::println("Child {} blocks grow sizing for {}", child.index, element.index);
        }

        return blocks;
    });
    return !any_child_blocks;
}

template <Row_Or_Column T, Element U>
void do_trivial_sizing(Application &app, T &element, U &child) {
    std::string width_string;
    std::string height_string;

    if (child.layout.dirty_width()) {
        if constexpr (has_do_horizontal_sizing(child)) {
            child.do_horizontal_sizing(app, element.layout);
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
            child.do_vertical_sizing(app, element.layout);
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
void size_child_elements(Application &app, T &element) {
    const uint32_t base_grow_dimension = get_base_grow_dimension_for_children(element);

    auto dirty_non_fit_dim = [](auto &child) {
        return child.layout.dirty_dims()
            && !(std::holds_alternative<Fit>(child.layout.sizing.horizontal) || std::holds_alternative<Fit>(child.layout.sizing.vertical));
    };

    auto get_adjusted_grow_dimension_for_children = [&]() {
        uint32_t grow_dimension = base_grow_dimension;

        app.for_each_child(element, [&](auto &child) {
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
        assert(can_do_dynamic_grow_for_children(app, element));

        uint32_t grow_dimension = get_adjusted_grow_dimension_for_children();
        size_t unsized_count = app.count_children(element, [&](auto &child) { return is_unsized_grow_child(element, child); });
        assert(unsized_count > 0);

        app.for_each_child(element, [&](auto &child) {
            if (is_unsized_grow_child(element, child)) {
                child.layout.set_width(static_cast<uint32_t>(grow_dimension / unsized_count--));
                grow_dimension -= child.layout.width();
            }
        });

        assert(unsized_count == 0);
    };

    // Do non-Fit sizing.

    while (app.any_child(element, dirty_non_fit_dim)) {
        app.for_each_child(element, [&](auto &child) { do_trivial_sizing(app, element, child); });

        if (can_do_dynamic_grow_for_children(app, element)) {
            do_dynamic_grow();
        }

        app.for_each_child(element, [&](auto &child) {
            if constexpr (row_or_column(child)) {
                size_child_elements(app, child);
            }
        });
    }

    // Do Fit sizing.

    if (std::same_as<T, Row> && std::holds_alternative<Fit>(element.layout.sizing.horizontal)) {
        assert(app.all_children(element, [](auto &child) { return !child.layout.dirty_width(); }));

        uint32_t width = 0;
        app.for_each_child(element, [&](auto &child) { width += child.layout.width(); });
        element.layout.set_width(width);
    }

    if (!std::same_as<T, Row> && std::holds_alternative<Fit>(element.layout.sizing.vertical)) {
        assert(app.all_children(element, [](auto &child) { return !child.layout.dirty_height(); }));

        uint32_t height = 0;
        app.for_each_child(element, [&](auto &child) { height += child.layout.height(); });
        element.layout.set_height(height);
    }
}

template <Element T>
void size_base_element(Application &app, T &element, const Vec2U32 &dimensions) {
    if (element.layout.dirty_width()) {
        if (std::holds_alternative<Grow>(element.layout.sizing.horizontal)) {
            element.layout.set_width(dimensions.x);
        } else if (std::holds_alternative<Fixed>(element.layout.sizing.horizontal)) {
            element.layout.set_width(std::get<Fixed>(element.layout.sizing.horizontal).value);
        } else {
            throw std::runtime_error("Unexpected");
        }
    }

    if (element.layout.dirty_height()) {
        if (std::holds_alternative<Grow>(element.layout.sizing.vertical)) {
            element.layout.set_height(dimensions.y);
        } else if (std::holds_alternative<Fixed>(element.layout.sizing.vertical)) {
            element.layout.set_height(std::get<Fixed>(element.layout.sizing.vertical).value);
        } else {
            throw std::runtime_error("Unexpected");
        }
    }

    assert(!element.layout.dirty_dims());

    if constexpr (row_or_column(element)) {
        size_child_elements(app, element);
    }
}

#pragma endregion

void reset_layout(Application &application, auto &element) {
    element.layout.reset();

    if constexpr (row_or_column(element)) {
        application.for_each_child(element, [&application](auto &child) { reset_layout(application, child); });
    }
}

void do_default_layout(const Layout &parent_layout, Layout &layout);

template <Row_Or_Column Parent_Type>
void do_layout_for_child(Application &application, Element auto &element, Vec2I32 &cursor) {
    assert(!element.layout.dirty_dims());
    if (element.layout.dirty_pos()) {
        element.layout.set_pos(cursor);
        if (std::same_as<Parent_Type, Row>) {
            cursor.x += element.layout.width();
            // std::println("Row child laid out: {} at {} (size is {})", element.index, element.layout.pos(), element.layout.dims());
        } else {
            cursor.y += element.layout.height();
            // std::println("Column child laid out: {} at {} (size is {})", element.index, element.layout.pos(), element.layout.dims());
        }
    }

    if constexpr (has_do_layout(element)) {
        element.do_layout(application, element.layout);
    }
}

}