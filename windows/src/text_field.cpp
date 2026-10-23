#include "text_field.hpp"

Glyph_Manager::Glyph_Manager(Renderer *renderer) : renderer(renderer) {}

otf::Glyph Glyph_Manager::get_glyph(otf::Font_Resource &resource, uint32_t point_size, uint32_t dpi, uint32_t code_point, uint32_t glyph_index) {
    if (!otf::is_whitespace(code_point)) {
        return otf::rasterise_glyph(resource, point_size, dpi, glyph_index);
    } else {
        return otf::get_whitespace_glyph(resource, point_size, dpi, glyph_index);
    }
}

Glyph_Descriptor &Glyph_Manager::glyph_descriptor(uint32_t code_point) {
    uint32_t glyph_index = code_point_to_glyph_index[code_point];
    Glyph_Descriptor &glyph = glyph_index_to_glyph_descriptor[glyph_index];
    return glyph;
}

void Glyph_Manager::render(Vec2I32 &cursor, uint32_t code_point, Vec4F colour) {
    Glyph_Descriptor &glyph = glyph_descriptor(code_point);
    if (glyph.layout.drawable()) {
        int32_t left = cursor.x + glyph.layout.horizontal_offset;
        int32_t right = cursor.y + glyph.layout.vertical_offset;
        RectI32 rect{ left, right, static_cast<int32_t>(left + glyph.layout.width), static_cast<int32_t>(right + glyph.layout.height) };
        renderer->draw_text(&*glyph.texture, colour, rect);
    }
    cursor += Vec2I32{ static_cast<int32_t>(glyph.layout.advance), 0 };
}

void Glyph_Manager::render(struct Layout &layout, struct Text &text, Vec4F colour) {
    assert(layout.rects.size() == text.code_points.size());
    for (size_t i = 0; i < text.code_points.size(); i++) {
        uint32_t code_point = text.code_points[i];
        RectI32 rect = layout.rects[i];
        Glyph_Descriptor &glyph = glyph_descriptor(code_point);
        if (glyph.layout.drawable()) {
            renderer->draw_text(&*glyph.texture, colour, rect);
        }
    }
    renderer->draw_rect(layout.cursor_rect, colour);
}

void Glyph_Manager::rasterise(otf::Font_Resource &font_resource, uint32_t code_point) {
    if (!code_point_to_glyph_index.contains(code_point)) {
        uint32_t glyph_index = font_resource.font.get_glyph_index(code_point);
        code_point_to_glyph_index[code_point] = glyph_index;
        otf::Glyph glyph = get_glyph(font_resource, 10, 96, code_point, glyph_index);
        std::optional<Texture_Reference> texture_reference;
        if (glyph.drawable()) {
            texture_reference = renderer->upload_bitmap(std::move(glyph.bitmap), glyph.width, glyph.height);
        }
        glyph_index_to_glyph_descriptor[glyph_index] = Glyph_Descriptor{ glyph, texture_reference };
    }
}

void Glyph_Manager::rasterise(otf::Font_Resource &font_resource, const std::vector<uint32_t> &code_points) {
    for (uint32_t code_point : code_points) {
        rasterise(font_resource, code_point);
    }
}

Glyph_Descriptor::Glyph_Descriptor(otf::Glyph_Layout layout, std::optional<Texture_Reference> texture) : layout(layout), texture(texture) {}