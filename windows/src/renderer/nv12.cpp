#include "renderer.hpp"

using Microsoft::WRL::ComPtr;

namespace renderer {

NV12_Render_State::NV12_Render_State(
    ComPtr<ID3D12Resource> buffer,
    ComPtr<ID3D12Resource> texture,
    uint32_t uav_index,
    uint32_t srv_index,
    uint32_t width,
    uint32_t height,
    Renderer *renderer) :
    buffer{ buffer },
    texture{ texture },
    uav_index{ uav_index },
    srv_index{ srv_index },
    width{ width },
    height{ height },
    renderer{ renderer } {
    renderer->increment_cbv_srv_uav_heap_reference(srv_index);
    renderer->increment_cbv_srv_uav_heap_reference(uav_index);
}

NV12_Render_State::NV12_Render_State(const NV12_Render_State &other) {
    copy(other);
}

void NV12_Render_State::copy(const NV12_Render_State &other) {
    buffer = other.buffer;
    texture = other.texture;
    uav_index = other.uav_index;
    srv_index = other.srv_index;
    width = other.width;
    height = other.height;
    renderer = other.renderer;
}

NV12_Render_State::NV12_Render_State(NV12_Render_State &&other) {
    copy(other);
}

NV12_Render_State &NV12_Render_State::operator=(NV12_Render_State &&other) {
    if (srv_index != other.srv_index) {
        assert(uav_index != other.uav_index);
        renderer->decrement_cbv_srv_uav_heap_reference(srv_index);
        renderer->decrement_cbv_srv_uav_heap_reference(uav_index);
    }

    copy(other);
    renderer->increment_cbv_srv_uav_heap_reference(srv_index);
    renderer->increment_cbv_srv_uav_heap_reference(uav_index);
    return *this;
}

NV12_Render_State::~NV12_Render_State() {
    renderer->decrement_cbv_srv_uav_heap_reference(srv_index);
    renderer->decrement_cbv_srv_uav_heap_reference(uav_index);
}

NV12_Render_State::operator bool() const {
    return texture != nullptr;
}

uint32_t NV12_Render_State::get_width(uint32_t available_height) const {
    return (available_height * width) / height;
}

std::array<Texture_Vertex, 6> NV12_Render_State::get_vertices(Vec2U32 window_dimensions, RectF rect) {
    float left = x_ndc(window_dimensions.x, rect.left);
    float top = y_ndc(window_dimensions.y, rect.top);
    float right = x_ndc(window_dimensions.x, rect.right);
    float bottom = y_ndc(window_dimensions.y, rect.bottom);
    check_coordinates({ left, top }, { right, bottom });
    std::array<Texture_Vertex, 6> vertices = texture_vertices(left, top, right, bottom);
    return vertices;
}

void NV12_Render_State::check_coordinates(Vector_2D<float> top_left, Vector_2D<float> bottom_right) {
    if ((top_left.x > 1.0f) || (top_left.y < -1.0f) || (bottom_right.x < -1.0f) || (bottom_right.y > 1.0f)) {
        throw std::runtime_error("Invalid position (out of bounds)");
    }

    if ((top_left.x >= bottom_right.x) || (top_left.y <= bottom_right.y)) {
        throw std::runtime_error("Invalid position (flipped or zero)");
    }
}

[[nodiscard]] NV12_Render_State Renderer::create_nv12_render_state(uint32_t texture_width, uint32_t texture_height) {
    size_t size = get_nv12_texture_size(texture_width, texture_height);
    ComPtr<ID3D12Resource> buffer;
    ComPtr<ID3D12Resource> texture;
    uint32_t uav_index = allocate_cbv_srv_uav_heap_index();
    uint32_t srv_index = allocate_cbv_srv_uav_heap_index();
    {
        D3D12_RESOURCE_DESC desc = CD3DX12_RESOURCE_DESC::Buffer(size);
        w32::hresult(device->CreateCommittedResource(&UPLOAD_HEAP_PROPERTIES, D3D12_HEAP_FLAG_NONE, &desc, D3D12_RESOURCE_STATE_GENERIC_READ, nullptr, IID_PPV_ARGS(&buffer)));
    }
    {
        D3D12_RESOURCE_DESC desc = CD3DX12_RESOURCE_DESC::Tex2D(DXGI_FORMAT_R8G8B8A8_UNORM, texture_width, texture_height, 1, 1, 1, 0, D3D12_RESOURCE_FLAG_ALLOW_UNORDERED_ACCESS);
        w32::hresult(device->CreateCommittedResource(&DEFAULT_HEAP_PROPERTIES, D3D12_HEAP_FLAG_NONE, &desc, D3D12_RESOURCE_STATE_ALL_SHADER_RESOURCE, nullptr, IID_PPV_ARGS(&texture)));
    }
    {
        auto uav_desc = CD3DX12_UNORDERED_ACCESS_VIEW_DESC::Tex2D(DXGI_FORMAT_R8G8B8A8_UNORM);
        auto uav_handle = CD3DX12_CPU_DESCRIPTOR_HANDLE(cbv_srv_uav_heap->GetCPUDescriptorHandleForHeapStart(), uav_index, cbv_srv_uav_descriptor_size);
        device->CreateUnorderedAccessView(texture.Get(), nullptr, &uav_desc, uav_handle);
    }
    {
        auto srv_desc = CD3DX12_SHADER_RESOURCE_VIEW_DESC::Tex2D(DXGI_FORMAT_R8G8B8A8_UNORM);
        auto srv_handle = CD3DX12_CPU_DESCRIPTOR_HANDLE(cbv_srv_uav_heap->GetCPUDescriptorHandleForHeapStart(), srv_index, cbv_srv_uav_descriptor_size);
        device->CreateShaderResourceView(texture.Get(), &srv_desc, srv_handle);
    }

    std::println("Returning render state");

    return NV12_Render_State{ buffer, texture, uav_index, srv_index, texture_width, texture_height, this };
}

}