#pragma once

#include "vector.hpp"

struct Wrapper;
struct Window;
struct Renderer;

struct Vertex {
    float x;
    float y;
    float u;
    float v;
};

constexpr float x_ndc(uint32_t width, int32_t x) {
    float ndc = (static_cast<float>(x) / width) * 2.0f - 1.0f;
    return ndc;
}

constexpr float y_ndc(uint32_t height, int32_t y) {
    float ndc = x_ndc(height, height - y);
    return ndc;
}

struct NV12_Render_State {
    Microsoft::WRL::ComPtr<ID3D12Resource> buffer; // Contains packed NV12 texture data.
    Microsoft::WRL::ComPtr<ID3D12Resource> texture;
    uint32_t uav_index;
    uint32_t srv_index;
    uint32_t width;
    uint32_t height;
    Renderer *renderer; // For reference counting. Assumes the renderer doesn't go out of scope before this does and that the renderer pointer is stable.
    int32_t position_x = 0;
    int32_t position_y = 0;
    uint32_t display_width;
    uint32_t display_height;

    NV12_Render_State(Microsoft::WRL::ComPtr<ID3D12Resource> buffer, Microsoft::WRL::ComPtr<ID3D12Resource> texture, uint32_t uav_index, uint32_t srv_index, uint32_t width, uint32_t height, Renderer *renderer);
    NV12_Render_State(const NV12_Render_State &other);
    NV12_Render_State(NV12_Render_State &&other);
    NV12_Render_State &operator=(NV12_Render_State &&other);
    ~NV12_Render_State();

    std::array<Vertex, 6> get_vertices(uint32_t window_width, uint32_t window_height) {
        float left_x = x_ndc(window_width, position_x);
        float top_y = y_ndc(window_height, position_y);

        float aspect_ratio = get_aspect_ratio();
        float render_width = static_cast<float>(display_width);
        float render_height = static_cast<float>(display_height);
        float rect_aspect_ratio = render_width / render_height;
        if (rect_aspect_ratio > aspect_ratio) {
            render_width = aspect_ratio * render_height;
        } else {
            render_height = render_width / aspect_ratio;
        }

        float right_x = x_ndc(window_width, position_x + static_cast<uint32_t>(render_width));
        float bottom_y = y_ndc(window_height, position_y + static_cast<uint32_t>(render_height));

        check_coordinates({ left_x, top_y }, { right_x, bottom_y });

        std::array<Vertex, 6> vertices{ {
            { left_x, bottom_y, 0.0f, 1.0f },
            { left_x, top_y, 0.0f, 0.0f },
            { right_x, top_y, 1.0f, 0.0f },
            { left_x, bottom_y, 0.0f, 1.0f },
            { right_x, top_y, 1.0f, 0.0f },
            { right_x, bottom_y, 1.0f, 1.0f },
        } };
        return vertices;
    }

    void set_size(uint32_t new_width, uint32_t new_height) {
        display_width = new_width;
        display_height = new_height;
    }

    void set_position(int32_t x, int32_t y) {
        position_x = x;
        position_y = y;
    }
private:
    float get_aspect_ratio() const {
        return static_cast<float>(width) / height;
    }

    void check_coordinates(Vector_2D<float> top_left, Vector_2D<float> bottom_right) const {
        if ((top_left.x > 1.0f) || (top_left.y < -1.0f) || (bottom_right.x < -1.0f) || (bottom_right.y > 1.0f)) {
            throw std::runtime_error("Invalid position (out of bounds)");
        }

        if ((top_left.x >= bottom_right.x) || (top_left.y <= bottom_right.y)) {
            throw std::runtime_error("Invalid position (flipped or zero)");
        }
    }
};