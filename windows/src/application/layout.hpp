#include "sizing.hpp"

namespace layout {

void reset_layout(Application &application, auto &element) {
    using T = std::decay_t<decltype(element)>;

    if constexpr (Has_Layout<T>) {
        element.layout.reset();
    }

    if constexpr (std::same_as<T, Column> || std::same_as<T, Row>) {
        std::ranges::for_each(
            element.children,
            [&](size_t index) {
                auto &variant = application.get_element_variant(index);
                std::visit(
                    [&](auto &element) { reset_layout(application, element); },
                    variant);
            });
    }
}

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

void Row::do_layout(Application &application, const Layout &parent) {
    do_default_layout(parent, layout);

    assert(!layout.dirty_pos());

    Vec2I32 cursor = layout.pos();
    for (size_t child_index : children) {
        std::visit(
            [&](auto &element) -> void {
                do_layout_for_child(application, element, cursor, true);
            },
            application.get_element_variant(child_index));
    }
}

void Column::do_layout(Application &application, const Layout &parent) {
    do_default_layout(parent, layout);

    assert(!layout.dirty_pos());

    Vec2I32 cursor = layout.pos();
    for (size_t child_index : children) {
        std::visit(
            [&](auto &element) -> void {
                do_layout_for_child(application, element, cursor, false);
            },
            application.get_element_variant(child_index));
    }
}

}