#include "renderer.hpp"

namespace renderer {

float x_ndc(uint32_t width, float x) {
    float ndc = (x / width) * 2.0f - 1.0f;
    return ndc;
}

float y_ndc(uint32_t height, float y) {
    float ndc = x_ndc(height, height - y);
    return ndc;
}

Vec2F point_ndc(uint32_t width, uint32_t height, Vec2F point) {
    Vec2F ndc;
    ndc.x = x_ndc(width, point.x);
    ndc.y = y_ndc(height, point.y);
    return ndc;
}

std::array<Texture_Vertex, 6> texture_vertices(RectF ndcs) {
    std::array<Texture_Vertex, 6> vertices{ {
        { ndcs.left, ndcs.bottom, 0.0f, 1.0f },
        { ndcs.left, ndcs.top, 0.0f, 0.0f },
        { ndcs.right, ndcs.top, 1.0f, 0.0f },
        { ndcs.left, ndcs.bottom, 0.0f, 1.0f },
        { ndcs.right, ndcs.top, 1.0f, 0.0f },
        { ndcs.right, ndcs.bottom, 1.0f, 1.0f },
    } };
    return vertices;
};

std::array<Text_Vertex, 6> text_vertices(RectF ndcs, Vec4F colour, uint32_t srv_index) {
    std::array<Text_Vertex, 6> vertices{ {
        { ndcs.left, ndcs.bottom, colour.x, colour.y, colour.z, colour.w, 0.0f, 1.0f, srv_index },
        { ndcs.left, ndcs.top, colour.x, colour.y, colour.z, colour.w, 0.0f, 0.0f, srv_index },
        { ndcs.right, ndcs.top, colour.x, colour.y, colour.z, colour.w, 1.0f, 0.0f, srv_index },
        { ndcs.left, ndcs.bottom, colour.x, colour.y, colour.z, colour.w, 0.0f, 1.0f, srv_index },
        { ndcs.right, ndcs.top, colour.x, colour.y, colour.z, colour.w, 1.0f, 0.0f, srv_index },
        { ndcs.right, ndcs.bottom, colour.x, colour.y, colour.z, colour.w, 1.0f, 1.0f, srv_index },
    } };
    return vertices;
};

RectF offset_rect_for_border(RectF rect, float thickness) {
    float half_thickness = thickness / 2.0f;
    Rect result = translate(rect, half_thickness, half_thickness);
    result.left -= 1.0f;
    result.top -= 1.0f;
    result.right += 1.0f;
    result.bottom += 1.0f;
    return result;
}

RectF Renderer::rect_ndcs(RectF rect) const {
    RectF ndcs;
    ndcs.left = x_ndc(window_dimensions.x, rect.left);
    ndcs.top = y_ndc(window_dimensions.y, rect.top);
    ndcs.right = x_ndc(window_dimensions.x, rect.right);
    ndcs.bottom = y_ndc(window_dimensions.y, rect.bottom);
    return ndcs;
}

}