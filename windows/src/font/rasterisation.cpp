#include "font.hpp"

namespace otf {

namespace {

Vector_2D<Fixed_Point> scale_point(int16_t x, int16_t y, Fixed_Point scale_factor) {
    Vector_2D<Fixed_Point> point;
    point.x = scale_factor * x;
    point.y = scale_factor * y;
    return point;
}

Glyph_Rasterisation_State create_rasterisation_state(const Font &font, const Format &format, uint32_t glyph_index) {
    const Font::Glyf &glyph = font.glyf[glyph_index];
    Vector_2D<Fixed_Point> scaled_min = scale_point(glyph.xMin, glyph.yMin, format.scale_factor);
    Vector_2D<Fixed_Point> scaled_max = scale_point(glyph.xMax, glyph.yMax, format.scale_factor);
    Vector_2D<Fixed_Point> min = { fp::truncate_down(scaled_min.x), fp::truncate_down(scaled_min.y) };
    Vector_2D<Fixed_Point> max = { fp::truncate_up(scaled_max.x), fp::truncate_up(scaled_max.y) };
    uint32_t rows = static_cast<uint32_t>(fp::truncate(max.y) - fp::truncate(min.y));
    uint32_t columns = static_cast<uint32_t>(fp::truncate(max.x) - fp::truncate(min.x));
    return Glyph_Rasterisation_State{ glyph, format, min, max, rows, columns };
}

uint8_t get_shade_value(int32_t fill, int32_t coverage) {
    // The coverage goes up to 64 and the fill goes up to 4096. 4096 means full shading.
    int32_t provisional_shade_value = fill + coverage * 64;
    int32_t scaled_shade_value = (provisional_shade_value * 255 + 2048) / 4096;
    if (scaled_shade_value > UINT8_MAX) {
        scaled_shade_value = UINT8_MAX;
    } else if (scaled_shade_value < 0) {
        scaled_shade_value = 0;
    }
    uint8_t cell_shade_value = (uint8_t)scaled_shade_value;
    return cell_shade_value;
}

Fixed_Point bezier_length(Vector_2D<Fixed_Point> start, Vector_2D<Fixed_Point> control, Vector_2D<Fixed_Point> end) {
    Vector_2D<Fixed_Point> a = start - control;
    Vector_2D<Fixed_Point> b = control - end;
    Fixed_Point length = fp::absolute(a.x) + fp::absolute(a.y) + fp::absolute(b.x) + fp::absolute(b.y);
    return length;
}

Vector_2D<Fixed_Point> get_scaled_position(const Font::Glyf &glyph, uint16_t point_index, Fixed_Point scale_factor) {
    Vector_2D<Fixed_Point> point;
    Vector_2D<int16_t> unscaled = glyph.get_point_position(point_index);
    point.x = scale_factor * unscaled.x;
    point.y = scale_factor * unscaled.y;
    return point;
}

Vector_2D<Fixed_Point> truncate(const Vector_2D<Fixed_Point> &point) {
    Vector_2D<Fixed_Point> result;
    result.x = fp::truncate(point.x);
    result.y = fp::truncate(point.y);
    return result;
}

bool between(const Fixed_Point &fixed_point, const Fixed_Point &first, const Fixed_Point &second) {
    if (first <= second) {
        if ((fixed_point < first) || (fixed_point > second)) {
            return false;
        }
    } else {
        if ((fixed_point < second) || (fixed_point > first)) {
            return false;
        }
    }

    return true;
}

bool between(const Vector_2D<Fixed_Point> &point, const Vector_2D<Fixed_Point> &first, const Vector_2D<Fixed_Point> &second) {
    if (!between(point.x, first.x, second.x)) {
        return false;
    }

    if (!between(point.y, first.y, second.y)) {
        return false;
    }

    return true;
}

Vector_2D<Fixed_Point> point_between(const Vector_2D<Fixed_Point> &first, const Vector_2D<Fixed_Point> &second) {
    Vector_2D<Fixed_Point> result;
    result.x = (first.x + second.x) / 2;
    result.y = (first.y + second.y) / 2;
    return result;
}

uint16_t get_contour_point_index(uint16_t base, int16_t offset, uint16_t start, uint16_t end) {
    if (offset == 0) {
        throw std::logic_error("Expected non-zero offset");
    }
    int16_t requested = base + offset;
    if ((requested >= start) && (requested <= end)) {
        return requested;
    } else if (requested > end) {
        return requested - end - 1 + start;
    } else if (requested < start) {
        return end - (requested - start - 1);
    } else {
        throw std::runtime_error("Unexpected state");
    }
}

}

std::strong_ordering operator<=>(const Cell &first, const Cell &second) {
    if (first.row < second.row) {
        return std::strong_ordering::less;
    } else if (first.row > second.row) {
        return std::strong_ordering::greater;
    } else if (first.column < second.column) {
        return std::strong_ordering::less;
    } else if (first.column > second.column) {
        return std::strong_ordering::greater;
    } else if (first.coverage > second.coverage) {
        return std::strong_ordering::less;
    } else if (first.coverage < second.coverage) {
        return std::strong_ordering::greater;
    } else {
        return first.column <=> second.column;
    }
}

Cell::Cell(uint32_t row, uint32_t column, int32_t fill, int32_t coverage) : row(row), column(column), fill(fill), coverage(coverage) {
    if ((coverage < -64) || (coverage > 64)) {
        throw std::runtime_error("Coverage outside valid range");
    }
    if ((fill < -4096) || (fill > 4096)) {
        throw std::runtime_error("Fill outside valid range");
    }
}

Format::Format(uint32_t point_size, uint32_t dpi, Fixed_Point scale_factor, uint32_t line_height, int32_t ascender, int32_t descender) : point_size(point_size), dpi(dpi), scale_factor(scale_factor), line_height(line_height), ascender(ascender), descender(descender) {}

Glyph_Rasterisation_State::Glyph_Rasterisation_State(const Font::Glyf &glyph, const Format &format, Vector_2D<Fixed_Point> min, Vector_2D<Fixed_Point> max, uint32_t rows, uint32_t columns) : glyph(glyph), format(format), min(min), max(max), rows(rows), columns(columns) {}

uint32_t Glyph_Rasterisation_State::get_row_of_end_point(const Vector_2D<Fixed_Point> &point, bool dy_is_positive) const {
    if (point != truncate(point)) {
        throw std::runtime_error("Unexpected unrounded point");
    }

    uint32_t row = 0;
    Fixed_Point offset = point.y - min.y;
    if (dy_is_positive && (fp::fraction(offset) == 0)) {
        row = (int32_t)fp::truncate_down(offset) - 1; // Assuming a bottom left at (0, 0), an end point at (0, 64) would be in row 0, and an end point at (0, 0) would be in row -1.
    } else {
        row = (int32_t)fp::truncate_down(offset); // Assuming a bottom left at (0, 0), an end point at (0, 0) would be in row 0, and an end point at (0, 32) would be in row 0.
    }

    if (row >= rows) {
        throw std::runtime_error("Invalid row index");
    }

    return row;
}

uint32_t Glyph_Rasterisation_State::get_row_of_current_point(const Vector_2D<Fixed_Point> &point, const Vector_2D<Fixed_Point> &end_point, bool dy_is_positive) const {
    if (point != truncate(point)) {
        throw std::runtime_error("Unexpected unrounded point");
    }
    if (end_point != truncate(end_point)) {
        throw std::runtime_error("Unexpected unrounded end point");
    }

    uint32_t row = 0;
    if (point.y != end_point.y) {
        Fixed_Point offset = point.y - min.y;
        if (!dy_is_positive && (fp::fraction(offset) == 0)) {
            row = (int32_t)fp::truncate_down(offset) - 1;
        } else {
            row = (int32_t)fp::truncate_down(offset);
        }
    } else {
        row = get_row_of_end_point(end_point, dy_is_positive);
    }

    if (row >= rows) {
        throw std::runtime_error("Invalid row index");
    }

    return row;
}

uint32_t Glyph_Rasterisation_State::get_column_of_end_point(const Vector_2D<Fixed_Point> &point, bool dx_is_positive) const {
    if (point != truncate(point)) {
        throw std::runtime_error("Unexpected unrounded point");
    }

    uint32_t column = 0;
    Fixed_Point offset = point.x - min.x;
    if ((dx_is_positive || (offset > 0)) && (fp::fraction(offset) == 0)) {
        column = (int32_t)fp::truncate_down(offset) - 1;
    } else {
        column = (int32_t)fp::truncate_down(offset);
    }

    if (column >= columns) {
        throw std::runtime_error("Invalid column index");
    }

    return column;
}

uint32_t Glyph_Rasterisation_State::get_column_of_current_point(const Vector_2D<Fixed_Point> &point, const Vector_2D<Fixed_Point> &end_point, bool dx_is_positive) const {
    if (point != truncate(point)) {
        throw std::runtime_error("Unexpected unrounded point");
    }
    if (end_point != truncate(end_point)) {
        throw std::runtime_error("Unexpected unrounded end point");
    }

    uint32_t column = 0;
    if (point.x != end_point.x) {
        Fixed_Point offset = point.x - min.x;
        if (!dx_is_positive && (fp::fraction(offset) == 0)) {
            column = (int32_t)fp::truncate_down(offset) - 1;
        } else {
            column = (int32_t)fp::truncate_down(offset);
        }
    } else {
        column = get_column_of_end_point(end_point, dx_is_positive);
    }

    if (column >= columns) {
        throw std::runtime_error("Invalid column index");
    }

    return column;
}

Fixed_Point Glyph_Rasterisation_State::get_next_x(const Vector_2D<Fixed_Point> &point, const Vector_2D<Fixed_Point> &end_point, uint32_t current_column, uint32_t end_column, bool dx_is_positive) const {
    if (point != truncate(point)) {
        throw std::runtime_error("Unexpected unrounded point");
    }
    if (end_point != truncate(end_point)) {
        throw std::runtime_error("Unexpected unrounded end point");
    }

    Fixed_Point result = {};

    if (current_column == end_column) {
        result = end_point.x;
    } else if (dx_is_positive) {
        result = Fixed_Point{ fp::truncate_down(point.x) + 1 };
    } else if (fp::fraction(point.x) != 0) {
        result = Fixed_Point{ fp::truncate_down(point.x) };
    } else {
        result = Fixed_Point{ fp::truncate_down(point.x) - 1 };
    }

    return result;
}

Fixed_Point Glyph_Rasterisation_State::get_next_y(const Vector_2D<Fixed_Point> &point, const Vector_2D<Fixed_Point> &end_point, uint32_t current_row, uint32_t end_row, bool dy_is_positive) const {
    if (point != truncate(point)) {
        throw std::runtime_error("Unexpected unrounded point");
    }
    if (end_point != truncate(end_point)) {
        throw std::runtime_error("Unexpected unrounded end point");
    }

    Fixed_Point result = {};

    if (current_row == end_row) {
        result = end_point.y;
    } else if (dy_is_positive) {
        result = Fixed_Point(fp::truncate_down(point.y) + 1);
    } else if (fp::fraction(point.y) != 0) {
        result = Fixed_Point(fp::truncate_down(point.y));
    } else {
        result = Fixed_Point(fp::truncate_down(point.y) - 1);
    }

    return result;
}

void Glyph_Rasterisation_State::add_line(const Vector_2D<Fixed_Point> &start, const Vector_2D<Fixed_Point> &end) {
    Vector_2D<Fixed_Point> start_point = truncate(start);
    Vector_2D<Fixed_Point> end_point = truncate(end);
    int32_t expected_coverage = static_cast<int32_t>(fp::truncate((end_point - start_point).y * 64));
    int32_t actual_coverage = 0;
    Vector_2D<Fixed_Point> delta = end_point - start_point;

    if (delta.y.value == 0) {
        return;
    }

    bool dx_is_positive = delta.x.value > 0;
    bool dy_is_positive = delta.y.value >= 0;

    Vector_2D<Fixed_Point> current_point = start_point;
    uint32_t end_column = get_column_of_end_point(end_point, dx_is_positive);
    uint32_t end_row = get_row_of_end_point(end_point, dy_is_positive);

    int iteration_count = 0;
    do {
        iteration_count++;
        assert(current_point == truncate(current_point));

        uint32_t current_column = get_column_of_current_point(current_point, end_point, dx_is_positive);
        uint32_t current_row = get_row_of_current_point(current_point, end_point, dy_is_positive);
        Vector_2D<Fixed_Point> next_limits = Vector_2D<Fixed_Point>(get_next_x(current_point, end_point, current_column, end_column, dx_is_positive), get_next_y(current_point, end_point, current_row, end_row, dy_is_positive));
        assert(next_limits == truncate(next_limits));

        assert(between(current_point, start_point, end_point));
        if (!between(next_limits, start_point, end_point)) {
            assert(between(next_limits, start_point, end_point));
        }

        Vector_2D<Fixed_Point> current_delta = next_limits - start_point;
        assert(current_delta == truncate(current_delta));
        Fixed_Point distance_to_next_vertical_line = fp::absolute(current_delta.x * delta.y);
        Fixed_Point distance_to_next_horizontal_line = fp::absolute(delta.x * current_delta.y);
        bool intersects_horizontal_line = (distance_to_next_vertical_line >= distance_to_next_horizontal_line);
        bool intersects_vertical_line = current_delta.x != 0;
        Fixed_Point column_right = Fixed_Point(fp::truncate(min.x) + current_column + 1);
        Vector_2D<Fixed_Point> next_point;
        if (intersects_horizontal_line) {
            next_point = Vector_2D<Fixed_Point>(((delta.x * (next_limits.y - end_point.y)) + (end_point.x * delta.y)) / delta.y, next_limits.y);
        } else if (intersects_vertical_line) {
            next_point = Vector_2D<Fixed_Point>(next_limits.x, ((delta.y * (next_limits.x - end_point.x)) + (delta.x * end_point.y)) / delta.x);
        } else {
            next_point = Vector_2D<Fixed_Point>(current_point.x, next_limits.y);
        }

        next_point = truncate(next_point);
        assert((next_point.x - current_point.x) <= 1);
        assert((next_point.y - current_point.y) <= 1);
        assert((next_point.x - current_point.x) >= -1);
        assert((next_point.y - current_point.y) >= -1);
        Fixed_Point average_x = (current_point.x + next_point.x) / 2;
        Fixed_Point width = column_right - average_x;
        if (width < 0) {
            throw std::runtime_error("Unexpected negative width");
        }
        Fixed_Point coverage = next_point.y - current_point.y; // Anti-clockwise winding order.
        Fixed_Point fill = width * coverage;
        assert((fill == 0) || ((fill >= 0) == (coverage >= 0)));
        int32_t fill_integer = static_cast<int32_t>(fp::truncate(fill * (64 * 64)));
        int32_t coverage_integer = static_cast<int32_t>(fp::truncate(coverage * 64));
        if (current_column >= columns) {
            throw std::runtime_error("Column out of range");
        }
        if (current_row >= rows) {
            throw std::runtime_error("Row out of range");
        }

        if (coverage_integer != 0) {
            cells.emplace_back(current_row, current_column, fill_integer, coverage_integer);
        }
        actual_coverage += coverage_integer;
        current_point = next_point;
    } while (current_point != end_point);

    if (expected_coverage != actual_coverage) {
        throw std::runtime_error("Unexpected coverage");
    }
}

void Glyph_Rasterisation_State::add_bezier(const Vector_2D<Fixed_Point> &start, const Vector_2D<Fixed_Point> &control, const Vector_2D<Fixed_Point> &end) {
    Vector_2D<Fixed_Point> start_point = truncate(start);
    Vector_2D<Fixed_Point> control_point = truncate(control);
    Vector_2D<Fixed_Point> end_point = truncate(end);
    unsigned n = 1;
    Fixed_Point length = bezier_length(start_point, control_point, end_point);
    Fixed_Point limit = Fixed_Point{ 1 } / 4;
    while (length > limit) {
        n += 1;
        length = length / 2;
    }
    Fixed_Point h = Fixed_Point{ 1 } / n;
    Fixed_Point h_2 = h * h;
    Vector_2D<Fixed_Point> a = start_point - control_point * 2 + end_point;
    Vector_2D<Fixed_Point> b = control_point - start_point;
    Vector_2D<Fixed_Point> q = (b * h * 2) + (a * h_2);
    Vector_2D<Fixed_Point> r_ = a * h_2 * 2;
    Vector_2D<Fixed_Point> current_point = start_point;
    for (unsigned i = 0; i < (n - 1); i++) {
        Vector_2D<Fixed_Point> next_point = current_point + q;
        q = q + r_;
        add_line(current_point, next_point);
        current_point = next_point;
    }
    add_line(current_point, end_point);
};

std::vector<std::byte> Glyph_Rasterisation_State::rasterise() {
    for (uint16_t i = 0; i < glyph.endPtsOfContours.size(); i++) {
        uint16_t contour_start_index = (i == 0) ? 0 : (glyph.endPtsOfContours[i - 1] + 1);
        uint16_t contour_end_index = glyph.endPtsOfContours[i];
        uint16_t current_point_index = contour_start_index;
        Vector_2D<Fixed_Point> position;
        if (!glyph.on_curve(current_point_index)) {
            uint16_t next_index = get_contour_point_index(current_point_index, 1, contour_start_index, contour_end_index);
            if (glyph.on_curve(next_index)) {
                // OFF-ON. Start on the ON point.
                current_point_index++;
                position = get_scaled_position(glyph, current_point_index, format.scale_factor);
            } else {
                // OFF-OFF-?. Start between the offs.
                Vector_2D<Fixed_Point> next_point = get_scaled_position(glyph, next_index, format.scale_factor);
                position = point_between(position, next_point);
            }
        } else {
            position = get_scaled_position(glyph, current_point_index, format.scale_factor);
        }

        for (; current_point_index <= contour_end_index; current_point_index++) {
            uint16_t next_index = get_contour_point_index(current_point_index, 1, contour_start_index, contour_end_index);
            Vector_2D<Fixed_Point> next_point = get_scaled_position(glyph, next_index, format.scale_factor);
            if (glyph.on_curve(next_index)) {
                add_line(position, next_point);
                position = next_point;
            } else {
                uint16_t after_index = get_contour_point_index(current_point_index, 2, contour_start_index, contour_end_index);
                Vector_2D<Fixed_Point> after_point = get_scaled_position(glyph, after_index, format.scale_factor);
                if (glyph.on_curve(after_index)) {
                    add_bezier(position, next_point, after_point);
                    position = after_point;
                    current_point_index += 1;
                } else {
                    Vector_2D<Fixed_Point> end_point = point_between(next_point, after_point);
                    add_bezier(position, next_point, end_point);
                    position = end_point;
                }
            }
        }
    }

    std::ranges::sort(cells, std::less<>());

    std::vector<std::byte> bitmap(rows * columns);
    for (uint32_t i = 0; i < rows; i++) {
        uint32_t bitmap_row_index = rows - i - 1;
        std::span<std::byte> bitmap_row = { bitmap.begin() + (bitmap_row_index * columns), bitmap.begin() + ((bitmap_row_index + 1) * columns) };
        std::span<const Cell> cell_row = std::ranges::equal_range(cells, i, std::ranges::less(), &Cell::row);

        auto fill_range = [&](size_t range_start_column, size_t range_end_column, uint8_t value) {
            std::span<std::byte> range(bitmap_row.begin() + range_start_column, bitmap_row.begin() + range_end_column);
            std::ranges::fill(range, std::byte(value));
        };

        auto fill_cell = [&](size_t column, uint8_t value) {
            bitmap_row[column] = std::byte(value);
        };

        int32_t cumulative_coverage = 0;
        uint32_t current_column = 0;

        int32_t current_fill = 0;
        int32_t current_coverage = 0;
        for (size_t j = 0; j < cell_row.size(); j++) {
            const Cell &cell = cell_row[j];
            if (cell.column != current_column) {
                // Draw from the previous column to the current column.
                // The first cell is shaded using the the current fill and the existing cumulative coverage.
                uint8_t initial_shade = get_shade_value(current_fill, cumulative_coverage);
                fill_cell(current_column, initial_shade);

                // The cumulative coverage is then updated with the current coverage.
                int32_t new_cumulative_coverage = cumulative_coverage + current_coverage;
                uint8_t subsequent_shade = get_shade_value(0, new_cumulative_coverage);
                uint32_t subsequent_start_column = current_column + 1;
                uint32_t subsequent_end_column = cell.column;
                fill_range(subsequent_start_column, subsequent_end_column, subsequent_shade);

                cumulative_coverage = new_cumulative_coverage;
                current_column = cell.column;
                current_fill = cell.fill;
                current_coverage = cell.coverage;
            } else {
                // If the cell is at the same column as the previous column, append its values.
                current_fill += cell.fill;
                current_coverage += cell.coverage;
            }
        }

        // Handle last cells.
        if (current_coverage != 0 || current_fill != 0) {
            uint8_t initial_shade = get_shade_value(current_fill, cumulative_coverage);
            fill_cell(current_column, initial_shade);

            int32_t new_cumulative_coverage = cumulative_coverage + current_coverage;
            uint8_t subsequent_shade = get_shade_value(0, new_cumulative_coverage);
            uint32_t subsequent_start_column = current_column + 1;
            uint32_t subsequent_end_column = columns;
            fill_range(subsequent_start_column, subsequent_end_column, subsequent_shade);

            cumulative_coverage = new_cumulative_coverage;
        }

        if (cumulative_coverage != 0) {
            throw std::runtime_error("Unexpected non-zero cumulative coverage");
        }
    }

    return bitmap;
}

Glyph_Layout::Glyph_Layout(uint32_t width, uint32_t height, int32_t horizontal_offset, int32_t vertical_offset, uint32_t advance) : width(width), height(height), horizontal_offset(horizontal_offset), vertical_offset(vertical_offset), advance(advance) {}

Glyph::Glyph(std::vector<std::byte> &&bitmap, uint32_t width, uint32_t height, int32_t horizontal_offset, int32_t vertical_offset, uint32_t advance) : bitmap(std::move(bitmap)), Glyph_Layout{ width, height, horizontal_offset, vertical_offset, advance } {}

Font_Resource::Font_Resource(Font &&font) : font(std::move(font)) {}

Format Font_Resource::get_format(uint32_t point_size, uint32_t dpi) {
    auto it = std::ranges::find_if(formats, [&point_size, &dpi](Format &format) { return (format.point_size == point_size) && (format.dpi == dpi); });
    if (it != formats.end()) {
        return *it;
    } else {
        uint32_t ppem = static_cast<uint32_t>(fp::truncate((Fixed_Point{ point_size } * dpi) / 72));
        Fixed_Point scale_factor = Fixed_Point{ ppem } / font.head.unitsPerEm;
        uint32_t line_height = static_cast<uint32_t>(fp::truncate_up(scale_factor * ((font.os_2.sTypoAscender - font.os_2.sTypoDescender) + font.os_2.sTypoLineGap)));
        int32_t ascender = static_cast<int32_t>(fp::truncate_up(scale_factor * font.os_2.sTypoAscender));
        int32_t descender = static_cast<int32_t>(fp::truncate_up(scale_factor * font.os_2.sTypoDescender));
        Format format{ point_size, dpi, scale_factor, line_height, ascender, descender };
        formats.push_back(format);
        return format;
    }
}

[[nodiscard]] Glyph rasterise_glyph(Font_Resource &resource, uint32_t point_size, uint32_t dpi, uint32_t glyph_index) {
    Format format = resource.get_format(point_size, dpi);
    Glyph_Rasterisation_State state = create_rasterisation_state(resource.font, format, glyph_index);
    std::vector<std::byte> buffer = state.rasterise();
    int32_t horizontal_offset = static_cast<int32_t>(fp::truncate_down(format.scale_factor * resource.font.hmtx[glyph_index].lsb));
    int32_t vertical_offset = static_cast<int32_t>(format.ascender - fp::truncate_up(state.max.y));
    uint32_t advance = static_cast<uint32_t>(fp::truncate_up(format.scale_factor * resource.font.hmtx[glyph_index].advanceWidth));
    Glyph glyph{ std::move(buffer), state.columns, state.rows, horizontal_offset, vertical_offset, advance };
    return glyph;
}

}