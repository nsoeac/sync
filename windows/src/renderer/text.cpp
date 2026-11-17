#include "renderer.hpp"

#include "../application/text_field.hpp"

#include <common/encoding/encoding.hpp>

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

int32_t Renderer::get_horizontal_offset(int32_t line_width, Alignment alignment, RectI32 container) {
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

    return offset;
}

void Renderer::do_horizontal_layout(std::span<Glyph_Draw_Descriptor> gdds, int32_t line_width, Alignment alignment, RectI32 container) {
    int32_t offset = get_horizontal_offset(line_width, alignment, container);

    if (offset == 0) {
        return;
    }

    std::ranges::for_each(gdds, [offset](Glyph_Draw_Descriptor &gdd) { gdd.rect = translate(gdd.rect, offset, 0); });
}

int32_t Renderer::get_vertical_offset(size_t line_count, RectI32 container, const otf::Metrics &metrics, Alignment alignment) {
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

    return offset;
}

void Renderer::do_vertical_layout(std::span<Glyph_Draw_Descriptor> glyph_descriptors, size_t line_count, RectI32 container, const otf::Metrics &metrics, Alignment alignment) {
    int32_t offset = get_vertical_offset(line_count, container, metrics, alignment);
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

void Renderer::draw_text(std::string_view font_name, std::string_view text, uint32_t text_size, RectI32 container, Alignment alignment, Vec4F colour) {
    otf::Format format{ text_size, dpi };
    Font_State &font_state = get_font_state(font_name);
    Font_Format &font_format = get_font_format(font_state, format);

    std::vector<Glyph_Draw_Descriptor> gdds;
    const size_t code_point_count = utf::code_point_count(text);
    gdds.reserve(code_point_count);

    Vec2I32 cursor{ container.left, container.top };
    int32_t last_glyph_right = 0;
    size_t line_start_index = 0;
    size_t line_count = 1;
    size_t i = 0;
    for (std::string_view::iterator text_it = text.begin(); text_it != text.end(); ++i) {
        uint32_t code_point = utf::code_point(text, text_it);
        const Glyph_Descriptor &glyph = get_glyph_descriptor(font_state, font_format, code_point);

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

    assert(gdds.size() == code_point_count);

    do_vertical_layout(gdds, line_count, container, font_format.metrics, alignment);

    for (Glyph_Draw_Descriptor &gd : gdds) {
        if (gd.rect.height() != 0) {
            draw_texture(gd.texture_reference.srv_index, colour, gd.rect);
        }
    }
}

uint32_t Renderer::get_text_height(std::string_view font_name, std::string_view text, uint32_t text_size, uint32_t width) {
    otf::Format format{ text_size, dpi };
    Font_State &font_state = get_font_state(font_name);
    Font_Format &font_format = get_font_format(font_state, format);

    Vec2I32 cursor{ 0, 0 };
    size_t line_start_index = 0;
    size_t line_count = 1;
    size_t i = 0;
    for (std::string_view::iterator text_it = text.begin(); text_it != text.end(); ++i) {
        uint32_t code_point = utf::code_point(text, text_it);
        const Glyph_Descriptor &glyph = get_glyph_descriptor(font_state, font_format, code_point);

        int32_t glyph_right = cursor.x + glyph.rect.right;
        if ((glyph_right > static_cast<int32_t>(width)) && (i != line_start_index)) {
            line_count++;
            cursor.x = 0;
            cursor.y += font_format.metrics.line_height;
            line_start_index = i;
        }

        cursor.x += glyph.advance;
    }

    return static_cast<uint32_t>((line_count - 1) * font_format.metrics.line_height + font_format.metrics.ascender - font_format.metrics.descender + 1);
}

uint32_t Renderer::get_text_width(std::string_view font_name, std::string_view text, uint32_t text_size) {
    otf::Format format{ text_size, dpi };
    Font_State &font_state = get_font_state(font_name);
    Font_Format &font_format = get_font_format(font_state, format);

    uint32_t width = 0;
    for (std::string_view::iterator text_it = text.begin(); text_it != text.end();) {
        uint32_t code_point = utf::code_point(text, text_it);
        const Glyph_Descriptor &glyph = get_glyph_descriptor(font_state, font_format, code_point);
        width += glyph.advance;
    }

    return width;
}

void Renderer::draw_text_and_cursor(std::string_view font_name, std::span<const uint32_t> code_points, uint32_t text_size, RectI32 container, Alignment alignment, Vec4F colour, size_t text_cursor_character_index) {
    otf::Format format{ text_size, dpi };
    Font_State &font_state = get_font_state(font_name);
    Font_Format &font_format = get_font_format(font_state, format);

    std::vector<Glyph_Draw_Descriptor> gdds;
    const size_t code_point_count = code_points.size();
    gdds.reserve(code_point_count);

    assert(text_cursor_character_index <= code_point_count);

    Vec2I32 cursor{ container.left, container.top };
    bool get_next_line_width_for_cursor = false;
    int32_t line_width_for_cursor = 0;
    Vec2I32 cursor_cursor{};
    int32_t last_glyph_right = 0;
    size_t line_start_index = 0;
    size_t line_count = 1;
    for (size_t i = 0; i < code_points.size(); ++i) {
        if (i == text_cursor_character_index) {
            cursor_cursor = cursor;
            get_next_line_width_for_cursor = true;
        }

        uint32_t code_point = code_points[i];
        const Glyph_Descriptor &glyph = get_glyph_descriptor(font_state, font_format, code_point);

        int32_t glyph_right = cursor.x + glyph.rect.right;
        if ((glyph_right > container.right) && (i != line_start_index)) {
            int32_t line_width = last_glyph_right - container.left;

            if (get_next_line_width_for_cursor) {
                line_width_for_cursor = line_width;
                get_next_line_width_for_cursor = false;
            }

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

    if (text_cursor_character_index == code_point_count) {
        cursor_cursor = cursor;
    }

    assert(gdds.size() == code_point_count);

    do_vertical_layout(gdds, line_count, container, font_format.metrics, alignment);

    Vec2I32 cursor_position{
        cursor_cursor.x + get_horizontal_offset(line_width_for_cursor, alignment, container),
        cursor_cursor.y + get_vertical_offset(line_count, container, font_format.metrics, alignment)
    };
    RectI32 rect{ cursor_position.x, cursor_position.y, cursor_position.x + Text_Field::CURSOR_WIDTH, cursor_position.y + font_format.metrics.line_height };
    draw_rect(cast<float>(rect), colour);

    for (Glyph_Draw_Descriptor &gd : gdds) {
        if (gd.rect.height() != 0) {
            draw_texture(gd.texture_reference.srv_index, colour, gd.rect);
        }
    }
}