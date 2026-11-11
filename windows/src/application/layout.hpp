#include "sizing.hpp"

namespace layout {

void do_layout_for_child(auto &element, Vec2I32 &cursor, bool horizontal) {
    if constexpr (has_layout(element)) {
        if (!element.layout.dirty_pos) {
            element.layout.pos = cursor;
            if (horizontal) {
                cursor.x += element.layout.dims.x;
            } else {
                cursor.y += element.layout.dims.y;
            }
            element.layout.dirty_pos = false;
        }
    }
}

void Row::do_layout(Application &application, const Layout &parent) {
    do_default_layout(parent, layout);

    assert(!layout.dirty_pos);

    Vec2I32 cursor = layout.pos;
    for (size_t child_index : children) {
        std::visit(
            [&](auto &element) -> void {
                do_layout_for_child(element, cursor, true);
            },
            application.get_element_variant(child_index));
    }
}

void Column::do_layout(Application &application, const Layout &parent) {
    do_default_layout(parent, layout);

    assert(!layout.dirty_pos);

    Vec2I32 cursor = layout.pos;
    for (size_t child_index : children) {
        std::visit(
            [&](auto &element) -> void {
                do_layout_for_child(element, cursor, false);
            },
            application.get_element_variant(child_index));
    }
}

void Main_Screen::do_layout(Application &application, const Layout &parent) {
    application.get_element<Row>(row_index).do_layout(application, parent);
}

}