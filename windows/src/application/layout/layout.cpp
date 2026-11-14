#include "layout.hpp"

#include "../application.hpp"

namespace layout {

Row::Row(size_t index) : index{ index } {}

Column::Column(size_t index) : index{ index } {}

Checkbox::Checkbox(size_t index) : index{ index } {}

RectI32 Checkbox::get_rect() const {
    RectI32 rect = layout.rect();
    rect.left += layout.offset();
    rect.right -= layout.offset();
    int32_t height = rect.width();
    rect.top += (rect.height() - rect.width()) / 2;
    rect.bottom = rect.top + height;
    return rect;
}

Text::Text(size_t index) : index{ index } {}

Video::Video(size_t index, std::optional<NV12_Render_State> *render_state) : index{ index }, render_state{ render_state } {}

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

Element_Reference create_main_row(Application &application) {
    auto main_row_ref = application.layout_manager.create_element<Row>();
    {
        Row &main_row = application.layout_manager.get<Row>(main_row_ref);
        main_row.layout.margin = OUTER_MARGIN;
        main_row.layout.sizing.horizontal = Grow{};
        main_row.layout.sizing.vertical = Grow{};
    }

    auto left_column_ref = application.layout_manager.add_child<Column>(main_row_ref);
    {
        Column &left_column = application.layout_manager.get<Column>(left_column_ref);
        left_column.layout.sizing.horizontal = Grow{};
        left_column.layout.sizing.vertical = Grow{};
    }

    {
        {
            auto checkbox_and_label_row_ref = application.layout_manager.add_child<Row>(left_column_ref);
            auto checkbox_ref = application.layout_manager.add_child<Checkbox>(checkbox_and_label_row_ref);
            auto checkbox_label_ref = application.layout_manager.add_child<Text>(checkbox_and_label_row_ref);
            Row &checkbox_and_label_row = application.layout_manager.get<Row>(checkbox_and_label_row_ref);
            Checkbox &checkbox = application.layout_manager.get<Checkbox>(checkbox_ref);
            Text &label = application.layout_manager.get<Text>(checkbox_label_ref);
            checkbox_and_label_row.layout.sizing.vertical = Fit{};
            checkbox_and_label_row.layout.sizing.horizontal = Grow{};
            checkbox.layout.sizing.horizontal = Fixed{ LINE_HEIGHT };
            checkbox.layout.sizing.vertical = Grow{};
            checkbox.layout.padding = TEXT_PAD;
            checkbox.on_click = [](Application *application, void *) {
                application->actual_application.connect_automatically = !application->actual_application.connect_automatically;
                application->wrapper->connection_manager.events.push(Connection_Settings_Changed{ application->actual_application.connect_automatically });
            },
            checkbox.checked = application.actual_application.connect_automatically;
            label.layout.sizing.horizontal = Grow{};
            label.layout.sizing.vertical = Special{};
            label.layout.padding = TEXT_PAD;
            label.text = "Connect automatically";
        }

        // Row &path = application.layout_manager.add_child<Row>(left_column);
        // Column &files = application.layout_manager.add_child<Column>(left_column);
    }

    auto video_ref = application.layout_manager.add_child<Video>(main_row_ref, &application.decoder.render_state);
    {
        Video &video = application.layout_manager.get<Video>(video_ref);
        video.layout.sizing.horizontal = Special{};
        video.layout.sizing.vertical = Grow{};
    }

    return main_row_ref;
}

}