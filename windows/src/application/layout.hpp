#pragma once

#include "application.hpp"

namespace layout {

auto element_has_dirty_layout = [](size_t element_index, Application &application) {
    return std::visit(
        [](const auto &element) -> bool {
            using T = std::decay_t<decltype(element)>;
            if constexpr (Has_Layout<T>) {
                return !element.layout.dirty();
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

        if (layout.dirty()) {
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
                            element.layout.dims.x = current_layout.dims.x / horizontal_grow_count;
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
            layout.dims.x = render_state->get_width(layout.dims.y);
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

    Column &left_column = application.create_element<Column>();
    row.children.push_back(left_column.index);
    left_column.layout.sizing.horizontal = Grow{};
    left_column.layout.sizing.vertical = Grow{};

    {
        {
            Row &checkbox_and_label_row = application.create_element<Row>();
            left_column.children.push_back(checkbox_and_label_row.index);

            Checkbox &checkbox = application.create_element<Checkbox>();
            checkbox_and_label_row.children.push_back(checkbox.index);

            Text &checkbox_label = application.create_element<Text>();
            checkbox_and_label_row.children.push_back(checkbox_label.index);
        }

        Row &path = application.create_element<Row>();
        left_column.children.push_back(path.index);

        Column &files = application.create_element<Column>();
        left_column.children.push_back(files.index);
    }

    Column &right_column = application.create_element<Column>();
    row.children.push_back(right_column.index);
    right_column.layout.sizing.horizontal = Special{}; // Until a video is shown.
    right_column.layout.sizing.vertical = Grow{};
}
}