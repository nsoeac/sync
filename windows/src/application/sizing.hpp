#pragma once

#include "application.hpp"

namespace layout {

auto element_has_dirty_dims = [](size_t element_index, Application &application) {
    return std::visit(
        [](const auto &element) -> bool {
            using T = std::decay_t<decltype(element)>;
            if constexpr (Has_Layout<T>) {
                return element.layout.dirty_dims();
            } else {
                return false;
            }
        },
        application.get_element_variant(element_index));
};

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

Layout get_current_layout(Application &application, Children &children, Layout &layout, bool horizontal) {
    Layout current_layout = layout;

    for (size_t child_index : children) {
        std::visit(
            [&](auto &element) {
                using T = std::decay_t<decltype(element)>;
                if constexpr (Has_Layout<T>) {
                    if (horizontal) {
                        if (is_special_sizing(element.layout.sizing.horizontal)
                            && !element.layout.dirty_width()) {
                            current_layout.set_width(current_layout.width() - element.layout.width());
                        }
                    } else {
                        if (is_special_sizing(element.layout.sizing.vertical)
                            && !element.layout.dirty_height()) {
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
                do_special_sizing(element, application, layout);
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
        return static_cast<uint32_t>(std::ranges::max(element.children, {}, [&](size_t child_index) -> uint32_t {
            return std::visit(
                [&](auto &element) -> uint32_t {
                    if (has_layout(element)) {
                        if (horizontal) {
                            return element.layout.width();
                        } else {
                            return element.layout.height();
                        }
                    } else {
                        return 0;
                    }
                },
                application.get_element_variant(child_index));
        }));
    };

    auto all_children_sized_in_dimension = [&](bool horizontal) -> bool {
        return std::ranges::all_of(
            element.children,
            [&](size_t child_index) {
                return std::visit(
                    [&](auto &child) {
                        return element_sized_in_dimension(child, horizontal);
                    },
                    application.get_element_variant(child_index));
            });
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

void Row::do_sizing(Application &application, const Layout &parent) {
    while (!std::ranges::none_of(children, [&](size_t index) {
        return element_has_dirty_dims(index, application);
    })) {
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
    while (!std::ranges::none_of(children, [&](size_t index) {
        return element_has_dirty_dims(index, application);
    })) {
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
            layout.set_height(0);
        }
    }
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