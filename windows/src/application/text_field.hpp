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

struct Alignment {
    Text_Alignment text;
    Paragraph_Alignment paragraph;
    Alignment(Text_Alignment text = Text_Alignment::Left, Paragraph_Alignment paragraph = Paragraph_Alignment::Top);
};

struct Text_Field {
    static constexpr int32_t CURSOR_WIDTH = 2;
    std::vector<uint32_t> code_points;
    size_t cursor_code_point_index = 0;
    Alignment alignment;
    Text_Field(Alignment alignment = Alignment{});
    void add_character(uint32_t code_point);
};