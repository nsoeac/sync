#include "application.hpp"

Glyph_Draw_Descriptor::Glyph_Draw_Descriptor(RectI32 rect, uint32_t srv_index) : rect{ rect }, srv_index{ srv_index } {}

Glyph_Descriptor::Glyph_Descriptor(otf::Glyph_Layout layout, uint32_t srv_index) : layout(layout), srv_index(srv_index) {}

Glyph_Descriptor::Glyph_Descriptor(otf::Glyph_Layout layout) : layout(layout), srv_index(UINT32_MAX) {}

Glyph_State::Glyph_State(otf::Metrics metrics) : metrics(metrics) {}

Font_State::Font_State(otf::Font &&font) : font(std::move(font)) {}

Font_Manager::Font_Manager(Renderer *renderer) : renderer(renderer) {}

Font_State &Font_Manager::get_font_state(std::string_view font_filename) {
    auto it = fonts.find(font_filename);
    if (it == fonts.end()) {
        auto file = otf::parse_system_font(font_filename);
        if (std::holds_alternative<otf::Font>(file)) {
            otf::Font &font = std::get<otf::Font>(file);
            it = fonts.insert({ std::string(font_filename), Font_State{ std::move(font) } }).first;
        } else {
            throw std::runtime_error("Not an individual font");
        }
    }

    return (*it).second;
}

void Font_Manager::draw_text_field(std::string_view font_filename, const otf::Format &format, Text_Field &text, RectI32 container, Vec4F colour) {
    Font_State &state = get_font_state(font_filename);
    Glyph_State &glyph_state = get_glyph_state(state, format);
    Text_Draw_State ds{ state, glyph_state, text.code_points, container, text.alignment };

    RectI32 text_field_cursor_rect{};

    for (size_t i = 0; i < text.code_points.size(); i++) {
        if (i == text.cursor_code_point_index) {
            text_field_cursor_rect = { ds.cursor.x, ds.cursor.y, ds.cursor.x + Text_Field::CURSOR_WIDTH, static_cast<int32_t>(ds.cursor.y + glyph_state.metrics.line_height) };
        }

        ds.process_glyph(*this, i);
    }

    if (text.cursor_code_point_index == text.code_points.size()) {
        text_field_cursor_rect = { ds.cursor.x, ds.cursor.y, ds.cursor.x + Text_Field::CURSOR_WIDTH, static_cast<int32_t>(ds.cursor.y + glyph_state.metrics.line_height) };
    }

    ds.do_vertical_layout();

    for (Glyph_Draw_Descriptor &gdd : ds.glyph_descriptors) {
        renderer->draw_texture(gdd.srv_index, colour, gdd.rect);
    }

    renderer->draw_rect(cast<float>(text_field_cursor_rect), { 1.0f, 0.0f, 0.0f, 1.0f });
}

void Font_Manager::draw_text_by_code_points(std::string_view font_filename, const otf::Format &format, std::span<const uint32_t> code_points, Alignment alignment, RectI32 container, Vec4F colour) {
    Font_State &state = get_font_state(font_filename);
    Glyph_State &glyph_state = get_glyph_state(state, format);
    Text_Draw_State ds{ state, glyph_state, code_points, container, alignment };

    for (size_t i = 0; i < code_points.size(); i++) {
        ds.process_glyph(*this, i);
    }

    ds.do_vertical_layout();

    for (Glyph_Draw_Descriptor &gdd : ds.glyph_descriptors) {
        renderer->draw_texture(gdd.srv_index, colour, gdd.rect);
    }
}

void Font_Manager::draw_text(std::string_view font_filename, const otf::Format &format, std::string_view text, Alignment alignment, RectI32 container, Vec4F colour) {
    std::vector<uint32_t> code_points = utf::code_points(text);
    draw_text_by_code_points(font_filename, format, code_points, alignment, container, colour);
}

Glyph_Descriptor &Font_Manager::get_glyph_descriptor(uint32_t code_point, Font_State &state, Glyph_State &glyph_state) {
    auto glyph_index_it = state.code_point_to_glyph_index.find(code_point);
    if (glyph_index_it != state.code_point_to_glyph_index.end()) {
        uint32_t glyph_index = (*glyph_index_it).second;
        Glyph_Descriptor &descriptor = glyph_state.glyph_index_to_glyph_descriptor[glyph_index];
        return descriptor;
    } else {
        uint32_t glyph_index = state.font.get_glyph_index(code_point);
        state.code_point_to_glyph_index[code_point] = glyph_index;
        auto glyph_descriptor_it = glyph_state.glyph_index_to_glyph_descriptor.find(glyph_index);
        if (glyph_descriptor_it != glyph_state.glyph_index_to_glyph_descriptor.end()) {
            return glyph_descriptor_it.value();
        } else {
            if (!otf::is_whitespace(code_point)) {
                otf::Glyph glyph = otf::rasterise_glyph(state.font, glyph_state.metrics, glyph_index);
                Texture_Reference reference = renderer->upload_bitmap(std::move(glyph.bitmap), glyph.width, glyph.height);
                otf::Glyph_Layout layout = static_cast<otf::Glyph_Layout>(glyph);
                Glyph_Descriptor &descriptor = glyph_state.glyph_index_to_glyph_descriptor[glyph_index] = Glyph_Descriptor{ layout, reference.srv_index };
                return descriptor;
            } else {
                otf::Glyph glyph = otf::get_whitespace_glyph(state.font, glyph_state.metrics, glyph_index);
                otf::Glyph_Layout layout = static_cast<otf::Glyph_Layout>(glyph);
                Glyph_Descriptor &descriptor = glyph_state.glyph_index_to_glyph_descriptor[glyph_index] = Glyph_Descriptor{ layout };
                return descriptor;
            }
        }
    }
}

Glyph_State &Font_Manager::get_glyph_state(Font_State &font_state, const otf::Format &format) {
    std::map<otf::Format, Glyph_State>::iterator glyph_state_it = font_state.format_to_glyph_state.find(format);
    if (glyph_state_it == font_state.format_to_glyph_state.end()) {
        otf::Metrics metrics = otf::create_metrics(font_state.font, format);
        auto pair = std::make_pair(format, Glyph_State{ metrics });
        std::pair<std::map<otf::Format, Glyph_State>::iterator, bool> returned_pair = font_state.format_to_glyph_state.insert(pair);
        glyph_state_it = returned_pair.first;
    }
    return (*glyph_state_it).second;
}

Text_Draw_State::Text_Draw_State(Font_State &font_state, Glyph_State &glyph_state, std::span<const uint32_t> code_points, const RectI32 &container, const Alignment &alignment) : state(font_state), glyph_state(glyph_state), code_points(code_points), cursor{ container.left, container.top }, container(container), alignment(alignment) {
    glyph_descriptors.reserve(std::ranges::count_if(code_points, [](uint32_t code_point) { return !otf::is_whitespace(code_point); }));
}

void Text_Draw_State::do_vertical_layout() {
    int32_t cursor_y_to_baseline = cursor.y + static_cast<int32_t>(glyph_state.metrics.ascender + (line_count - 1) * glyph_state.metrics.line_height);
    int32_t text_height = cursor_y_to_baseline - container.top;
    int32_t offset = 0;
    switch (alignment.paragraph) {
    case Paragraph_Alignment::Top:
        break;
    case Paragraph_Alignment::Middle: {
        // container_centre = (top + bottom) / 2
        // text_centre = (top + (top + text_height)) / 2
        // offset = container_centre - text_centre = (top + bottom) / 2 - (2 * top + text_height) / 2 = (bottom - top - text_height) / 2
        offset = (container.bottom - container.top - text_height) / 2;
        break;
    }
    case Paragraph_Alignment::Bottom:
        offset = container.height() - text_height;
        break;
    }

    if (offset != 0) {
        std::ranges::for_each(glyph_descriptors, [&offset](Glyph_Draw_Descriptor &gdd) { gdd.rect = translate(gdd.rect, 0, offset); });
    }
}

void Text_Draw_State::do_horizontal_layout(int32_t line_width, std::span<Glyph_Draw_Descriptor> gdds) {
    int32_t offset = 0;
    switch (alignment.text) {
    case Text_Alignment::Left:
        break;
    case Text_Alignment::Centre:
        offset = (container.width() - line_width) / 2;
        break;
    case Text_Alignment::Right:
        offset = container.width() - line_width;
        break;
    }

    if (offset == 0) {
        return;
    }

    std::ranges::for_each(gdds, [offset](Glyph_Draw_Descriptor &gdd) { gdd.rect = translate(gdd.rect, offset, 0); });
}

void Text_Draw_State::process_glyph(Font_Manager &fm, size_t i) {
    Glyph_Descriptor &glyph = fm.get_glyph_descriptor(code_points[i], state, glyph_state);

    int32_t new_x = cursor.x + glyph.layout.advance;
    if (new_x > container.right) {
        int32_t line_width = cursor.x - container.left;
        std::span<Glyph_Draw_Descriptor> line_glyph_descriptors{ glyph_descriptors.begin() + line_start_index, glyph_descriptors.begin() + i };
        do_horizontal_layout(line_width, line_glyph_descriptors);
        line_start_index = i;

        cursor = { container.left, static_cast<int32_t>(cursor.y + glyph_state.metrics.line_height) };
        ++line_count;
        new_x = cursor.x + glyph.layout.advance;
    }

    if (glyph.layout.drawable()) {
        int32_t left = cursor.x + glyph.layout.horizontal_offset;
        int32_t top = cursor.y + glyph.layout.vertical_offset;
        glyph_descriptors.push_back({ RectI32{ left, top, static_cast<int32_t>(left + glyph.layout.width), static_cast<int32_t>(top + glyph.layout.height) }, glyph.srv_index });
    }

    cursor.x = new_x;
}