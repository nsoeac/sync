#pragma once

#include "base.hpp"

namespace layout {

Element_Reference create_main_row(Application &application);

void do_default_layout(const Layout &parent_layout, Layout &layout);

template <Row_Or_Column Parent_Type>
void do_layout_for_child(Manager &manager, Element auto &element, Vec2I32 &cursor) {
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
        element.do_layout(manager, element.layout);
    }
}

}