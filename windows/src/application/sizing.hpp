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
    auto conditionally_do_special_sizing = [&](auto &element) {
        if constexpr (has_layout(element)) {
            if (has_special_sizing(element)) {
                element.do_sizing(application, layout);
            }
        }
    };

    auto get_current_layout = [&]() -> Layout {
        Layout current_layout = layout;

        for (size_t child_index : children) {
            std::visit(
                [&](auto &element) {
                    using T = std::decay_t<decltype(element)>;
                    if constexpr (Has_Layout<T>) {
                        if (std::holds_alternative<Special>(element.layout.sizing.horizontal)
                            && !element.layout.dirty_width) {
                            current_layout.dims.x -= element.layout.dims.x;
                        }

                        if (std::holds_alternative<Special>(element.layout.sizing.vertical)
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

        if (layout.dirty_dims()) {
            throw std::runtime_error("Unexpected state");
        }

        if (application.any_child_has_special_sizing(children)) {
            for (size_t child_index : children) {
                std::visit(conditionally_do_special_sizing, application.get_element_variant(child_index));
            }
        }

        if (application.any_child_has_special_sizing(children)) {
            throw std::runtime_error("Unexpected state: unsized special");
        }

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
    row.do_sizing(application, parent);
}

Main_Screen::Main_Screen(size_t index, Application &application) : row{ index } {
    layout.margin = OUTER_MARGIN;
    layout.sizing.horizontal = Grow{};
    layout.sizing.vertical = Grow{};

    Column &left_column = application.add_child<Column>(row);
    left_column.layout.sizing.horizontal = Grow{};
    left_column.layout.sizing.vertical = Grow{};

    {
        {
            Row &checkbox_and_label_row = application.add_child<Row>(left_column);
            Checkbox &checkbox = application.add_child<Checkbox>(checkbox_and_label_row);
            checkbox.layout.sizing.horizontal = Fixed{ LINE_HEIGHT };
            checkbox.layout.sizing.vertical = Grow{};
            Text &checkbox_label = application.add_child<Text>(checkbox_and_label_row);
            checkbox.layout.sizing.horizontal = Grow{};
            checkbox.layout.sizing.vertical = Special{};
            checkbox_label.text = "Connect automatically";
        }

        // Row &path = application.add_child<Row>(left_column);
        // Column &files = application.add_child<Column>(left_column);
    }

    Video &video = application.add_child<Video>(row, &application.decoder.render_state);
    video.layout.sizing.horizontal = Special{}; // Until a video is shown.
    video.layout.sizing.vertical = Grow{};
}

}