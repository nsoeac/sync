#include "layout.hpp"

#include "../application.hpp"

static std::string_view get_filename_from_application(Application *app, void *user_data, size_t index) {
    return app->get_file_name(user_data, index);
}

static void populate_child_inner_heights_from_application(Application *app, layout::Scrollable_List *scrollable_list, void *user_data) {
    app->populate_child_inner_heights(scrollable_list, user_data);
}

static bool did_scrollable_list_contents_change(Application *app, layout::Scrollable_List *scrollable_list, void *user_data) {
    return app->did_filenames_change(scrollable_list, user_data);
}

static void *get_scrollable_list_user_data(Application *app, layout::Scrollable_List *scrollable_list, void *user_data, size_t index) {
    return app->define_user_data(scrollable_list, user_data, index);
}

namespace layout {

void forward_click_to_application(Application *app, void *user_data) {
    app->handle_click(user_data);
}

Row::Row(size_t id) : id{ id } {}

Column::Column(size_t id) : id{ id } {}

Checkbox::Checkbox(size_t id) : id{ id } {}

RectI32 Checkbox::get_rect() const {
    RectI32 rect = layout.rect();
    rect.left += layout.offset();
    rect.right -= layout.offset();
    int32_t height = rect.width();
    rect.top += (rect.height() - rect.width()) / 2;
    rect.bottom = rect.top + height;
    return rect;
}

Text::Text(size_t id) : id{ id } {}

Video::Video(size_t id, std::optional<NV12_Render_State> *render_state) : id{ id }, render_state{ render_state } {}

Button::Button(size_t id) : id{ id } {}

void Button::do_vertical_sizing(Manager &manager, const Layout &parent_layout) {
    std::ignore = parent_layout;

    if (layout.dirty_height() && !layout.dirty_width()) {
        layout.set_inner_height(manager.application->renderer.get_text_height(FONT_NAME, text, FONT_FORMAT.point_size, layout.width()));
    }
}

void Button::do_horizontal_sizing(Manager &manager, const Layout &parent_layout) {
    std::ignore = parent_layout;

    if (layout.dirty_width()) {
        layout.set_inner_width(manager.application->renderer.get_text_width(FONT_NAME, text, FONT_FORMAT.point_size));
    }
}

void Text::do_vertical_sizing(Manager &manager, const Layout &parent_layout) {
    std::ignore = parent_layout;

    if (layout.dirty_height() && !layout.dirty_width()) {
        layout.set_inner_height(manager.application->renderer.get_text_height(FONT_NAME, text, FONT_FORMAT.point_size, layout.width()));
    }
}

void Video::do_horizontal_sizing(Manager &manager, const Layout &parent_layout) {
    std::ignore = manager;
    std::ignore = parent_layout;

    if (layout.dirty_width() && !layout.dirty_height()) {
        if (*render_state) {
            layout.set_inner_width((*render_state)->get_width(layout.height()));
        } else {
            layout.set_inner_width(0);
        }
    }
}

template <typename T, typename... Ts>
static Reference add_child(Application &app, Reference parent, Ts &&...args) {
    return app.layout_manager.add_child<T>(parent, std::forward<Ts>(args)...);
}

template <typename T>
static T &get(Application &app, Reference reference) {
    return app.layout_manager.get<T>(reference);
}

References create_main_row(Application &app) {
    References references;
    references.main_row = app.layout_manager.create_element<Row>();
    {
        Row &main_row = get<Row>(app, references.main_row);
        main_row.layout.margin = OUTER_MARGIN;
        main_row.layout.sizing.horizontal = Grow{};
        main_row.layout.sizing.vertical = Grow{};
    }

    {
        Reference left_column_ref = add_child<Column>(app, references.main_row);
        Column &left_column = get<Column>(app, left_column_ref);
        left_column.layout.sizing.horizontal = Grow{};
        left_column.layout.sizing.vertical = Grow{};

        {
            Reference checkbox_and_label_row_ref = add_child<Row>(app, left_column_ref);
            Reference checkbox_ref = add_child<Checkbox>(app, checkbox_and_label_row_ref);
            Reference checkbox_label_ref = add_child<Text>(app, checkbox_and_label_row_ref);
            Row &checkbox_and_label_row = get<Row>(app, checkbox_and_label_row_ref);
            Checkbox &checkbox = get<Checkbox>(app, checkbox_ref);
            Text &label = get<Text>(app, checkbox_label_ref);
            checkbox_and_label_row.layout.sizing.vertical = Fit{};
            checkbox_and_label_row.layout.sizing.horizontal = Grow{};
            checkbox.layout.sizing.horizontal = Fixed{ LINE_HEIGHT };
            checkbox.layout.sizing.vertical = Grow{};
            checkbox.layout.padding = TEXT_PAD;
            checkbox.on_click = [](Application *app, void *) {
                app->actual_application.connect_automatically = !app->actual_application.connect_automatically;
                app->wrapper->connection_manager.events.push(Connection_Settings_Changed{ app->actual_application.connect_automatically });
            },
            checkbox.checked = app.actual_application.connect_automatically;
            label.layout.sizing.horizontal = Grow{};
            label.layout.sizing.vertical = Special{};
            label.layout.padding = TEXT_PAD;
            label.text = "Connect automatically";
        }

        {
            references.path = add_child<Row>(app, left_column_ref);
            Row &path = get<Row>(app, references.path);
            path.layout.sizing.horizontal = Grow{};
            path.layout.sizing.vertical = Fit{};
        }

        {
            references.file_list = add_child<Scrollable_List>(app, left_column_ref);
            Scrollable_List &file_list = get<Scrollable_List>(app, references.file_list);
            file_list.layout.sizing.horizontal = Grow{};
            file_list.layout.sizing.vertical = Grow{};
            file_list.get_string_view = get_filename_from_application;
            file_list.populate_child_inner_heights = populate_child_inner_heights_from_application;
            file_list.did_contents_change = did_scrollable_list_contents_change;
            file_list.define_user_data = get_scrollable_list_user_data;
        }
    }

    {
        Reference video_ref = add_child<Video>(app, references.main_row, &app.decoder.render_state);
        Video &video = get<Video>(app, video_ref);
        video.layout.sizing.horizontal = Special{};
        video.layout.sizing.vertical = Grow{};
    }

    return references;
}

}