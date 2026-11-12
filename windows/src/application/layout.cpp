#include "layout.hpp"

namespace layout {

Layout create_window_layout(const Vec2U32 &dimensions) {
    Layout layout;
    layout.set_dims(dimensions);
    layout.set_pos({});
    return layout;
}

void do_default_vertical_sizing(const Layout &parent_layout, Layout &layout) {
    auto overloads = Overloads{
        [&](const Grow &) {
            layout.set_height(parent_layout.dims().y - layout.margin * 2);
        },
        [&](const Fixed &fixed) {
            layout.set_height(fixed.value + layout.margin * 2);
        },
        [](const auto &) {}
    };

    if (layout.dirty_height() && !parent_layout.dirty_height()) {
        std::visit(overloads, layout.sizing.vertical);
    }
}

void do_default_horizontal_sizing(const Layout &parent_layout, Layout &layout) {
    auto overloads = Overloads{
        [&](const Grow &) {
            layout.set_width(parent_layout.dims().x - layout.margin * 2);
        },
        [&](const Fixed &fixed) {
            layout.set_width(fixed.value + layout.margin * 2);
        },
        [](const auto &) {}
    };

    if (layout.dirty_width() && !parent_layout.dirty_width()) {
        std::visit(overloads, layout.sizing.horizontal);
    }
}

void do_default_layout(const Layout &parent_layout, Layout &layout) {
    if (layout.dirty_pos() && !layout.dirty_dims() && !parent_layout.dirty_pos()) {
        layout.set_pos(parent_layout.pos() + Vec2I32{ static_cast<int32_t>(layout.margin), static_cast<int32_t>(layout.margin) });
    }
}

Row::Row(size_t index) : index{ index } {}

Column::Column(size_t index) : index{ index } {}

Checkbox::Checkbox(size_t index) : index{ index } {}

Text::Text(size_t index) : index{ index } {}

Video::Video(size_t index, std::optional<NV12_Render_State> *render_state) : index{ index }, render_state{ render_state } {}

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

void Checkbox::do_sizing(Application &application, const Layout &parent) {
    std::ignore = application;
    do_generic_sizing(*this, parent);
}

void Text::do_sizing(Application &application, const Layout &parent) {
    do_default_horizontal_sizing(parent, layout);
    assert(!layout.dirty_width());

    if (layout.dirty_height()) {
        layout.set_height(application.renderer.get_text_height(FONT_NAME, text, FONT_FORMAT.point_size, layout.width()));
    }
}

void Row::do_sizing(Application &application, const Layout &parent) {
    while (any_child_has_dirty_dims(application, *this)) {
        do_generic_sizing(*this, parent);
        do_special_sizing_for_children(application, children, layout);

        Layout current_layout = get_current_layout(application, children, layout, true);
        size_t grow_count = application.count_children_with_grow(children, true);
        bool grow_count_started_at_zero = grow_count == 0;

        for (size_t child_index : children) {
            std::visit(
                [&](auto &element) {
                    using T = std::decay_t<decltype(element)>;
                    if constexpr (Has_Layout<T>) {
                        if (element.layout.dirty_height()) {
                            if (std::holds_alternative<Grow>(element.layout.sizing.vertical)) {
                                element.layout.set_height(current_layout.height());
                            } else {
                                throw std::runtime_error("Unimplemented");
                            }
                        }

                        if (element.layout.dirty_width()) {
                            if (grow_count_started_at_zero) {
                                element.do_sizing(application, current_layout);
                            } else {
                                element.do_sizing(application, slice_current_layout(current_layout, grow_count, true));
                            }
                        }
                    }
                },
                application.get_element_variant(child_index));
        }
    }

    do_fit_sizing(application, *this);
}

void Column::do_sizing(Application &application, const Layout &parent) {
    while (any_child_has_dirty_dims(application, *this)) {
        do_generic_sizing(*this, parent);
        do_special_sizing_for_children(application, children, layout);

        Layout current_layout = get_current_layout(application, children, layout, false);
        size_t grow_count = application.count_children_with_grow(children, false);
        bool grow_count_started_at_zero = grow_count == 0;

        for (size_t child_index : children) {
            std::visit(
                [&](auto &element) {
                    using T = std::decay_t<decltype(element)>;
                    if constexpr (Has_Layout<T>) {
                        if (element.layout.dirty_width()) {
                            if (std::holds_alternative<Grow>(element.layout.sizing.horizontal)) {
                                element.layout.set_width(current_layout.width());
                            } else {
                                throw std::runtime_error("Unimplemented");
                            }
                        }

                        if (element.layout.dirty_height()) {
                            if (grow_count_started_at_zero) {
                                element.do_sizing(application, current_layout);
                            } else {
                                element.do_sizing(application, slice_current_layout(current_layout, grow_count, false));
                            }
                        }
                    }
                },
                application.get_element_variant(child_index));
        }
    }

    do_fit_sizing(application, *this);
}

void Video::do_sizing(Application &application, const Layout &parent) {
    std::ignore = application;

    do_default_vertical_sizing(parent, layout);

    if (!layout.dirty_height() && layout.dirty_width()) {
        if (*render_state) {
            layout.set_width((*render_state)->get_width(layout.height()));
        } else {
            layout.set_width(0);
        }
    }
}

Layout get_current_layout(Application &application, Children &children, Layout &layout, bool horizontal) {
    Layout current_layout = layout;

    for (size_t child_index : children) {
        std::visit(
            [&](auto &element) {
                using T = std::decay_t<decltype(element)>;
                if constexpr (Has_Layout<T>) {
                    if (horizontal) {
                        if (!element.layout.dirty_width()) {
                            current_layout.set_width(current_layout.width() - element.layout.width());
                        }
                    } else {
                        if (!element.layout.dirty_height()) {
                            current_layout.set_height(current_layout.height() - element.layout.height());
                        }
                    }
                }
            },
            application.get_element_variant(child_index));
    }

    return current_layout;
}

void do_special_sizing_for_children(Application &application, Children &children, Layout &layout) {
    for (size_t index : children) {
        std::visit(
            [&](auto &element) {
                do_default_sizing(element, application, layout);
            },
            application.get_element_variant(index));
    }
}

Layout slice_current_layout(Layout &current_layout, size_t &grow_count, bool horizontal) {
    Layout current_layout_copy = current_layout;
    if (horizontal) {
        current_layout_copy.set_width(static_cast<uint32_t>(current_layout.width() / grow_count));
        current_layout.set_width(current_layout.width() - current_layout_copy.width());
    } else {
        current_layout_copy.set_height(static_cast<uint32_t>(current_layout.height() / grow_count));
        current_layout.set_height(current_layout.height() - current_layout_copy.height());
    }

    --grow_count;
    return current_layout_copy;
}

size_t create_main_row(Application &application) {
    auto main_row_ref = application.create_element<Row>();
    {
        Row &main_row = application.get_element<Row>(main_row_ref);
        main_row.layout.margin = OUTER_MARGIN;
        main_row.layout.sizing.horizontal = Grow{};
        main_row.layout.sizing.vertical = Grow{};
    }

    auto left_column_ref = application.add_child<Column>(main_row_ref);
    {
        Column &left_column = application.get_element<Column>(left_column_ref);
        left_column.layout.sizing.horizontal = Grow{};
        left_column.layout.sizing.vertical = Grow{};
    }

    {
        {
            auto checkbox_and_label_row_ref = application.add_child<Row>(left_column_ref);
            auto checkbox_ref = application.add_child<Checkbox>(checkbox_and_label_row_ref);
            auto checkbox_label_ref = application.add_child<Text>(checkbox_and_label_row_ref);
            Row &checkbox_and_label_row = application.get_element<Row>(checkbox_and_label_row_ref);
            Checkbox &checkbox = application.get_element<Checkbox>(checkbox_ref);
            Text &label = application.get_element<Text>(checkbox_label_ref);
            checkbox_and_label_row.layout.sizing.vertical = Fit{};
            checkbox_and_label_row.layout.sizing.horizontal = Grow{};
            checkbox.layout.sizing.horizontal = Fixed{ LINE_HEIGHT };
            checkbox.layout.sizing.vertical = Grow{};
            label.layout.sizing.horizontal = Grow{};
            label.layout.sizing.vertical = Special{};
            label.text = "Connect automatically";
        }

        // Row &path = application.add_child<Row>(left_column);
        // Column &files = application.add_child<Column>(left_column);
    }

    auto video_ref = application.add_child<Video>(main_row_ref, &application.decoder.render_state);
    {
        Video &video = application.get_element<Video>(video_ref);
        video.layout.sizing.horizontal = Special{};
        video.layout.sizing.vertical = Grow{};
    }

    return main_row_ref.index;
}

}