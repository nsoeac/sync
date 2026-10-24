#pragma once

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

struct Text_Field {
    static constexpr int32_t CURSOR_WIDTH = 2;
    std::vector<uint32_t> code_points;
    size_t cursor_code_point_index = 0;
    Text_Alignment text_alignment;
    Paragraph_Alignment paragraph_alignment;
    Text_Field(Text_Alignment text_alignment = Text_Alignment::Left, Paragraph_Alignment paragraph_alignment = Paragraph_Alignment::Top);
    void add_character(uint32_t code_point);
};