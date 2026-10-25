#include "text_field.hpp"

Alignment::Alignment(Text_Alignment text, Paragraph_Alignment paragraph) : text(text), paragraph(paragraph) {}

Text_Field::Text_Field(Alignment alignment) : alignment(alignment) {}

void Text_Field::add_character(uint32_t code_point) {
    auto it = std::next(code_points.begin(), cursor_code_point_index);
    if (it == code_points.end()) {
        ++cursor_code_point_index;
    }
    code_points.insert(it, code_point); // TODO: Handle backspaces.
}