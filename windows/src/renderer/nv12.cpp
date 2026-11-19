#include "renderer.hpp"

using Microsoft::WRL::ComPtr;

static size_t get_nv12_texture_size(Vec2U32 texture_dimensions) {
    size_t before_division = texture_dimensions.x * texture_dimensions.y * 3;
    if ((before_division % 2) != 0) {
        throw std::runtime_error("Invalid NV12 texture size");
    }
    size_t after_division = before_division / 2;
    return after_division;
}

namespace renderer {

NV12_Render_State::NV12_Render_State(
    ComPtr<ID3D12Resource> &&buffer,
    ComPtr<ID3D12Resource> &&texture,
    Heap_Reference &&srv,
    Heap_Reference &&uav,
    Vec2U32 dimensions,
    Renderer *renderer) :
    buffer{ std::move(buffer) },
    texture{ std::move(texture) },
    srv{ std::move(srv) },
    uav{ std::move(uav) },
    dimensions{ dimensions },
    renderer{ renderer } {}

NV12_Render_State::operator bool() const {
    return texture != nullptr;
}

uint32_t NV12_Render_State::get_width(uint32_t available_height) const {
    return (available_height * dimensions.x) / dimensions.y;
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

[[nodiscard]] NV12_Render_State Renderer::create_nv12_render_state(Vec2U32 texture_dimensions) {
    size_t size = get_nv12_texture_size(texture_dimensions);
    ComPtr<ID3D12Resource> buffer;
    ComPtr<ID3D12Resource> texture;
    Heap_Reference uav = cbv_srv_uav_heap.get_reference();
    Heap_Reference srv = cbv_srv_uav_heap.get_reference();
    {
        D3D12_RESOURCE_DESC desc = CD3DX12_RESOURCE_DESC::Buffer(size);
        w32::hresult(device->CreateCommittedResource(&UPLOAD_HEAP_PROPERTIES, D3D12_HEAP_FLAG_NONE, &desc, D3D12_RESOURCE_STATE_GENERIC_READ, nullptr, IID_PPV_ARGS(&buffer)));
    }
    {
        D3D12_RESOURCE_DESC desc = CD3DX12_RESOURCE_DESC::Tex2D(DXGI_FORMAT_R8G8B8A8_UNORM, texture_dimensions.x, texture_dimensions.y, 1, 1, 1, 0, D3D12_RESOURCE_FLAG_ALLOW_UNORDERED_ACCESS);
        w32::hresult(device->CreateCommittedResource(&DEFAULT_HEAP_PROPERTIES, D3D12_HEAP_FLAG_NONE, &desc, D3D12_RESOURCE_STATE_ALL_SHADER_RESOURCE, nullptr, IID_PPV_ARGS(&texture)));
    }
    {
        auto uav_desc = CD3DX12_UNORDERED_ACCESS_VIEW_DESC::Tex2D(DXGI_FORMAT_R8G8B8A8_UNORM);
        auto uav_handle = CD3DX12_CPU_DESCRIPTOR_HANDLE(cbv_srv_uav_heap.resource->GetCPUDescriptorHandleForHeapStart(), uav.index(), cbv_srv_uav_descriptor_size);
        device->CreateUnorderedAccessView(texture.Get(), nullptr, &uav_desc, uav_handle);
    }
    {
        auto srv_desc = CD3DX12_SHADER_RESOURCE_VIEW_DESC::Tex2D(DXGI_FORMAT_R8G8B8A8_UNORM);
        auto srv_handle = CD3DX12_CPU_DESCRIPTOR_HANDLE(cbv_srv_uav_heap.resource->GetCPUDescriptorHandleForHeapStart(), srv.index(), cbv_srv_uav_descriptor_size);
        device->CreateShaderResourceView(texture.Get(), &srv_desc, srv_handle);
    }

    std::println("Returning render state");

    return NV12_Render_State{ std::move(buffer), std::move(texture), std::move(srv), std::move(uav), texture_dimensions, this };
}

void Renderer::destroy_nv12_render_state(NV12_Render_State &&render_state_) {
    cbv_srv_uav_heap.destroy_reference(std::move(render_state_.srv));
    cbv_srv_uav_heap.destroy_reference(std::move(render_state_.uav));
}

}