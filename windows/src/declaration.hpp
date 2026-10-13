#pragma once

struct Wrapper;
struct Window;
struct Renderer;

struct NV12_Render_State {
    Microsoft::WRL::ComPtr<ID3D12Resource> buffer; // Contains packed NV12 texture data.
    Microsoft::WRL::ComPtr<ID3D12Resource> texture;
    uint32_t uav_index;
    uint32_t srv_index;
    uint32_t width;
    uint32_t height;
    Renderer *renderer; // For reference counting. Assumes the renderer doesn't go out of scope before this does and that the renderer pointer is stable.

    NV12_Render_State(
        Microsoft::WRL::ComPtr<ID3D12Resource> buffer,
        Microsoft::WRL::ComPtr<ID3D12Resource> texture,
        uint32_t uav_index,
        uint32_t srv_index,
        uint32_t width,
        uint32_t height,
        Renderer *renderer);
    NV12_Render_State(const NV12_Render_State &other);
    NV12_Render_State(NV12_Render_State &&other);
    NV12_Render_State &operator=(NV12_Render_State &&other);
    ~NV12_Render_State();

    float aspect_ratio() const {
        return static_cast<float>(width) / height;
    }
};