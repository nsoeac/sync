#pragma once

#include "application.hpp"

namespace layout {

auto element_has_dirty_layout = [](size_t element_index, Application &application) {
    return std::visit(
        [](const auto &element) -> bool {
            using T = std::decay_t<decltype(element)>;
            if constexpr (Has_Layout<T>) {
                return !element.layout.dirty_dims();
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
    assert(!layout.dirty_width);

    if (layout.dirty_height) {
        layout.dims.y = application.renderer.get_text_height(FONT_NAME, text, FONT_FORMAT.point_size, layout.dims.x);
        layout.dirty_height = false;
    }
}

void Row::do_sizing(Application &application, const Layout &parent) {
    auto get_current_layout = [&]() -> Layout {
        Layout current_layout = layout;

        for (size_t child_index : children) {
            std::visit(
                [&](auto &element) {
                    using T = std::decay_t<decltype(element)>;
                    if constexpr (Has_Layout<T>) {
                        if (is_special_sizing(element.layout.sizing.horizontal)
                            && !element.layout.dirty_width) {
                            current_layout.dims.x -= element.layout.dims.x;
                        }

                        if (is_special_sizing(element.layout.sizing.vertical)
                            && !element.layout.dirty_height) {
                            current_layout.dims.y -= element.layout.dims.y;
                        }
                    }
                },
                application.get_element_variant(child_index));
        }

        return current_layout;
    };

    while (!std::ranges::none_of(children, [&](size_t index) {
        return element_has_dirty_layout(index, application);
    })) {
        do_generic_sizing(*this, parent);

        std::ranges::for_each(
            children,
            [&](size_t index) {
                std::visit(
                    [&](auto &element) {
                        do_special_sizing(element, application, layout);
                    },
                    application.get_element_variant(index));
            });

        Layout current_layout = get_current_layout();
        size_t horizontal_grow_count = application.count_children_with_horizontal_grow(children);

        for (size_t child_index : children) {
            std::visit(
                [&](auto &element) {
                    using T = std::decay_t<decltype(element)>;
                    if constexpr (Has_Layout<T>) {
                        if (std::holds_alternative<Grow>(element.layout.sizing.vertical)) {
                            element.layout.dims.y = current_layout.dims.y;
                            element.layout.dirty_height = false;
                        }

                        if (std::holds_alternative<Grow>(element.layout.sizing.horizontal) && element.layout.dirty_width) {
                            element.layout.dims.x = static_cast<uint32_t>(current_layout.dims.x / horizontal_grow_count);
                            element.layout.dirty_width = false;

                            --horizontal_grow_count;
                            current_layout.dims.x -= element.layout.dims.x;
                        }
                    }
                },
                application.get_element_variant(child_index));
        }
    }
}

void Column::do_sizing(Application &application, const Layout &parent) {
    // TODO
    std::ignore = application;
    std::ignore = parent;
}

void Video::do_sizing(Application &application, const Layout &parent) {
    std::ignore = application;

    do_default_vertical_sizing(parent, layout);

    if (!layout.dirty_height) {
        if (*render_state) {
            layout.dims.x = (*render_state)->get_width(layout.dims.y);
        } else {
            layout.dims.x = 0;
        }
        layout.dirty_width = false;
    }
}

void Main_Screen::do_sizing(Application &application, const Layout &parent) {
    application.get_element<Row>(row_index).do_sizing(application, parent);
}

Main_Screen::Main_Screen(size_t index) : index{ index } {}

size_t create_main_screen(Application &application) {
    auto main_screen_ref = application.create_element<Main_Screen>();
    auto main_row_ref = application.create_element<Row>();
    {
        Main_Screen &main_screen = application.get_element<Main_Screen>(main_screen_ref);
        main_screen.layout.margin = OUTER_MARGIN;
        main_screen.layout.sizing.horizontal = Grow{};
        main_screen.layout.sizing.vertical = Grow{};
        main_screen.row_index = main_row_ref.element_index;
        Row &main_row = application.get_element<Row>(main_row_ref);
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

    return main_screen_ref.element_index;
}

}