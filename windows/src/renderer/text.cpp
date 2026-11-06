#include "renderer.hpp"

Renderer::Draw_Text_State Renderer::get_draw_text_state(std::string_view font_name, std::string_view text, uint32_t text_size) {
    auto get_font_state = [this](const std::string_view &font_name) -> Font_State & {
        if (text_state.fonts.contains(font_name)) {
            return static_cast<Font_State &>(text_state.fonts[font_name]);
        } else {
            return (text_state.fonts[font_name] = std::get<otf::Font>(otf::parse_system_font(font_name)));
        }
    };

    auto get_font_format = [this](Font_State &font_state, const otf::Format &format) -> Font_Format & {
        if (font_state.formats.contains(format)) {
            return static_cast<Font_Format &>(font_state.formats[format]);
        } else {
            return (font_state.formats[format] = Font_Format{ otf::create_metrics(font_state.font, format) });
        }
    };

    auto get_glyph_id = [this](Font_State &font_state, uint32_t code_point) -> uint32_t {
        if (font_state.glyph_indices.contains(code_point)) {
            return font_state.glyph_indices[code_point];
        } else {
            return (font_state.glyph_indices[code_point] = font_state.font.get_glyph_index(code_point));
        }
    };

    auto get_glyph_rect = [&](otf::Glyph_Layout &layout) -> RectI32 {
        RectI32 rect{ layout.horizontal_offset, layout.vertical_offset, layout.horizontal_offset + layout.width, layout.vertical_offset + layout.height };
        return rect;
    };

    auto get_glyph_descriptor = [&](Font_State &font_state, Font_Format &font_format, uint32_t code_point) -> const Glyph_Descriptor & {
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
    };

    otf::Format format{ text_size, dpi };
    std::vector<uint32_t> code_points = utf::code_points(text);
    Font_State &font_state = get_font_state(font_name);
    Font_Format &font_format = get_font_format(font_state, format);
    int32_t left = 0;
    auto get_glyph_draw_descriptor = [&](uint32_t code_point) {
        const Glyph_Descriptor &gd = get_glyph_descriptor(font_state, font_format, code_point);
        Glyph_Draw_Descriptor gdd{ translate(gd.rect, left, 0), gd.texture_reference };
        left += gd.advance;
        return gdd;
    };
    std::vector<Glyph_Draw_Descriptor> glyph_draw_descriptors = code_points
        | std::views::transform(get_glyph_draw_descriptor)
        | std::ranges::to<std::vector>();

    return Draw_Text_State{ font_state, font_format, std::move(glyph_draw_descriptors) };
}

void Renderer::draw_text(std::string_view font_name, std::string_view text, uint32_t text_size, RectI32 container, Alignment alignment, Vec4F colour) {
    Draw_Text_State state = get_draw_text_state(font_name, text, text_size);

    auto do_horizontal_layout = [](Draw_Text_State &state, Glyph_Draw_Descriptor &glyph, size_t start_index, size_t end_index, int32_t start_offset, Alignment alignment, RectI32 container, size_t line_count) {
        int32_t line_width = glyph.rect.right - start_offset;
        std::span<Glyph_Draw_Descriptor> glyph_descriptors{
            state.glyph_descriptors.begin() + start_index,
            state.glyph_descriptors.begin() + end_index
        };

        int32_t offset = -start_offset + container.left;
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

        std::ranges::for_each(glyph_descriptors, [&](Glyph_Draw_Descriptor &gd) {
            gd.rect = translate(gd.rect, offset, static_cast<int32_t>(line_count * state.font_format.metrics.line_height));
        });
    };

    auto do_vertical_layout = [](size_t line_count, RectI32 container, const otf::Metrics &metrics, Alignment alignment, std::span<Glyph_Draw_Descriptor> glyph_descriptors) {
        int32_t text_height = static_cast<int32_t>(metrics.ascender + metrics.line_height * (line_count - 1));
        int32_t offset = container.top;
        switch (alignment.paragraph) {
        case Paragraph_Alignment::Top:
            break;
        case Paragraph_Alignment::Middle: {
            offset += (container.bottom - container.top - text_height) / 2;
            break;
        }
        case Paragraph_Alignment::Bottom:
            offset += container.height() - text_height;
            break;
        }

        std::ranges::for_each(glyph_descriptors, [&offset](Glyph_Draw_Descriptor &gd) {
            gd.rect = translate(gd.rect, 0, offset);
        });
    };

    size_t line_start_index = 0;
    int32_t line_start_offset = 0;
    int32_t line_end_offset = line_start_offset + container.width();
    size_t line_count = 0;
    for (size_t i = 0; i < state.glyph_descriptors.size(); i++) {
        Glyph_Draw_Descriptor &glyph = state.glyph_descriptors[i];

        if (i == line_start_index) {
            line_start_offset = glyph.rect.left;
            line_end_offset = line_start_offset + container.width();
        }

        if ((glyph.rect.right > line_end_offset) && (i != line_start_index)) {
            do_horizontal_layout(state, glyph, line_start_index, i, line_start_offset, alignment, container, line_count);
            ++line_count;
        } else if (i == (state.glyph_descriptors.size() - 1)) {
            do_horizontal_layout(state, glyph, line_start_index, i + 1, line_start_offset, alignment, container, line_count);
        }
    }

    do_vertical_layout(line_count, container, state.font_format.metrics, alignment, state.glyph_descriptors);

    for (Glyph_Draw_Descriptor &gd : state.glyph_descriptors) {
        if (gd.rect.height() != 0) {
            draw_text(gd.texture_reference.srv_index, colour, gd.rect);
        }
    }
}