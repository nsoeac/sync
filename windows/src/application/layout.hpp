#pragma once

#include "application.hpp"

namespace layout {

#pragma region New

template <Has_Layout T>
void size_child_elements(Application &app, T &element) {
    auto dirty_non_fit_dim = [](auto &child) {
        return child.layout.dirty_dims()
            && !(std::holds_alternative<Fit>(child.layout.sizing.horizontal) || std::holds_alternative<Fit>(child.layout.sizing.vertical));
    };

    // Process all non-Fit.

    while (app.any_child_with_layout(element, dirty_non_fit_dim)) {
        app.for_each_child_with_layout(element, [](auto &child) {
            if constexpr (has_do_horizontal_sizing(child)) {
                child.do_horizontal_sizing(app, element);
            } else if (std::same_as<T, Column> && std::holds_alternative<Grow>(child.layout.sizing.horizontal)) {
                child.layout.set_width(element.layout.width());
            } else if (std::holds_alternative<Fixed>(child.layout.sizing.horizontal)) {
                child.layout.set_width(std::get<Fixed>(child.layout.sizing.horizontal).value);
            }
            if constexpr (has_do_vertical_sizing(child)) {
                child.do_vertical_sizing(app, element);
            } else if (std::same_as<T, Row> && std::holds_alternative<Grow>(child.layout.sizing.vertical)) {
                child.layout.set_height(element.layout.height());
            } else if (std::holds_alternative<Fixed>(child.layout.sizing.vertical)) {
                child.layout.set_height(std::get<Fixed>(child.layout.sizing.vertical).value);
            }
        });
    }
}

template <Has_Layout T>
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
    size_child_elements(app, element);
}

#pragma endregion

void reset_layout(Application &application, auto &element) {
    if constexpr (has_layout(element)) {
        element.layout.reset();
    }

    if constexpr (has_children(element)) {
        application.for_each_child(element, [&application](auto &child) { reset_layout(application, child); });
    }
}

Layout create_window_layout(const Vec2U32 &dimensions);
void do_generic_vertical_sizing(const Layout &parent_layout, Layout &layout);
void do_generic_horizontal_sizing(const Layout &parent_layout, Layout &layout);
void do_default_layout(const Layout &parent_layout, Layout &layout);
Layout slice_current_layout(Layout &current_layout, size_t &grow_count, bool horizontal);

Layout get_current_layout(Application &application, Children &children, Layout &layout, bool horizontal);

void do_layout_for_child(Application &application, auto &element, Vec2I32 &cursor, bool horizontal) {
    if constexpr (has_layout(element)) {
        assert(!element.layout.dirty_dims());
        if (element.layout.dirty_pos()) {
            element.layout.set_pos(cursor);
            if (horizontal) {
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

bool any_child_has_dirty_dims(Application &application, auto &element) {
    return application.any_child_with_layout(
        element,
        [](const auto &child) -> bool {
            return child.layout.dirty_dims();
        });
}

void do_fit_sizing(Application &application, Element_Type auto &element) {
    auto element_sized_in_dimension = [&](Element_Type auto &child, bool horizontal) -> bool {
        if (has_layout(child)) {
            if (horizontal) {
                return !child.layout.dirty_width();
            } else {
                return !child.layout.dirty_height();
            }
        } else {
            return true;
        }
    };

    auto get_largest_child_dimension = [&](bool horizontal) -> uint32_t {
        uint32_t max = 0;

        auto check_dimension = [&](auto &element) {
            uint32_t dimension = horizontal ? element.layout.width() : element.layout.height();
            max = std::max(dimension, max);
        };

        application.for_each_child_with_layout(element, check_dimension);
        return max;
    };

    auto all_children_sized_in_dimension = [&](bool horizontal) -> bool {
        auto element_not_sized = [&](const Element_Type auto &child) -> bool {
            return horizontal ? child.layout.dirty_width() : child.layout.dirty_height();
        };

        return !application.any_child_with_layout(element, element_not_sized);
    };

    if (element.layout.dirty_width() && std::holds_alternative<Fit>(element.layout.sizing.horizontal)) {
        if (all_children_sized_in_dimension(true)) {
            element.layout.set_width(get_largest_child_dimension(true));
        }
    }

    if (element.layout.dirty_height() && std::holds_alternative<Fit>(element.layout.sizing.vertical)) {
        if (all_children_sized_in_dimension(false)) {
            element.layout.set_height(get_largest_child_dimension(false));
        }
    }
}

}