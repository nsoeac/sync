#pragma once

struct Wrapper;
struct Window;

struct NV12_Render_State {
    Microsoft::WRL::ComPtr<ID3D12Resource> buffer; // Contains packed NV12 texture data.
    Microsoft::WRL::ComPtr<ID3D12Resource> texture;
    uint32_t uav_index;
    uint32_t srv_index;
    uint32_t width;
    uint32_t height;

    NV12_Render_State(
        Microsoft::WRL::ComPtr<ID3D12Resource> buffer,
        Microsoft::WRL::ComPtr<ID3D12Resource> texture,
        uint32_t uav_index,
        uint32_t srv_index,
        uint32_t width,
        uint32_t height) :
        buffer(buffer),
        texture(texture),
        uav_index(uav_index),
        srv_index(srv_index),
        width(width),
        height(height) {}
};