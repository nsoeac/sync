#pragma once

#include "vector.hpp"
#include "rect.hpp"

namespace fp {
struct Fixed_Point;
}

using RectF = Rect<float>;
using RectI32 = Rect<int32_t>;
using Vec2I32 = Vector_2D<int32_t>;
using Vec2U32 = Vector_2D<uint32_t>;
using Vec2F = Vector_2D<float>;
using Vec4F = Vector_4D<float>;
using FP = fp::Fixed_Point;
using Vec2FP = Vector_2D<FP>;

struct Wrapper;
struct Window;
struct Renderer;

struct Vertex {
    float x;
    float y;
    float r;
    float g;
    float b;
    float a;
};

struct Texture_Vertex {
    float x;
    float y;
    float u;
    float v;
};

struct Text_Vertex {
    float x;
    float y;
    float r;
    float g;
    float b;
    float a;
    float u;
    float v;
};

struct Rect_Vertex {
    Vec2F position;
    Vec4F colour;
    Vec2F centre;
    Vec2F outer_dimensions;
    Vec2F inner_dimensions;
    Vec4F radius;
};

struct NV12_Render_State {
    Microsoft::WRL::ComPtr<ID3D12Resource> buffer; // Contains packed NV12 texture data.
    Microsoft::WRL::ComPtr<ID3D12Resource> texture;
    uint32_t uav_index;
    uint32_t srv_index;
    uint32_t width;
    uint32_t height;
    Renderer *renderer; // For reference counting. Assumes the renderer doesn't go out of scope before this does and that the renderer pointer is stable.
    RectF rect;
    NV12_Render_State(Microsoft::WRL::ComPtr<ID3D12Resource> buffer, Microsoft::WRL::ComPtr<ID3D12Resource> texture, uint32_t uav_index, uint32_t srv_index, uint32_t width, uint32_t height, Renderer *renderer);
    NV12_Render_State(const NV12_Render_State &other);
    NV12_Render_State(NV12_Render_State &&other);
    NV12_Render_State &operator=(NV12_Render_State &&other);
    ~NV12_Render_State();
    operator bool() const;
    std::array<Texture_Vertex, 6> get_vertices(uint32_t window_width, uint32_t window_height);
    void set_size(uint32_t new_width, uint32_t new_height);
    void set_position(int32_t x, int32_t y);
private:
    void copy(const NV12_Render_State &other);
    void check_coordinates(Vector_2D<float> top_left, Vector_2D<float> bottom_right) const;
};

template <typename... Ts>
struct Overloads : Ts... {
    using Ts::operator()...;
};