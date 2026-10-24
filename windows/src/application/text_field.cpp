#include "text_field.hpp"

Text_Field::Text_Field(Text_Alignment text_alignment, Paragraph_Alignment paragraph_alignment) : text_alignment(text_alignment), paragraph_alignment(paragraph_alignment) {}

void Text_Field::add_character(uint32_t code_point) {
    auto it = std::next(code_points.begin(), cursor_code_point_index);
    if (it == code_points.end()) {
        ++cursor_code_point_index;
    }
    code_points.insert(it, code_point); // TODO: Handle backspaces.
}