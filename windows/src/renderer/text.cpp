#include "renderer.hpp"

static RectI32 get_glyph_rect(const otf::Glyph_Layout &layout) {
    RectI32 rect{ layout.horizontal_offset, layout.vertical_offset, layout.horizontal_offset + layout.width, layout.vertical_offset + layout.height };
    return rect;
};

#pragma region Static

Renderer::Font_Format &Renderer::get_font_format(Font_State &font_state, const otf::Format &format) {
    if (font_state.formats.contains(format)) {
        return static_cast<Font_Format &>(font_state.formats[format]);
    } else {
        return (font_state.formats[format] = Font_Format{ otf::create_metrics(font_state.font, format) });
    }
}

uint32_t Renderer::get_glyph_id(Font_State &font_state, uint32_t code_point) {
    if (font_state.glyph_indices.contains(code_point)) {
        return font_state.glyph_indices[code_point];
    } else {
        return (font_state.glyph_indices[code_point] = font_state.font.get_glyph_index(code_point));
    }
}

void Renderer::do_horizontal_layout(std::span<Glyph_Draw_Descriptor> gdds, int32_t line_width, Alignment alignment, RectI32 container) {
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

void Renderer::do_vertical_layout(std::span<Glyph_Draw_Descriptor> glyph_descriptors, size_t line_count, RectI32 container, const otf::Metrics &metrics, Alignment alignment) {
    int32_t text_height = static_cast<int32_t>((line_count - 1) * metrics.line_height + metrics.ascender);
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

    std::ranges::for_each(glyph_descriptors, [&offset](Glyph_Draw_Descriptor &gd) {
        gd.rect = translate(gd.rect, 0, offset);
    });
}

#pragma endregion

Renderer::Font_State &Renderer::get_font_state(std::string_view font_name) {
    if (text_state.fonts.contains(font_name)) {
        return static_cast<Font_State &>(text_state.fonts[font_name]);
    } else {
        return (text_state.fonts[font_name] = std::get<otf::Font>(otf::parse_system_font(font_name)));
    }
}

const Renderer::Glyph_Descriptor &Renderer::get_glyph_descriptor(Font_State &font_state, Font_Format &font_format, uint32_t code_point) {
    uint32_t glyph_id = get_glyph_id(font_state, code_point);

    if (font_format.glyph_descriptors.contains(glyph_id)) {
        return static_cast<Glyph_Descriptor &>(font_format.glyph_descriptors[glyph_id]);
    } else if (otf::is_whitespace(code_point)) {
        uint32_t advance = otf::get_whitespace_glyph_advance(font_state.font, font_format.metrics, glyph_id);
        return (font_format.glyph_descriptors[glyph_id] = Glyph_Descriptor{ advance });
    } else {
        otf::Glyph glyph = otf::rasterise_glyph(font_state.font, font_format.metrics, glyph_id);
        return (font_format.glyph_descriptors[glyph_id] = Glyph_Descriptor{ glyph.advance, get_glyph_rect(glyph), upload_bitmap(std::move(glyph.bitmap), glyph.width, glyph.height) });
    }
}

Renderer::Draw_Text_Loop_State::Draw_Text_Loop_State(std::string_view &text, RectI32 container, Alignment alignment, otf::Format format, Font_State &font_state, Font_Format &font_format) : text{ text }, container{ container }, alignment{ alignment }, format{ format }, font_state{ font_state }, font_format{ font_format }, code_point_count{ utf::code_point_count(text) }, cursor{ container.left, container.top }, last_glyph_right{ container.left }, text_it{ text.begin() } {
    gdds.reserve(code_point_count);
}

void Renderer::Draw_Text_Loop_State::do_draw_text_loop_iteration(Renderer *renderer, size_t i) {
    uint32_t code_point = utf::code_point(text, text_it);
    const Glyph_Descriptor &glyph = renderer->get_glyph_descriptor(font_state, font_format, code_point);

    int32_t glyph_right = cursor.x + glyph.rect.right;
    if ((glyph_right > container.right) && (i != line_start_index)) {
        int32_t line_width = last_glyph_right - container.left;
        std::span<Glyph_Draw_Descriptor> line_gdds{ std::next(gdds.begin(), line_start_index), std::next(gdds.begin(), i) };
        do_horizontal_layout(line_gdds, line_width, alignment, container);

        line_count++;
        cursor.x = container.left;
        cursor.y += font_format.metrics.line_height;
        last_glyph_right = cursor.x + glyph.rect.right;
        line_start_index = i;
    } else {
        last_glyph_right = glyph_right;
    }

    gdds.emplace_back(translate(glyph.rect, cursor.x, cursor.y), glyph.texture_reference);
    cursor.x += glyph.advance;
}

void Renderer::Draw_Text_Loop_State::do_draw_text_epilogue(Renderer *renderer, Vec4F colour) {
    assert(gdds.size() == code_point_count);

    do_vertical_layout(gdds, line_count, container, font_format.metrics, alignment);

    for (Glyph_Draw_Descriptor &gd : gdds) {
        if (gd.rect.height() != 0) {
            renderer->draw_texture(gd.texture_reference.srv_index, colour, gd.rect);
        }
    }
}

Renderer::Draw_Text_Loop_State Renderer::get_draw_text_loop_state(std::string_view font_name, std::string_view &text, uint32_t text_size, RectI32 container, Alignment alignment) {
    otf::Format format{ text_size, dpi };
    Font_State &font_state = get_font_state(font_name);
    Font_Format &font_format = get_font_format(font_state, format);
    return Draw_Text_Loop_State{ text, container, alignment, format, font_state, font_format };
}

void Renderer::draw_text(std::string_view font_name, std::string_view text, uint32_t text_size, RectI32 container, Alignment alignment, Vec4F colour) {
    Draw_Text_Loop_State state = get_draw_text_loop_state(font_name, text, text_size, container, alignment);
    for (size_t i = 0; state.text_it != text.end(); ++i) {
        state.do_draw_text_loop_iteration(this, i);
    }

    state.do_draw_text_epilogue(this, colour);
}