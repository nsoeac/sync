#pragma once

struct Element_Metrics {
    Vec2U32 padding{};
    Vec2U32 dimensions{};
    Vec2U32 margin{};

    RectI32 bounding_rect(const Vec2I32 &cursor) const {
        RectI32 rect;
        rect.left = cursor.x;
        rect.top = cursor.y;
        rect.right = cursor.x + full_width();
        rect.bottom = cursor.y + full_height();
        return rect;
    }

    uint32_t full_width() const {
        return (padding.x + margin.x) * 2 + dimensions.x;
    }

    uint32_t full_height() const {
        return (padding.y + margin.y) * 2 + dimensions.y;
    }
};

struct Canvas {
    RectI32 rect;
    uint32_t current_line_height = 0;
    Vec2I32 cursor;

    Canvas(const Vec2U32 &window_dimensions, const Vec2U32 &margin) {
        rect.left = margin.x;
        rect.top = margin.y;
        rect.right = window_dimensions.x - margin.x;
        rect.bottom = window_dimensions.y - margin.y;
        cursor = { rect.left, rect.top };
    }

    // Returns cursor position for element.
    [[nodiscard]] Vec2I32 add_element(const Element_Metrics &element_metrics) {
        int32_t element_right = cursor.x + element_metrics.full_width();

        if ((element_right > rect.right) && (cursor.x != rect.left)) {
            cursor.x = rect.left;
            cursor.y += current_line_height;
            current_line_height = 0;
        }

        if (element_metrics.full_height() > current_line_height) {
            current_line_height = element_metrics.full_height();
        }

        Vec2I32 element_position = cursor;
        cursor.x = element_right;

        return element_position;
    }
};