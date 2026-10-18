#include "font.hpp"

template <>
struct std::formatter<FP> {
    constexpr auto parse(auto &context) {
        return context.begin();
    }

    constexpr auto format(const FP &fp, auto &context) const {
        int64_t integer = fp::integer(fp);
        int64_t fraction = 0;
        if (fp::fraction(fp) != 0) {
            fraction = fp::fraction(fp) / (1ll << (32 - 6));
        }
        return std::format_to(context.out(), "{} {}/64", integer, fraction);
    }
};

// template <>
// struct std::formatter<Vec2FP> {
//     constexpr auto parse(auto &context) {
//         return context.begin();
//     }

//     constexpr auto format(const Vec2FP &p, auto &context) const {
//         int64_t x_integer = fp::integer(p.x);
//         int64_t y_integer = fp::integer(p.y);
//         int64_t x_fraction = 0;
//         int64_t y_fraction = 0;
//         if (fp::fraction(p.x) != 0) {
//             x_fraction = fp::fraction(p.x) / (1ll << (32 - 6));
//         }
//         if (fp::fraction(p.y) != 0) {
//             y_fraction = fp::fraction(p.y) / (1ll << (32 - 6));
//         }
//         return std::format_to(context.out(), "{{ x: {}, y: {} }} or {{ x: {} {}/64, y: {} {}/64 }}", p.x, p.y, x_integer, x_fraction, y_integer, y_fraction);
//     }
// };

namespace otf {

namespace {

Vec2FP scale_point(int16_t x, int16_t y, FP scale_factor) {
    Vec2FP point;
    point.x = scale_factor * x;
    point.y = scale_factor * y;
    return point;
}

Glyph_Rasterisation_State create_rasterisation_state(const Font &font, const Format &format, uint32_t glyph_index) {
    const Font::Glyf &glyph = font.glyf[glyph_index];
    Vec2FP scaled_min = scale_point(glyph.xMin, glyph.yMin, format.scale_factor);
    Vec2FP scaled_max = scale_point(glyph.xMax, glyph.yMax, format.scale_factor);
    Vec2FP min = { fp::truncate_down(scaled_min.x), fp::truncate_down(scaled_min.y) };
    Vec2FP max = { fp::truncate_up(scaled_max.x), fp::truncate_up(scaled_max.y) };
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

FP bezier_length(Vec2FP start, Vec2FP control, Vec2FP end) {
    Vec2FP a = start - control;
    Vec2FP b = control - end;
    FP length = fp::absolute(a.x) + fp::absolute(a.y) + fp::absolute(b.x) + fp::absolute(b.y);
    return length;
}

Vec2FP get_scaled_position(const Font::Glyf &glyph, uint16_t point_index, FP scale_factor) {
    Vec2FP point;
    Vector_2D<int16_t> unscaled = glyph.get_point_position(point_index);
    point.x = scale_factor * unscaled.x;
    point.y = scale_factor * unscaled.y;
    return point;
}

// Truncates to 6 decimal bits in line with 26.6 arithmetic.
Vec2FP truncate(const Vec2FP &point) {
    Vec2FP result;
    result.x = FP{ point.x, 6 };
    result.y = FP{ point.y, 6 };
    return result;
}

bool between(const FP &fixed_point, const FP &first, const FP &second) {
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

bool between(const Vec2FP &point, const Vec2FP &first, const Vec2FP &second) {
    if (!between(point.x, first.x, second.x)) {
        return false;
    }

    if (!between(point.y, first.y, second.y)) {
        return false;
    }

    return true;
}

Vec2FP point_between(const Vec2FP &first, const Vec2FP &second) {
    Vec2FP result;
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

Cell::Cell(uint32_t column, uint32_t row, int32_t fill, int32_t coverage) : column(column), row(row), fill(fill), coverage(coverage) {
    if ((coverage < -64) || (coverage > 64)) {
        throw std::runtime_error("Coverage outside valid range");
    }
    if ((fill < -4096) || (fill > 4096)) {
        throw std::runtime_error("Fill outside valid range");
    }
}

Format::Format(uint32_t point_size, uint32_t dpi, FP scale_factor, uint32_t line_height, int32_t ascender, int32_t descender) : point_size(point_size), dpi(dpi), scale_factor(scale_factor), line_height(line_height), ascender(ascender), descender(descender) {}

Glyph_Rasterisation_State::Glyph_Rasterisation_State(const Font::Glyf &glyph, const Format &format, Vec2FP min, Vec2FP max, uint32_t rows, uint32_t columns) : glyph(glyph), format(format), min(min), max(max), rows(rows), columns(columns) {}

uint32_t Glyph_Rasterisation_State::get_row_of_end_point(const Vec2FP &point, bool dy_is_positive) const {
    if (point != truncate(point)) {
        throw std::runtime_error("Unexpected unrounded point");
    }

    uint32_t row = 0;
    FP offset = point.y - min.y;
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

uint32_t Glyph_Rasterisation_State::get_row_of_current_point(const Vec2FP &point, const Vec2FP &end_point, bool dy_is_positive) const {
    if (point != truncate(point)) {
        throw std::runtime_error("Unexpected unrounded point");
    }
    if (end_point != truncate(end_point)) {
        throw std::runtime_error("Unexpected unrounded end point");
    }

    uint32_t row = 0;
    if (point.y != end_point.y) {
        FP offset = point.y - min.y;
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

uint32_t Glyph_Rasterisation_State::get_column_of_end_point(const Vec2FP &point, bool dx_is_positive) const {
    if (point != truncate(point)) {
        throw std::runtime_error("Unexpected unrounded point");
    }

    uint32_t column = 0;
    FP offset = point.x - min.x;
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

uint32_t Glyph_Rasterisation_State::get_column_of_current_point(const Vec2FP &point, const Vec2FP &end_point, bool dx_is_positive) const {
    if (point != truncate(point)) {
        throw std::runtime_error("Unexpected unrounded point");
    }
    if (end_point != truncate(end_point)) {
        throw std::runtime_error("Unexpected unrounded end point");
    }

    uint32_t column = 0;
    if (point.x != end_point.x) {
        FP offset = point.x - min.x;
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

FP Glyph_Rasterisation_State::get_next_x(const Vec2FP &point, const Vec2FP &end_point, uint32_t current_column, uint32_t end_column, bool dx_is_positive) const {
    if (point != truncate(point)) {
        throw std::runtime_error("Unexpected unrounded point");
    }
    if (end_point != truncate(end_point)) {
        throw std::runtime_error("Unexpected unrounded end point");
    }

    FP result = {};

    if (current_column == end_column) {
        result = end_point.x;
    } else if (dx_is_positive) {
        result = FP{ fp::truncate_down(point.x) + 1 };
    } else if (fp::fraction(point.x) != 0) {
        result = FP{ fp::truncate_down(point.x) };
    } else {
        result = FP{ fp::truncate_down(point.x) - 1 };
    }

    return result;
}

FP Glyph_Rasterisation_State::get_next_y(const Vec2FP &point, const Vec2FP &end_point, uint32_t current_row, uint32_t end_row, bool dy_is_positive) const {
    if (point != truncate(point)) {
        throw std::runtime_error("Unexpected unrounded point");
    }
    if (end_point != truncate(end_point)) {
        throw std::runtime_error("Unexpected unrounded end point");
    }

    FP result = {};

    if (current_row == end_row) {
        result = end_point.y;
    } else if (dy_is_positive) {
        result = FP(fp::truncate_down(point.y) + 1);
    } else if (fp::fraction(point.y) != 0) {
        result = FP(fp::truncate_down(point.y));
    } else {
        result = FP(fp::truncate_down(point.y) - 1);
    }

    return result;
}

static FP next_coordinate(FP current, FP end) {
    FP next;
    if (end > current) {
        next = fp::truncate_down(current + 1);
        if (next > end) { next = end; }
    } else {
        next = fp::truncate_up(current - 1);
        if (next < end) { next = end; }
    }
    return next;
}

static [[nodiscard]] uint32_t increment_cell_reference(uint32_t current, uint32_t max, FP start_coordinate, FP current_coordinate, FP end_coordinate) {
    uint32_t incremented = current;
    if (current_coordinate != end_coordinate) {
        incremented += (end_coordinate >= start_coordinate) ? 1 : -1;
    }
    if (incremented >= max) {
        throw std::logic_error("Invalid cell reference");
    }
    return incremented;
}

static Vec2U32 get_cell_reference(Vec2FP start, Vec2FP end, Vec2FP min, Vec2FP max, Vec2FP d) {
    Vec2U32 cell;
    if ((d.x >= 0) &&
        !((start.x == max.x) && (end.x == max.x))) {
        cell.x = static_cast<uint32_t>(fp::truncate_down(start.x - min.x));
    } else {
        cell.x = static_cast<uint32_t>(fp::truncate_up(start.x - min.x - 1));
    }
    if (d.y >= 0) {
        cell.y = static_cast<uint32_t>(fp::truncate_down(start.y - min.y));
    } else {
        cell.y = static_cast<uint32_t>(fp::truncate_up(start.y - min.y - 1));
    }
    return cell;
}

void Glyph_Rasterisation_State::add_line(Vec2FP start_point, Vec2FP end_point) {
    auto add_cell = [this](Vec2FP current, FP average_x, FP next_y, Vec2U32 cell_reference) {
        if ((cell_reference.x >= columns) || (cell_reference.y >= rows)) {
            throw std::logic_error("Invalid reference");
        }
        int32_t coverage = static_cast<int32_t>(fp::truncate((next_y - current.y) * 64));
        if (coverage != 0) {
            FP column_right = fp::truncate_down(current.x + 1);
            FP width = column_right - average_x;
            int32_t fill = static_cast<int32_t>(fp::truncate((width * 64) * coverage));
            cells.emplace_back(cell_reference.x, cell_reference.y, fill, coverage);
        }
    };

    const Vec2FP start = truncate(start_point);
    const Vec2FP end = truncate(end_point);

    std::println("{} -> {}", start, end);

    const Vec2FP d = end - start;
    const FP m = (d.x != 0) ? (d.y / d.x) : 0;
    Vec2FP p = start;
    Vec2U32 cell = get_cell_reference(start, end, min, max, d);
    while (p.y != end.y) {
        std::println("\t{}", p);
        FP next_y = next_coordinate(p.y, end.y);
        if (p.x != end.x) {
            FP next_x = next_coordinate(p.x, end.x);
            FP run = next_x - p.x;
            Vec2U32 current_cell = cell;
            FP next_x_y = FP{ p.y + run * m, 6 };
            if (next_x_y == next_y) {
                cell.x = increment_cell_reference(cell.x, columns, start.x, next_x, end.x);
                cell.y = increment_cell_reference(cell.y, rows, start.y, next_y, end.y);
            } else if (((d.y >= 0) && (next_x_y > next_y)) || (!(d.y >= 0) && (next_x_y < next_y))) {
                next_x = FP{ start.x + (next_y - start.y) / m, 6 };
                cell.y = increment_cell_reference(cell.y, rows, start.y, next_y, end.y);
            } else if (((d.y >= 0) && (next_x_y < next_y)) || (!(d.y >= 0) && (next_x_y > next_y))) {
                next_y = next_x_y;
                cell.x = increment_cell_reference(cell.x, columns, start.x, next_x, end.x);
            } else {
                throw std::logic_error("Invalid state");
            }
            add_cell(p, (p.x + next_x) / 2, next_y, current_cell);
            p = { next_x, next_y };
        } else {
            add_cell(p, p.x, next_y, cell);
            cell.y = increment_cell_reference(cell.y, rows, start.y, next_y, end.y);
            p.y = next_y;
        }
    }
}

void Glyph_Rasterisation_State::add_bezier(const Vec2FP &start, const Vec2FP &control, const Vec2FP &end) {
    Vec2FP start_point = truncate(start);
    Vec2FP control_point = truncate(control);
    Vec2FP end_point = truncate(end);
    unsigned n = 1;
    FP length = bezier_length(start_point, control_point, end_point);
    FP limit = FP{ 1 } / 4;
    while (length > limit) {
        n += 1;
        length = length / 2;
    }
    FP h = FP{ 1 } / n;
    FP h_2 = h * h;
    Vec2FP a = start_point - control_point * 2 + end_point;
    Vec2FP b = control_point - start_point;
    Vec2FP q = (b * h * 2) + (a * h_2);
    Vec2FP r_ = a * h_2 * 2;
    Vec2FP current_point = start_point;
    for (unsigned i = 0; i < (n - 1); i++) {
        Vec2FP next_point = current_point + q;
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
        Vec2FP position;
        if (!glyph.on_curve(current_point_index)) {
            uint16_t next_index = get_contour_point_index(current_point_index, 1, contour_start_index, contour_end_index);
            if (glyph.on_curve(next_index)) {
                // OFF-ON. Start on the ON point.
                current_point_index++;
                position = get_scaled_position(glyph, current_point_index, format.scale_factor);
            } else {
                // OFF-OFF-?. Start between the offs.
                Vec2FP last_point = get_scaled_position(glyph, contour_end_index, format.scale_factor);
                Vec2FP next_point = get_scaled_position(glyph, next_index, format.scale_factor);
                position = point_between(last_point, next_point);
            }
        } else {
            position = get_scaled_position(glyph, current_point_index, format.scale_factor);
        }

        for (; current_point_index <= contour_end_index; current_point_index++) {
            uint16_t next_index = get_contour_point_index(current_point_index, 1, contour_start_index, contour_end_index);
            Vec2FP next_point = get_scaled_position(glyph, next_index, format.scale_factor);
            if (glyph.on_curve(next_index)) {
                add_line(position, next_point);
                position = next_point;
            } else {
                uint16_t after_index = get_contour_point_index(current_point_index, 2, contour_start_index, contour_end_index);
                Vec2FP after_point = get_scaled_position(glyph, after_index, format.scale_factor);
                if (glyph.on_curve(after_index)) {
                    add_bezier(position, next_point, after_point);
                    position = after_point;
                    current_point_index += 1;
                } else {
                    Vec2FP end_point = point_between(next_point, after_point);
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

bool Glyph_Layout::drawable() const {
    return width != 0;
}

Glyph::Glyph(std::vector<std::byte> &&bitmap, uint32_t width, uint32_t height, int32_t horizontal_offset, int32_t vertical_offset, uint32_t advance) : bitmap(std::move(bitmap)), Glyph_Layout{ width, height, horizontal_offset, vertical_offset, advance } {}

Font_Resource::Font_Resource(Font &&font) : font(std::move(font)) {}

Format Font_Resource::get_format(uint32_t point_size, uint32_t dpi) {
    auto it = std::ranges::find_if(formats, [&point_size, &dpi](Format &format) { return (format.point_size == point_size) && (format.dpi == dpi); });
    if (it != formats.end()) {
        return *it;
    } else {
        int64_t ppem = fp::truncate(FP{ point_size * dpi } / 72);
        std::println("ppem = pt {} * dpi {} / 72 = {}", point_size, dpi, ppem);
        FP scale_factor = FP{ ppem } / font.head.unitsPerEm;
        std::println("Scale factor = ppem {} / upem {} = {}", ppem, font.head.unitsPerEm, scale_factor);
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

[[nodiscard]] Glyph get_whitespace_glyph(Font_Resource &resource, uint32_t point_size, uint32_t dpi, uint32_t glyph_index) {
    Format format = resource.get_format(point_size, dpi);
    uint32_t advance = static_cast<uint32_t>(fp::truncate_up(format.scale_factor * resource.font.hmtx[glyph_index].advanceWidth));
    Glyph glyph{ {}, {}, {}, {}, {}, advance };
    return glyph;
}

}