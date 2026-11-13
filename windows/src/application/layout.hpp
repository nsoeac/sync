#pragma once

#include "application.hpp"

namespace layout {

#pragma region New

template <Has_Children T>
uint32_t get_base_grow_dimension_for_children(const T &element) {
    if constexpr (horizontal<T>) {
        assert(!element.layout.dirty_width());
        return element.layout.inner_width();
    } else {
        assert(!element.layout.dirty_height());
        return element.layout.inner_height();
    }
}

template <Has_Children Parent_Type, Element_Type U>
bool is_unsized_grow_child(Parent_Type &element, U &child) {
    bool result;
    if constexpr (horizontal<Parent_Type>) {
        result = std::holds_alternative<Grow>(child.layout.sizing.horizontal) && child.layout.dirty_width();
    } else {
        result = std::holds_alternative<Grow>(child.layout.sizing.vertical) && child.layout.dirty_height();
    }

    if (result) {
        std::println("{} is an unsized Grow child of {}", child.index, element.index);
    } else {
        std::println("{} is NOT an unsized Grow child of {}", child.index, element.index);
    }

    return result;
}

template <Has_Children Parent_Type, Element_Type U>
bool child_blocks_grow_sizing(Parent_Type &, U &child) {
    if constexpr (horizontal<Parent_Type>) {
        return !std::holds_alternative<Grow>(child.layout.sizing.horizontal) && child.layout.dirty_width();
    } else {
        return !std::holds_alternative<Grow>(child.layout.sizing.vertical) && child.layout.dirty_height();
    }
}

template <Has_Children T>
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

template <Has_Children T, Element_Type U>
void do_trivial_sizing(Application &app, T &element, U &child) {
    std::println("Doing trivial sizing for element index {}", child.index);

    std::println("{}", std::format("\tParent is {}", element.index) + (element.layout.dirty_width() ? " (has dirty width)" : std::format(" (width: {})", element.layout.width())) + (element.layout.dirty_height() ? " (dirty height)" : std::format(" (height: {})", element.layout.height())));

    if (child.layout.dirty_width()) {
        if constexpr (has_do_horizontal_sizing(child)) {
            child.do_horizontal_sizing(app, element.layout);
            std::println("\tSpecial horizontal sizing: {}", child.layout.width());
        } else if (!horizontal<T> && std::holds_alternative<Grow>(child.layout.sizing.horizontal)) {
            child.layout.set_width(element.layout.width());
            std::println("\tGrow horizontal sizing: {}", child.layout.width());
        } else if (std::holds_alternative<Fixed>(child.layout.sizing.horizontal)) {
            child.layout.set_width(std::get<Fixed>(child.layout.sizing.horizontal).value);
            std::println("\tFixed horizontal sizing: {}", child.layout.width());
        }
    }

    if (child.layout.dirty_height()) {
        if constexpr (has_do_vertical_sizing(child)) {
            child.do_vertical_sizing(app, element.layout);
            std::println("\tSpecial vertical sizing: {}", child.layout.height());
        } else if (horizontal<T> && std::holds_alternative<Grow>(child.layout.sizing.vertical)) {
            child.layout.set_height(element.layout.height());
            std::println("\tGrow vertical sizing: {}", child.layout.height());
        } else if (std::holds_alternative<Fixed>(child.layout.sizing.vertical)) {
            child.layout.set_height(std::get<Fixed>(child.layout.sizing.vertical).value);
            std::println("\tFixed vertical sizing: {}", child.layout.height());
        }
    }
}

template <Has_Children T>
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
                if (horizontal<T>) {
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
            if constexpr (has_children(child)) {
                size_child_elements(app, child);
            }
        });
    }

    // Do Fit sizing.

    if (horizontal<T> && std::holds_alternative<Fit>(element.layout.sizing.horizontal)) {
        assert(app.all_children(element, [](auto &child) { return !child.layout.dirty_width(); }));

        uint32_t width = 0;
        app.for_each_child(element, [&](auto &child) { width += child.layout.width(); });
        element.layout.set_width(width);
    }

    if (!horizontal<T> && std::holds_alternative<Fit>(element.layout.sizing.vertical)) {
        assert(app.all_children(element, [](auto &child) { return !child.layout.dirty_height(); }));

        uint32_t height = 0;
        app.for_each_child(element, [&](auto &child) { height += child.layout.height(); });
        element.layout.set_height(height);
    }
}

template <Element_Type T>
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

    if constexpr (has_children(element)) {
        size_child_elements(app, element);
    }
}

#pragma endregion

void reset_layout(Application &application, auto &element) {
    element.layout.reset();

    if constexpr (has_children(element)) {
        application.for_each_child(element, [&application](auto &child) { reset_layout(application, child); });
    }
}

void do_generic_vertical_sizing(const Layout &parent_layout, Layout &layout);
void do_generic_horizontal_sizing(const Layout &parent_layout, Layout &layout);
void do_default_layout(const Layout &parent_layout, Layout &layout);
Layout slice_current_layout(Layout &current_layout, size_t &grow_count, bool horizontal);

void do_layout_for_child(Application &application, auto &element, Vec2I32 &cursor, bool horizontal) {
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

bool any_child_has_dirty_dims(Application &application, auto &element) {
    return application.any_child(element, [](const auto &child) -> bool {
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

        application.for_each_child(element, check_dimension);
        return max;
    };

    auto all_children_sized_in_dimension = [&](bool horizontal) -> bool {
        auto element_not_sized = [&](const Element_Type auto &child) -> bool {
            return horizontal ? child.layout.dirty_width() : child.layout.dirty_height();
        };

        return !application.any_child(element, element_not_sized);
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