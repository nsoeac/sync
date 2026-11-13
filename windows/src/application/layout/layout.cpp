#include "layout.hpp"

#include "../application.hpp"

namespace layout {

void do_default_layout(const Layout &parent_layout, Layout &layout) {
    if (layout.dirty_pos() && !layout.dirty_dims() && !parent_layout.dirty_pos()) {
        int32_t offset = static_cast<int32_t>(parent_layout.margin + parent_layout.padding);
        layout.set_pos(parent_layout.pos() + Vec2I32{ offset, offset });
    }
}

Row::Row(size_t index) : index{ index } {}

Column::Column(size_t index) : index{ index } {}

Checkbox::Checkbox(size_t index) : index{ index } {}

Text::Text(size_t index) : index{ index } {}

Video::Video(size_t index, std::optional<NV12_Render_State> *render_state) : index{ index }, render_state{ render_state } {}

void Row::do_layout(Manager &manager, const Layout &parent) {
    do_default_layout(parent, layout);

    assert(!layout.dirty_pos());

    int32_t offset = static_cast<int32_t>(layout.padding + layout.margin);
    Vec2I32 cursor = layout.pos() + Vec2I32{ offset, offset };
    manager.for_each_child(*this, [&](auto &element) { do_layout_for_child<Row>(manager, element, cursor); });
}

void Column::do_layout(Manager &manager, const Layout &parent) {
    do_default_layout(parent, layout);

    assert(!layout.dirty_pos());

    Vec2I32 cursor = layout.pos();
    manager.for_each_child(*this, [&](auto &element) { do_layout_for_child<Row>(manager, element, cursor); });
}

void Text::do_vertical_sizing(Manager &manager, const Layout &parent_layout) {
    std::ignore = parent_layout;

    if (layout.dirty_height()) {
        layout.set_height(manager.application->renderer.get_text_height(FONT_NAME, text, FONT_FORMAT.point_size, layout.width()));
    }
}

void Video::do_horizontal_sizing(Manager &manager, const Layout &parent_layout) {
    std::ignore = manager;
    std::ignore = parent_layout;

    if (!layout.dirty_height() && layout.dirty_width()) {
        if (*render_state) {
            layout.set_width((*render_state)->get_width(layout.height()));
        } else {
            layout.set_width(0);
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
            label.layout.sizing.horizontal = Grow{};
            label.layout.sizing.vertical = Special{};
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