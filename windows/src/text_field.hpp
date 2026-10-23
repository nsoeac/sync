#pragma once

#include "font/font.hpp"

#include "renderer/renderer.hpp"

struct Glyph_Descriptor {
    otf::Glyph_Layout layout;
    std::optional<Texture_Reference> texture;
    Glyph_Descriptor(otf::Glyph_Layout layout, std::optional<Texture_Reference> texture);
};

struct Glyph_Manager {
    otf::Map<uint32_t, uint32_t> code_point_to_glyph_index;
    otf::Map<uint32_t, Glyph_Descriptor> glyph_index_to_glyph_descriptor;
    Renderer *renderer;
    Glyph_Manager(Renderer *renderer);
    static otf::Glyph get_glyph(otf::Font_Resource &resource, uint32_t point_size, uint32_t dpi, uint32_t code_point, uint32_t glyph_index);
    Glyph_Descriptor &glyph_descriptor(uint32_t code_point);
    void rasterise(otf::Font_Resource &font_resource, uint32_t code_point);
    void rasterise(otf::Font_Resource &font_resource, const std::vector<uint32_t> &code_points);
    void render(Vec2I32 &cursor, uint32_t code_point, Vec4F colour);
    void render(struct Layout &layout, struct Text &text, Vec4F colour);
};

enum class Text_Alignment {
    Left,
    Centre,
    Right,
};

enum class Paragraph_Alignment {
    Top,
    Middle,
    Bottom,
};

struct Layout {
    std::vector<RectI32> rects;
    RectI32 cursor_rect;

    Layout(std::vector<RectI32> &&rects, RectI32 cursor_rect) : rects(std::move(rects)), cursor_rect(cursor_rect) {}
};

struct Text {
    static constexpr int32_t CURSOR_WIDTH = 2;

    std::vector<uint32_t> code_points;
    size_t cursor_code_point_index = 0;

    Text_Alignment text_alignment;
    Paragraph_Alignment paragraph_alignment;

    Text(Text_Alignment text_alignment = Text_Alignment::Left, Paragraph_Alignment paragraph_alignment = Paragraph_Alignment::Top) : text_alignment(text_alignment), paragraph_alignment(paragraph_alignment) {}

    void add_character(uint32_t code_point) {
        auto it = std::next(code_points.begin(), cursor_code_point_index);
        code_points.insert(it, code_point); // TODO: Handle backspaces.
    }

    Layout create_layout(otf::Format &format, Glyph_Manager &glyph_manager, RectI32 container) {
        auto do_horizontal_layout = [this, &container](std::span<RectI32> rects, int32_t width) {
            int32_t offset = 0;
            switch (text_alignment) {
            case Text_Alignment::Left:
                break;
            case Text_Alignment::Centre:
                offset = (container.width() - width) / 2;
                break;
            case Text_Alignment::Right:
                offset = container.width() - width;
                break;
            }

            if (offset == 0) {
                return;
            }

            std::ranges::for_each(rects, [offset](RectI32 &rect) { rect = translate(rect, offset, 0); });
        };

        std::vector<RectI32> rects;
        RectI32 cursor_rect{};
        rects.reserve(code_points.size());

        // Get the rects on the lines.

        Vec2I32 cursor{ container.left, container.top };
        size_t line_start_index = 0;
        for (size_t i = 0; i < code_points.size(); i++) {
            if (i == cursor_code_point_index) {
                cursor_rect = { cursor.x, cursor.y, cursor.x + CURSOR_WIDTH, static_cast<int32_t>(cursor.y + format.line_height) };
            }

            uint32_t code_point = code_points[i];
            Glyph_Descriptor &glyph = glyph_manager.glyph_descriptor(code_point);

            int32_t new_x = cursor.x + glyph.layout.advance;
            if (new_x > container.right) {
                int32_t line_width = cursor.x - container.left;
                std::span<RectI32> line_rects{ rects.begin() + line_start_index, rects.begin() + i };
                do_horizontal_layout(line_rects, line_width);
                line_start_index = i;

                cursor = { container.left, static_cast<int32_t>(container.top + format.line_height) };
                new_x = cursor.x + glyph.layout.advance;
            }

            if (glyph.layout.drawable()) {
                int32_t left = cursor.x + glyph.layout.horizontal_offset;
                int32_t top = cursor.y + glyph.layout.vertical_offset;
                RectI32 rect{ left, top, static_cast<int32_t>(left + glyph.layout.width), static_cast<int32_t>(top + glyph.layout.height) };
                rects.push_back(rect);
            } else {
                rects.emplace_back();
            }

            cursor.x = new_x;
        }

        // Do vertical layout.

        int32_t text_bottom = cursor.y + format.line_height;
        int32_t text_height = text_bottom - container.top;
        int32_t offset = 0;
        switch (paragraph_alignment) {
        case Paragraph_Alignment::Top:
            break;
        case Paragraph_Alignment::Middle: {
            // container_centre = (top + bottom) / 2
            // text_centre = (top + (top + text_height)) / 2
            // offset = container_centre - text_centre = (top + bottom) / 2 + (2 * top + text_height) / 2 = (3 * top + bottom + text_height) / 2
            offset = (container.top * 3 + container.bottom + text_height) / 2;
            break;
        }
        case Paragraph_Alignment::Bottom:
            offset = container.height() - text_height;
            break;
        }

        if (offset != 0) {
            std::ranges::for_each(rects, [&offset](RectI32 &rect) { rect = translate(rect, 0, offset); });
        }

        Layout layout{ std::move(rects), cursor_rect };
        return layout;
    }
};