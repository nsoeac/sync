#pragma once

#include "application.hpp"

namespace layout {

void reset_layout(Application &application, auto &element) {
    if constexpr (has_layout(element)) {
        element.layout.reset();
    }

    if constexpr (has_children(element)) {
        application.for_each_child(element, [&application](auto &child) { reset_layout(application, child); });
    }
}

Layout create_window_layout(const Vec2U32 &dimensions);
void do_default_vertical_sizing(const Layout &parent_layout, Layout &layout);
void do_default_horizontal_sizing(const Layout &parent_layout, Layout &layout);
void do_default_layout(const Layout &parent_layout, Layout &layout);
Layout slice_current_layout(Layout &current_layout, size_t &grow_count, bool horizontal);

Layout get_current_layout(Application &application, Children &children, Layout &layout, bool horizontal);
void do_special_sizing_for_children(Application &application, Children &children, Layout &layout);

void do_layout_for_child(Application &application, auto &element, Vec2I32 &cursor, bool horizontal) {
    if constexpr (has_layout(element)) {
        assert(!element.layout.dirty_dims());
        if (element.layout.dirty_pos()) {
            element.layout.set_pos(cursor);
            if (horizontal) {
                cursor.x += element.layout.width();
                std::println("Row child laid out: {} at {} (size is {})", element.index, element.layout.pos(), element.layout.dims());
            } else {
                cursor.y += element.layout.height();
                std::println("Column child laid out: {} at {} (size is {})", element.index, element.layout.pos(), element.layout.dims());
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

void do_fit_sizing(Application &application, auto &element) {
    auto element_sized_in_dimension = [&](auto &child, bool horizontal) -> bool {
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
        auto element_not_sized = [&](const auto &child) -> bool {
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