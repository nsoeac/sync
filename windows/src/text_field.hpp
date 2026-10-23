#pragma once

#include "font/font.hpp"

#include "renderer/renderer.hpp"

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

struct Alignment {
    Text_Alignment text;
    Paragraph_Alignment paragraph;
    Alignment(Text_Alignment text, Paragraph_Alignment paragraph) : text(text), paragraph(paragraph) {}
};

struct Text_Field {
    static constexpr int32_t CURSOR_WIDTH = 2;

    std::vector<uint32_t> code_points;
    size_t cursor_code_point_index = 0;

    Text_Alignment text_alignment;
    Paragraph_Alignment paragraph_alignment;

    Text_Field(Text_Alignment text_alignment = Text_Alignment::Left, Paragraph_Alignment paragraph_alignment = Paragraph_Alignment::Top) : text_alignment(text_alignment), paragraph_alignment(paragraph_alignment) {}

    void add_character(uint32_t code_point) {
        auto it = std::next(code_points.begin(), cursor_code_point_index);
        code_points.insert(it, code_point); // TODO: Handle backspaces.
    }
};