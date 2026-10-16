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
    int32_t position_x = 0;
    int32_t position_y = 0;
    uint32_t display_width;
    uint32_t display_height;
    NV12_Render_State(Microsoft::WRL::ComPtr<ID3D12Resource> buffer, Microsoft::WRL::ComPtr<ID3D12Resource> texture, uint32_t uav_index, uint32_t srv_index, uint32_t width, uint32_t height, Renderer *renderer);
    NV12_Render_State(const NV12_Render_State &other);
    NV12_Render_State(NV12_Render_State &&other);
    NV12_Render_State &operator=(NV12_Render_State &&other);
    ~NV12_Render_State();
    std::array<Vertex, 6> get_vertices(uint32_t window_width, uint32_t window_height);
    void set_size(uint32_t new_width, uint32_t new_height);
    void set_position(int32_t x, int32_t y);
private:
    float get_aspect_ratio() const;
    void check_coordinates(Vector_2D<float> top_left, Vector_2D<float> bottom_right) const;
};