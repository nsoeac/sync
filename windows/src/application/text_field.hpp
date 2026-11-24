#pragma once

#include "../declaration.hpp"

struct Text_Field {
    static constexpr int32_t CURSOR_WIDTH = 2;
    std::vector<uint32_t> code_points;
    size_t cursor_code_point_index = 0;
    Alignment alignment;
    Text_Field(Alignment alignment = Alignment{});
    void add_character(uint32_t code_point);
};