#include "font.hpp"

static uint16_t get_contour_point_index(uint16_t base, int16_t offset, uint16_t start, uint16_t end) {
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

namespace otf {

Fixed_Point Resources::scale_value(int16_t value) const {
    Fixed_Point result = Fixed_Point{ value } * scale_factor;
    return result;
}

Vector_2D<Fixed_Point> Resources::scale_point(int16_t x, int16_t y) const {
    Vector_2D<Fixed_Point> result = { scale_value(x), scale_value(y) };
    return result;
}

Vector_2D<Fixed_Point> Resources::scale_point(const Vector_2D<int16_t> &point) const {
    Vector_2D<Fixed_Point> result = scale_point(point.x, point.y);
    return result;
}

void Rasterisation::add_cell(uint32_t row, uint32_t column, int32_t fill, int32_t coverage) {
    if ((coverage < -64) || (coverage > 64)) {
        throw std::runtime_error("Coverage outside valid range");
    }
    if ((fill < -4096) || (fill > 4096)) {
        throw std::runtime_error("Fill outside valid range");
    }

    if (coverage == 0) {
        return;
    }

    Cell cell = {
        .row = row,
        .column = column,
        .fill = fill,
        .coverage = coverage,
    };

    cells[row].push_back(cell);
}

uint32_t Rasterisation::get_row_of_end_point(const Vector_2D<Fixed_Point> &point, bool dy_is_positive) const {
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

uint32_t Rasterisation::get_row_of_current_point(const Vector_2D<Fixed_Point> &point, const Vector_2D<Fixed_Point> &end_point, bool dy_is_positive) const {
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

uint32_t Rasterisation::get_column_of_end_point(const Vector_2D<Fixed_Point> &point, bool dx_is_positive) const {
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

uint32_t Rasterisation::get_column_of_current_point(const Vector_2D<Fixed_Point> &point, const Vector_2D<Fixed_Point> &end_point, bool dx_is_positive) const {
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

Fixed_Point Rasterisation::get_next_x(const Vector_2D<Fixed_Point> &point, const Vector_2D<Fixed_Point> &end_point, uint32_t current_column, uint32_t end_column, bool dx_is_positive) const {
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

Fixed_Point Rasterisation::get_next_y(const Vector_2D<Fixed_Point> &point, const Vector_2D<Fixed_Point> &end_point, uint32_t current_row, uint32_t end_row, bool dy_is_positive) const {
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

uint8_t Rasterisation::get_shade_value(int32_t fill, int32_t coverage) {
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

std::vector<char> Rasterisation::rasterise() {
    std::vector<char> bitmap(rows * columns);
    for (uint32_t i = 0; i < rows; i++) {
        size_t inverted_row_index = rows - i - 1;
        std::span<char> bitmap_row = { bitmap.begin() + inverted_row_index * columns, bitmap.begin() + (inverted_row_index + 1) * columns };
        const std::span<Cell> &cell_row = cells[i];
        std::ranges::sort(cell_row, [](Cell &left, Cell &right) { return left.coverage > right.coverage; });
        std::ranges::sort(cell_row, [](Cell &left, Cell &right) { return left.column < right.column; });

        auto fill_range = [&](size_t range_start_column, size_t range_end_column, uint8_t value) {
            std::span<char> range(bitmap_row.begin() + range_start_column, bitmap_row.begin() + range_end_column);
            std::ranges::fill(range, value);
        };

        auto fill_cell = [&](size_t column, uint8_t value) {
            bitmap_row[column] = value;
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

Resources &Format::get_resources(uint32_t dpi) {
    if (dpi_to_resources_map.contains(dpi)) {
        return dpi_to_resources_map[dpi];
    } else {
        dpi_to_resources_map[dpi] = {};
        Resources &result = dpi_to_resources_map[dpi];

        uint32_t ppem = static_cast<uint32_t>(fp::truncate((Fixed_Point{ point_size } * Fixed_Point(dpi)) / 72));
        result.scale_factor = Fixed_Point(ppem) / Fixed_Point(font->head.unitsPerEm);

        result.line_height = static_cast<uint32_t>(fp::truncate_up(Fixed_Point((font->os_2.sTypoAscender - font->os_2.sTypoDescender) + font->os_2.sTypoLineGap) * result.scale_factor));

        Fixed_Point ascender_untruncated = Fixed_Point(font->os_2.sTypoAscender) * result.scale_factor;
        result.ascender = static_cast<int32_t>(fp::truncate_up(ascender_untruncated));

        Fixed_Point descender_untruncated = Fixed_Point(font->os_2.sTypoDescender) * result.scale_factor;
        result.descender = static_cast<int32_t>(fp::truncate_up(descender_untruncated));

        return result;
    }
}

void Format::add_line(Rasterisation &r, const Vector_2D<Fixed_Point> &start, const Vector_2D<Fixed_Point> &end) const {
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
    uint32_t end_column = r.get_column_of_end_point(end_point, dx_is_positive);
    uint32_t end_row = r.get_row_of_end_point(end_point, dy_is_positive);

    int iteration_count = 0;
    do {
        iteration_count++;
        assert(current_point == truncate(current_point));

        uint32_t current_column = r.get_column_of_current_point(current_point, end_point, dx_is_positive);
        uint32_t current_row = r.get_row_of_current_point(current_point, end_point, dy_is_positive);
        Vector_2D<Fixed_Point> next_limits = Vector_2D<Fixed_Point>(r.get_next_x(current_point, end_point, current_column, end_column, dx_is_positive), r.get_next_y(current_point, end_point, current_row, end_row, dy_is_positive));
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
        Fixed_Point column_right = Fixed_Point(fp::truncate(r.min.x) + current_column + 1);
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
        if (current_column >= r.columns) {
            throw std::runtime_error("Column out of range");
        }
        if (current_row >= r.rows) {
            throw std::runtime_error("Row out of range");
        }

        r.add_cell(current_row, current_column, fill_integer, coverage_integer);
        actual_coverage += coverage_integer;
        current_point = next_point;
    } while (current_point != end_point);

    if (expected_coverage != actual_coverage) {
        throw std::runtime_error("Unexpected coverage");
    }
}

Fixed_Point Format::Get_Bezier_Length(Vector_2D<Fixed_Point> start, Vector_2D<Fixed_Point> control, Vector_2D<Fixed_Point> end) {
    Vector_2D<Fixed_Point> a = start - control;
    Vector_2D<Fixed_Point> b = control - end;
    Fixed_Point length = fp::absolute(a.x) + fp::absolute(a.y) + fp::absolute(b.x) + fp::absolute(b.y);
    return length;
}

void Format::add_bezier(Rasterisation &r, Vector_2D<Fixed_Point> start, Vector_2D<Fixed_Point> control, Vector_2D<Fixed_Point> end) const {
    Vector_2D<Fixed_Point> start_point = truncate(start);
    Vector_2D<Fixed_Point> control_point = truncate(control);
    Vector_2D<Fixed_Point> end_point = truncate(end);
    unsigned n = 1;
    Fixed_Point length = Get_Bezier_Length(start_point, control_point, end_point);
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
        add_line(r, current_point, next_point);
        current_point = next_point;
    }
    add_line(r, current_point, end_point);
};

Rasterisation Format::get_rasterisation_state(const Resources &resources, const Font::Glyf &glyph) const {
    Vector_2D<Fixed_Point> min = resources.scale_point(glyph.xMin, glyph.yMin);
    Vector_2D<Fixed_Point> max = resources.scale_point(glyph.xMax, glyph.yMax);

    Rasterisation r;
    r.min = { Fixed_Point(fp::truncate_down(min.x)), Fixed_Point(fp::truncate_down(min.y)) };
    r.max = { Fixed_Point(fp::truncate_up(max.x)), Fixed_Point(fp::truncate_up(max.y)) };
    r.rows = (uint32_t)(fp::truncate(r.max.y) - fp::truncate(r.min.y));
    r.columns = (uint32_t)(fp::truncate(r.max.x) - fp::truncate(r.min.x));
    r.cells.resize(r.rows);
    return r;
}

Vector_2D<Fixed_Point> Format::get_point_pos(const Resources &resources, const Font::Glyf &glyph, uint16_t point_index) const {
    return Vector_2D<Fixed_Point>(resources.scale_value(glyph.xCoordinates[point_index]), resources.scale_value(glyph.yCoordinates[point_index]));
}

Format::Point_Descriptor Format::get_point_desc(const Resources &resources, const Font::Glyf &glyph, uint16_t point_index) const {
    Point_Descriptor descriptor;
    descriptor.pos = get_point_pos(resources, glyph, point_index);
    descriptor.on_curve = glyph.on_curve(point_index);
    return descriptor;
}

void Format::rasterise(const Resources &resources, const Font::Glyf &glyph, Rasterisation &r) const {
    for (uint16_t i = 0; i < glyph.endPtsOfContours.size(); i++) {
        uint16_t contour_start_index = (i == 0) ? 0 : (glyph.endPtsOfContours[i - 1] + 1);
        uint16_t contour_end_index = glyph.endPtsOfContours[i];
        uint16_t current_point_index = contour_start_index;
        Vector_2D<Fixed_Point> current_pos = get_point_pos(resources, glyph, current_point_index);
        if (!glyph.on_curve(current_point_index)) {
            Point_Descriptor next_point = get_point_desc(resources, glyph, get_contour_point_index(current_point_index, 1, contour_start_index, contour_end_index));
            if (next_point.on_curve) {
                // OFF-ON. Start on the ON point.
                current_point_index++;
                current_pos = get_point_pos(resources, glyph, current_point_index);
            } else {
                // OFF-OFF-?. Start between the offs.
                current_pos = point_between(current_pos, next_point.pos);
            }
        } else {
            current_pos = get_point_pos(resources, glyph, current_point_index);
        }

        for (; current_point_index <= contour_end_index; current_point_index++) {
            Point_Descriptor next = get_point_desc(resources, glyph, get_contour_point_index(current_point_index, 1, contour_start_index, contour_end_index));
            if (next.on_curve) {
                add_line(r, current_pos, next.pos);
                current_pos = next.pos;
            } else {
                Point_Descriptor after = get_point_desc(resources, glyph, get_contour_point_index(current_point_index, 2, contour_start_index, contour_end_index));
                if (after.on_curve) {
                    add_bezier(r, current_pos, next.pos, after.pos);
                    current_pos = after.pos;
                    current_point_index += 1;
                } else {
                    Vector_2D<Fixed_Point> end = point_between(next.pos, after.pos);
                    add_bezier(r, current_pos, next.pos, end);
                    current_pos = end;
                }
            }
        }
    }
}

void Format::rasterise_glyphs(const std::vector<uint32_t> &glyph_indices, Resources &resources) const {
    for (uint32_t glyph_index : glyph_indices) {
        const struct Font::Font::Glyf &glyph = font->glyf[glyph_index];

        Rasterisation r = get_rasterisation_state(resources, glyph);
        rasterise(resources, glyph, r);

        Bitmap bitmap = {};
        bitmap.advance = static_cast<uint32_t>(fp::truncate_up(resources.scale_value((int16_t)font->hmtx[glyph_index].advanceWidth)));
        bitmap.width = r.columns;
        bitmap.height = r.rows;
        {
            int32_t horizontal_offset = static_cast<int32_t>(fp::truncate_down(resources.scale_value(font->hmtx[glyph_index].lsb)));
            int32_t vertical_offset = static_cast<int32_t>(fp::truncate_up(resources.ascender - fp::truncate_up(r.max.y)));
            bitmap.top_left = { horizontal_offset, vertical_offset };
        }
        bitmap.data = r.rasterise();

        resources.glyph_index_to_bitmap_map[glyph_index] = std::move(bitmap);
    }
}

}