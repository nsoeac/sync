#include "renderer.hpp"

void Renderer::draw_text(std::string_view font_name, std::string_view text, uint32_t text_size, RectI32 container, Alignment alignment, Vec4F colour) {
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

    auto get_glyph_descriptor = [this, &get_glyph_id](Font_State &font_state, Font_Format &font_format, uint32_t code_point) -> const Glyph_Descriptor & {
        uint32_t glyph_id = get_glyph_id(font_state, code_point);

        if (font_format.glyph_descriptors.contains(glyph_id)) {
            return static_cast<Glyph_Descriptor &>(font_format.glyph_descriptors[glyph_id]);
        } else if (otf::is_whitespace(code_point)) {
            otf::Glyph_Layout layout = otf::get_whitespace_glyph_layout(font_state.font, font_format.metrics, glyph_id);
            return (font_format.glyph_descriptors[glyph_id] = Glyph_Descriptor{ layout });
        } else {
            otf::Glyph glyph = otf::rasterise_glyph(font_state.font, font_format.metrics, glyph_id);
            return (font_format.glyph_descriptors[glyph_id] = Glyph_Descriptor{ static_cast<otf::Glyph_Layout>(glyph), upload_bitmap(std::move(glyph.bitmap), glyph.width, glyph.height) });
        }
    };

    otf::Format format{ text_size, dpi };
    std::vector<uint32_t> code_points = utf::code_points(text);
    Font_State &font_state = get_font_state(font_name);
    Font_Format &font_format = get_font_format(font_state, format);
    auto bound_get_glyph_descriptor = [&](uint32_t code_point) {
        return get_glyph_descriptor(font_state, font_format, code_point);
    };
    std::vector<Glyph_Descriptor> glyph_descriptors = code_points
        | std::views::transform(bound_get_glyph_descriptor)
        | std::ranges::to<std::vector>();
}