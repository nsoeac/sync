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

struct NV12_Render_State {
    Microsoft::WRL::ComPtr<ID3D12Resource> buffer; // Contains packed NV12 texture data.
    Microsoft::WRL::ComPtr<ID3D12Resource> texture;
    uint32_t uav_index;
    uint32_t srv_index;
    uint32_t width;
    uint32_t height;
    Renderer *renderer; // For reference counting. Assumes the renderer doesn't go out of scope before this does and that the renderer pointer is stable.
    std::array<Vertex, 6> vertices{ {
        { -1.0f, -1.0f, 0.0f, 1.0f },
        { -1.0f, 1.0f, 0.0f, 0.0f },
        { 1.0f, 1.0f, 1.0f, 0.0f },
        { -1.0f, -1.0f, 0.0f, 1.0f },
        { 1.0f, 1.0f, 1.0f, 0.0f },
        { 1.0f, -1.0f, 1.0f, 1.0f },
    } };

    NV12_Render_State(Microsoft::WRL::ComPtr<ID3D12Resource> buffer, Microsoft::WRL::ComPtr<ID3D12Resource> texture, uint32_t uav_index, uint32_t srv_index, uint32_t width, uint32_t height, Renderer *renderer);
    NV12_Render_State(const NV12_Render_State &other);
    NV12_Render_State(NV12_Render_State &&other);
    NV12_Render_State &operator=(NV12_Render_State &&other);
    ~NV12_Render_State();

    float aspect_ratio() const {
        return static_cast<float>(width) / height;
    }

    void set_position(Vector_2D<float> top_left, Vector_2D<float> bottom_right) {
        vertices[0].x = top_left.x;
        vertices[0].y = bottom_right.y;
        vertices[1].x = top_left.x;
        vertices[1].y = top_left.y;
        vertices[2].x = bottom_right.x;
        vertices[2].y = top_left.y;
        vertices[3].x = top_left.x;
        vertices[3].y = bottom_right.y;
        vertices[4].x = bottom_right.x;
        vertices[4].y = top_left.y;
        vertices[5].x = bottom_right.x;
        vertices[5].y = bottom_right.y;
    }
};