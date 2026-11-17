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

std::array<Texture_Vertex, 6> texture_vertices(float left, float top, float right, float bottom) {
    std::array<Texture_Vertex, 6> vertices{ {
        { left, bottom, 0.0f, 1.0f },
        { left, top, 0.0f, 0.0f },
        { right, top, 1.0f, 0.0f },
        { left, bottom, 0.0f, 1.0f },
        { right, top, 1.0f, 0.0f },
        { right, bottom, 1.0f, 1.0f },
    } };
    return vertices;
};

std::array<Text_Vertex, 6> text_vertices(float left, float top, float right, float bottom, float r, float g, float b, float a, uint32_t srv_index) {
    std::array<Text_Vertex, 6> vertices{ {
        { left, bottom, r, g, b, a, 0.0f, 1.0f, srv_index },
        { left, top, r, g, b, a, 0.0f, 0.0f, srv_index },
        { right, top, r, g, b, a, 1.0f, 0.0f, srv_index },
        { left, bottom, r, g, b, a, 0.0f, 1.0f, srv_index },
        { right, top, r, g, b, a, 1.0f, 0.0f, srv_index },
        { right, bottom, r, g, b, a, 1.0f, 1.0f, srv_index },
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

size_t get_nv12_texture_size(uint32_t width, uint32_t height) {
    size_t before_division = width * height * 3;
    if ((before_division % 2) != 0) {
        throw std::runtime_error("Invalid NV12 texture size");
    }
    size_t after_division = before_division / 2;
    return after_division;
}

}