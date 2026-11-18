#include "renderer.hpp"

#include "../application/application.hpp"

#include "../lib/lib.hpp"

using Microsoft::WRL::ComPtr;

namespace renderer {

CBV_SRV_UAV_Heap_Reference::CBV_SRV_UAV_Heap_Reference(uint32_t index) : index(index) {}

Texture_Reference::Texture_Reference(uint32_t srv_index) noexcept : srv_index{ srv_index } {}

Texture_Reference::Texture_Reference() noexcept : srv_index{ UINT32_MAX } {}

Texture_Reference::operator bool() const {
    return srv_index != UINT32_MAX;
}

Resource::Resource(Microsoft::WRL::ComPtr<ID3D12Resource> &&resource) : resource(std::move(resource)) {}

Pending_Bitmap::Pending_Bitmap(std::vector<std::byte> &&buffer, Microsoft::WRL::ComPtr<ID3D12Resource> upload_buffer, ID3D12Resource *resource, uint32_t width, uint32_t height) : buffer(std::move(buffer)), upload_buffer(upload_buffer), resource(resource), width(width), height(height) {}

template <typename T>
void Vertices<T>::reset() {
    view = {};
    resource = nullptr;
}

template <typename T>
uint32_t Vertices<T>::view_size() const {
    if (view.SizeInBytes == 0) {
        return 0;
    }

    return view.SizeInBytes / view.StrideInBytes;
}

template <typename T>
uint32_t Vertices<T>::buffer_size() const {
    return static_cast<uint32_t>(buffer.size() * sizeof(T));
}

template <typename T, typename Vertex_State>
uint32_t Pipeline<T, Vertex_State>::vertex_size() const {
    static_assert(!std::same_as<T, std::monostate>);
    return sizeof(T);
}

Renderer::Font_State::Font_State(otf::Font &&font) : font{ std::move(font) } {}

Renderer::Draw_Text_State::Draw_Text_State(Font_State &font_state, Font_Format &font_format) : font_state{ font_state }, font_format{ font_format } {}

template <typename T>
void Renderer::upload_vertices(Pipeline<T> &pipeline) {
    if (pipeline.vertices.buffer.size() > 0) {
        UINT8 *buffer = nullptr;

        if (pipeline.vertices.buffer.size() > pipeline.vertices.view_size()) {
            if (pipeline.vertices.resource) {
                pipeline.vertices.resource = nullptr;
            }

            D3D12_RESOURCE_DESC desc = CD3DX12_RESOURCE_DESC::Buffer(pipeline.vertices.buffer_size());
            w32::hresult(device->CreateCommittedResource(&UPLOAD_HEAP_PROPERTIES, D3D12_HEAP_FLAG_NONE, &desc, D3D12_RESOURCE_STATE_GENERIC_READ, nullptr, IID_PPV_ARGS(&pipeline.vertices.resource)));

            pipeline.vertices.view.BufferLocation = pipeline.vertices.resource->GetGPUVirtualAddress();
            pipeline.vertices.view.StrideInBytes = pipeline.vertex_size();
            pipeline.vertices.view.SizeInBytes = pipeline.vertices.buffer_size();
        }

        CD3DX12_RANGE read_range(0, 0);
        w32::hresult(pipeline.vertices.resource->Map(0, &read_range, reinterpret_cast<void **>(&buffer)));
        std::memcpy(buffer, pipeline.vertices.buffer.data(), pipeline.vertices.buffer_size());
        pipeline.vertices.resource->Unmap(0, nullptr);
    } else {
        pipeline.vertices.reset();
    }
}

Renderer::Renderer(Wrapper *wrapper) {
    std::println("Initialising factory and adapter");

    {
        ComPtr<IDXGIFactory4> factory;
        {
            UINT factory_flags = 0;
#ifdef _DEBUG
            {
                ComPtr<ID3D12Debug> debug_controller;
                w32::hresult(D3D12GetDebugInterface(IID_PPV_ARGS(&debug_controller)));
                debug_controller->EnableDebugLayer();
                factory_flags |= DXGI_CREATE_FACTORY_DEBUG;
            }
#endif
            w32::hresult(CreateDXGIFactory2(factory_flags, IID_PPV_ARGS(&factory)));
        }

        ComPtr<IDXGIAdapter1> adapter;
        for (UINT adapter_index = 0;; adapter_index++) {
            HRESULT result = factory->EnumAdapters1(adapter_index, &adapter);
            if (SUCCEEDED(result)) {
                break;
            } else if (result != DXGI_ERROR_INVALID_CALL) {
                w32::hresult(result);
            }
        }

        w32::hresult(D3D12CreateDevice(adapter.Get(), D3D_FEATURE_LEVEL_11_0, IID_PPV_ARGS(&device)));

        rtv_descriptor_size = device->GetDescriptorHandleIncrementSize(D3D12_DESCRIPTOR_HEAP_TYPE_RTV);
        cbv_srv_uav_descriptor_size = device->GetDescriptorHandleIncrementSize(D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV);

        std::println("Initialising command queue");

        {
            D3D12_COMMAND_QUEUE_DESC queue_desc = {};
            queue_desc.Type = D3D12_COMMAND_LIST_TYPE_DIRECT;
            w32::hresult(device->CreateCommandQueue(&queue_desc, IID_PPV_ARGS(&command_queue)));
        }

        w32::hresult(device->CreateCommandAllocator(D3D12_COMMAND_LIST_TYPE_DIRECT, IID_PPV_ARGS(&command_allocator)));

        w32::hresult(device->CreateCommandList(0, D3D12_COMMAND_LIST_TYPE_DIRECT, command_allocator.Get(), nullptr, IID_PPV_ARGS(&graphics_command_list)));
        w32::hresult(graphics_command_list->Close());

        set_name(graphics_command_list, L"Graphics Command List");

        std::println("Initialising swap chain");

        DXGI_SWAP_CHAIN_DESC1 swap_chain_desc = {};
        swap_chain_desc.BufferCount = FRAME_COUNT;
        swap_chain_desc.Width = window_dimensions.x;
        swap_chain_desc.Height = window_dimensions.y;
        swap_chain_desc.Format = SWAP_CHAIN_FORMAT;
        swap_chain_desc.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
        swap_chain_desc.SwapEffect = DXGI_SWAP_EFFECT_FLIP_DISCARD;
        swap_chain_desc.Flags = DXGI_SWAP_CHAIN_FLAG_ALLOW_TEARING;
        swap_chain_desc.SampleDesc.Count = 1;
        swap_chain_desc.Scaling = DXGI_SCALING_NONE;

        ComPtr<IDXGISwapChain1> swap_chain_1;
        w32::hresult(factory->CreateSwapChainForHwnd(command_queue.Get(), wrapper->application.window.handle, &swap_chain_desc, nullptr, nullptr, &swap_chain_1));
        w32::hresult(swap_chain_1.As(&swap_chain));

        std::println("Creating descriptor heaps");

        {
            D3D12_DESCRIPTOR_HEAP_DESC desc = {};
            desc.Type = D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV;
            desc.NumDescriptors = 32767;
            desc.Flags = D3D12_DESCRIPTOR_HEAP_FLAG_SHADER_VISIBLE;
            device->CreateDescriptorHeap(&desc, IID_PPV_ARGS(&cbv_srv_uav_heap));

            set_name(cbv_srv_uav_heap, L"CBV/SRV/UAV Descriptor Heap");
        }

        {
            D3D12_DESCRIPTOR_HEAP_DESC desc = {};
            desc.Type = D3D12_DESCRIPTOR_HEAP_TYPE_RTV;
            desc.NumDescriptors = 32767;
            device->CreateDescriptorHeap(&desc, IID_PPV_ARGS(&rtv_heap));

            set_name(cbv_srv_uav_heap, L"RTV Descriptor Heap");
        }

        {
            D3D12_DESCRIPTOR_HEAP_DESC desc = {};
            desc.Type = D3D12_DESCRIPTOR_HEAP_TYPE_DSV;
            desc.NumDescriptors = 1;
            device->CreateDescriptorHeap(&desc, IID_PPV_ARGS(&dsv_heap));

            set_name(dsv_heap, L"DSV Descriptor Heap");
        }

        create_backbuffers();
        create_mask_resources();
    }

    w32::hresult(device->CreateFence(0, D3D12_FENCE_FLAG_NONE, IID_PPV_ARGS(&fence)));
    fence_value = 1;

    init_pipelines();
}

void Renderer::draw_nv12(NV12_Render_State *state, RectF rect) {
    if (!*state) {
        throw std::runtime_error("Invalid NV12 state");
    }
    texture_pipeline.vertices.buffer.append_range(state->get_vertices(window_dimensions, rect));
    drawables.push_back(state);
}

void Renderer::draw_texture(uint32_t srv_index, Vec4F colour, RectI32 rect) {
    float left = x_ndc(window_dimensions.x, static_cast<float>(rect.left));
    float right = x_ndc(window_dimensions.x, static_cast<float>(rect.right));
    float top = y_ndc(window_dimensions.y, static_cast<float>(rect.top));
    float bottom = y_ndc(window_dimensions.y, static_cast<float>(rect.bottom));
    std::array<Text_Vertex, 6> vertices = text_vertices(left, top, right, bottom, colour.x, colour.y, colour.z, colour.w, srv_index);
    text_pipeline.vertices.buffer.append_range(vertices);

    if (!drawables.empty() && std::holds_alternative<Text_Drawable>(drawables.back())) {
        Text_Drawable &d = std::get<Text_Drawable>(drawables.back());
        d.vertex_count += 6;
    } else {
        drawables.push_back(Text_Drawable{});
    }
}

void Renderer::draw_triangle(Vec2F first_point, Vec2F second_point, Vec2F third_point, Vec4F colour) {
    Vec2F p0 = point_ndc(window_dimensions.x, window_dimensions.y, first_point);
    Vec2F p1 = point_ndc(window_dimensions.x, window_dimensions.y, second_point);
    Vec2F p2 = point_ndc(window_dimensions.x, window_dimensions.y, third_point);
    std::array<Vertex, 3> vertices = { {
        { p0.x, p0.y, colour.x, colour.y, colour.z, colour.w },
        { p1.x, p1.y, colour.x, colour.y, colour.z, colour.w },
        { p2.x, p2.y, colour.x, colour.y, colour.z, colour.w },
    } };
    triangle_pipeline.vertices.buffer.append_range(vertices);
    if (!drawables.empty() && std::holds_alternative<Triangle_Drawable>(drawables.back())) {
        Triangle_Drawable &t = std::get<Triangle_Drawable>(drawables.back());
        t.vertex_count += static_cast<uint32_t>(vertices.size());
    } else {
        drawables.push_back(Triangle_Drawable{});
    }
}

void Renderer::draw_rounded_rect(RectF rect, Vec4F colour, uint32_t thickness, Vec4F radius) {
    Vec2F dimensions{ rect.width() / 2.0f, rect.height() / 2.0f };
    Vec2F centre{ (rect.left + rect.right) / 2.0f, (rect.top + rect.bottom) / 2.0f };
    std::array<Rect_Vertex, 6> vertices = { {
        { { rect.left, rect.bottom }, colour, centre, dimensions, static_cast<float>(thickness), radius },
        { { rect.left, rect.top }, colour, centre, dimensions, static_cast<float>(thickness), radius },
        { { rect.right, rect.top }, colour, centre, dimensions, static_cast<float>(thickness), radius },
        { { rect.left, rect.bottom }, colour, centre, dimensions, static_cast<float>(thickness), radius },
        { { rect.right, rect.top }, colour, centre, dimensions, static_cast<float>(thickness), radius },
        { { rect.right, rect.bottom }, colour, centre, dimensions, static_cast<float>(thickness), radius },
    } };
    rect_pipeline.vertices.buffer.append_range(vertices);
    if (!drawables.empty() && std::holds_alternative<Rect_Drawable>(drawables.back())) {
        Rect_Drawable &r = std::get<Rect_Drawable>(drawables.back());
        r.vertex_count += static_cast<uint32_t>(vertices.size());
    } else {
        drawables.push_back(Rect_Drawable{});
    }
}

void Renderer::fill_rounded_rect(RectF rect, Vec4F colour, Vec4F radius) {
    Vec2F dimensions{ rect.width() / 2.0f, rect.height() / 2.0f };
    Vec2F centre{ (rect.left + rect.right) / 2.0f, (rect.top + rect.bottom) / 2.0f };
    std::array<Filled_Rect_Vertex, 6> vertices = { {
        { { rect.left, rect.bottom }, colour, centre, dimensions, radius },
        { { rect.left, rect.top }, colour, centre, dimensions, radius },
        { { rect.right, rect.top }, colour, centre, dimensions, radius },
        { { rect.left, rect.bottom }, colour, centre, dimensions, radius },
        { { rect.right, rect.top }, colour, centre, dimensions, radius },
        { { rect.right, rect.bottom }, colour, centre, dimensions, radius },
    } };
    filled_rect_pipeline.vertices.buffer.append_range(vertices);
    if (!drawables.empty() && std::holds_alternative<Filled_Rect_Drawable>(drawables.back())) {
        Filled_Rect_Drawable &r = std::get<Filled_Rect_Drawable>(drawables.back());
        r.vertex_count += static_cast<uint32_t>(vertices.size());
    } else {
        drawables.push_back(Filled_Rect_Drawable{});
    }
}

void Renderer::update_dimensions(uint32_t width, uint32_t height) {
    bool dimensions_changed = (window_dimensions.x != width) || (window_dimensions.y != height);
    if (!dimensions_changed) {
        return;
    }

    bool dimensions_valid = (width > 0) && (height > 0);
    if (!dimensions_valid) {
        return;
    }

    window_dimensions = { width, height };

    viewport = CD3DX12_VIEWPORT(0.0f, 0.0f, static_cast<float>(window_dimensions.x), static_cast<float>(window_dimensions.y));
    scissor = { 0, 0, static_cast<long>(window_dimensions.x), static_cast<long>(window_dimensions.y) };

    for (auto &backbuffer : backbuffers) {
        backbuffer = nullptr;
    }

    w32::hresult(swap_chain->ResizeBuffers(FRAME_COUNT, window_dimensions.x, window_dimensions.y, SWAP_CHAIN_FORMAT, DXGI_SWAP_CHAIN_FLAG_ALLOW_TEARING));
    create_backbuffers();
    create_mask_resources();

    frame_index = swap_chain->GetCurrentBackBufferIndex();
}

void Renderer::update() {
    upload_vertices(triangle_pipeline);
    upload_vertices(texture_pipeline);
    upload_vertices(rect_pipeline);
    upload_vertices(filled_rect_pipeline);
    upload_vertices(text_pipeline);
}

void Renderer::create_backbuffers() {
    for (unsigned i = 0; i < FRAME_COUNT; i++) {
        D3D12_CPU_DESCRIPTOR_HANDLE rtv_handle = CD3DX12_CPU_DESCRIPTOR_HANDLE(rtv_heap->GetCPUDescriptorHandleForHeapStart(), i, rtv_descriptor_size);
        w32::hresult(swap_chain->GetBuffer(i, IID_PPV_ARGS(&backbuffers[i])));
        device->CreateRenderTargetView(backbuffers[i].Get(), nullptr, rtv_handle);
    }
}

void Renderer::create_depth_stencil_buffer() {
    static constexpr DXGI_FORMAT FORMAT = DXGI_FORMAT_D24_UNORM_S8_UINT;
    D3D12_RESOURCE_DESC desc = CD3DX12_RESOURCE_DESC::Tex2D(FORMAT, window_dimensions.x, window_dimensions.y);
    desc.Flags = D3D12_RESOURCE_FLAG_ALLOW_DEPTH_STENCIL;
    w32::hresult(device->CreateCommittedResource(&DEFAULT_HEAP_PROPERTIES, D3D12_HEAP_FLAG_NONE, &desc, D3D12_RESOURCE_STATE_DEPTH_WRITE, nullptr, IID_PPV_ARGS(&depth_stencil_buffer)));

    D3D12_DEPTH_STENCIL_VIEW_DESC view_desc{};
    view_desc.Format = FORMAT;
    view_desc.ViewDimension = D3D12_DSV_DIMENSION_TEXTURE2D;
    device->CreateDepthStencilView(depth_stencil_buffer.Get(), &view_desc, CD3DX12_CPU_DESCRIPTOR_HANDLE(dsv_heap->GetCPUDescriptorHandleForHeapStart()));
}

Mask_Resource Renderer::create_mask_resource(uint32_t previous_srv_index, uint32_t rtv_index, const D3D12_CLEAR_VALUE &clear_value) {
    decrement_cbv_srv_uav_heap_reference(previous_srv_index);

    const D3D12_RESOURCE_DESC resource_desc = CD3DX12_RESOURCE_DESC::Tex2D(SWAP_CHAIN_FORMAT, window_dimensions.x, window_dimensions.y, 1, 0, 1, 0, D3D12_RESOURCE_FLAG_ALLOW_RENDER_TARGET);
    const D3D12_SHADER_RESOURCE_VIEW_DESC srv_desc{
        .Format = resource_desc.Format,
        .ViewDimension = D3D12_SRV_DIMENSION_TEXTURE2D,
        .Shader4ComponentMapping = D3D12_DEFAULT_SHADER_4_COMPONENT_MAPPING,
        .Texture2D = {
            .MipLevels = 1,
        },
    };

    const uint32_t srv_index = allocate_cbv_srv_uav_heap_index();
    increment_cbv_srv_uav_heap_reference(srv_index);

    ComPtr<ID3D12Resource> resource;
    w32::hresult(device->CreateCommittedResource(&DEFAULT_HEAP_PROPERTIES, D3D12_HEAP_FLAG_NONE, &resource_desc, D3D12_RESOURCE_STATE_ALL_SHADER_RESOURCE, &clear_value, IID_PPV_ARGS(&resource)));

    auto srv_handle = CD3DX12_CPU_DESCRIPTOR_HANDLE(cbv_srv_uav_heap->GetCPUDescriptorHandleForHeapStart(), srv_index, cbv_srv_uav_descriptor_size);
    device->CreateShaderResourceView(resource.Get(), &srv_desc, srv_handle);

    auto rtv_handle = CD3DX12_CPU_DESCRIPTOR_HANDLE(rtv_heap->GetCPUDescriptorHandleForHeapStart(), rtv_index, rtv_descriptor_size);
    device->CreateRenderTargetView(resource.Get(), nullptr, rtv_handle);

    return Mask_Resource{ std::move(resource), srv_index, rtv_index };
}

void Renderer::create_mask_resources() {
    constexpr D3D12_CLEAR_VALUE CLEAR_VALUE_WHITE{
        .Format = SWAP_CHAIN_FORMAT,
        .Color = { 1.0f, 1.0f, 1.0f, 1.0f },
    };

    constexpr D3D12_CLEAR_VALUE CLEAR_VALUE_TRANSPARENT{
        .Format = SWAP_CHAIN_FORMAT,
        .Color = { 0.0f, 0.0f, 0.0f, 0.0f },
    };

    mask_resource = create_mask_resource(mask_resource.srv_index, MASK_RTV_INDEX, CLEAR_VALUE_TRANSPARENT);
    set_name(mask_resource.resource, "Mask");
    mask_placeholder_resource = create_mask_resource(mask_placeholder_resource.srv_index, MASK_PLACEHOLDER_RTV_INDEX, CLEAR_VALUE_WHITE);
    set_name(mask_placeholder_resource.resource, "Mask Placeholder");
}

uint32_t Renderer::allocate_cbv_srv_uav_heap_index() {
    std::scoped_lock lock(cbv_srv_uav_heap_index_mutex);

    uint32_t index = 0;
    for (auto it = cbv_srv_uav_heap_references.begin();
        it != cbv_srv_uav_heap_references.end();
        ++it, index++) {
        auto &reference = *it;
        if (reference.index != index) {
            cbv_srv_uav_heap_references.emplace_back(index);

            std::println("Allocating CBV/SRV/UAV heap index {}", index);

            return index;
        }
    }

    std::println("Allocating CBV/SRV/UAV heap index {}", index);

    cbv_srv_uav_heap_references.emplace_back(index);
    return index;
}

void Renderer::increment_cbv_srv_uav_heap_reference(uint32_t index) {
    std::scoped_lock lock(cbv_srv_uav_heap_index_mutex);

    auto it = std::ranges::find(cbv_srv_uav_heap_references, index, &CBV_SRV_UAV_Heap_Reference::index);
    if (it == cbv_srv_uav_heap_references.end()) {
        throw std::runtime_error("Unexpected missing reference");
    }
    auto &reference = *it;

    std::println("Incrementing CBV/SRV/UAV heap index {} reference count", reference.index);

    reference.reference_count++;
}

void Renderer::decrement_cbv_srv_uav_heap_reference(uint32_t index) {
    std::scoped_lock lock(cbv_srv_uav_heap_index_mutex);

    if (index == UINT32_MAX) {
        return;
    }

    auto it = std::ranges::find(cbv_srv_uav_heap_references, index, &CBV_SRV_UAV_Heap_Reference::index);
    if (it == cbv_srv_uav_heap_references.end()) {
        throw std::runtime_error("Unexpected missing reference");
    }

    auto &reference = *it;

    std::println("Decrementing CBV/SRV/UAV heap index {} reference count", reference.index);

    reference.reference_count--;

    if (reference.reference_count == 0) {
        std::println("Deallocating CBV/SRV/UAV heap index {}", reference.index);

        cbv_srv_uav_heap_references.erase(it);
    }
}

void Renderer::upload_pending_bitmaps() {
    for (Pending_Bitmap &bitmap : pending_bitmaps) {
        D3D12_SUBRESOURCE_DATA subresource_data = {};
        subresource_data.pData = bitmap.buffer.data();
        subresource_data.RowPitch = bitmap.width;
        subresource_data.SlicePitch = bitmap.width * bitmap.height;
        UpdateSubresources<1>(graphics_command_list.Get(), bitmap.resource, bitmap.upload_buffer.Get(), 0, 0, 1, &subresource_data);

        auto barrier = CD3DX12_RESOURCE_BARRIER::Transition(bitmap.resource, D3D12_RESOURCE_STATE_COPY_DEST, D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE | D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE);
        graphics_command_list->ResourceBarrier(1, &barrier);
    }
}

[[nodiscard]] Texture_Reference Renderer::upload_bitmap(std::vector<std::byte> &&data, uint32_t bitmap_width, uint32_t bitmap_height) {
    ComPtr<ID3D12Resource> resource_handle;
    uint32_t srv_index = allocate_cbv_srv_uav_heap_index();
    D3D12_RESOURCE_DESC texture_desc = CD3DX12_RESOURCE_DESC::Tex2D(DXGI_FORMAT_R8_UNORM, bitmap_width, bitmap_height);
    w32::hresult(device->CreateCommittedResource(&DEFAULT_HEAP_PROPERTIES, D3D12_HEAP_FLAG_NONE, &texture_desc, D3D12_RESOURCE_STATE_COPY_DEST, nullptr, IID_PPV_ARGS(&resource_handle)));
    set_name(resource_handle, std::format("Bitmap (SRV index: {})", srv_index));

    D3D12_SHADER_RESOURCE_VIEW_DESC srv_desc = {};
    srv_desc.Format = texture_desc.Format;
    srv_desc.ViewDimension = D3D12_SRV_DIMENSION_TEXTURE2D;
    srv_desc.Shader4ComponentMapping = D3D12_DEFAULT_SHADER_4_COMPONENT_MAPPING;
    srv_desc.Texture2D = { .MipLevels = 1 };
    auto handle = CD3DX12_CPU_DESCRIPTOR_HANDLE(cbv_srv_uav_heap->GetCPUDescriptorHandleForHeapStart(), srv_index, cbv_srv_uav_descriptor_size);
    device->CreateShaderResourceView(resource_handle.Get(), &srv_desc, handle);

    ComPtr<ID3D12Resource> upload_buffer;
    {
        UINT64 size = GetRequiredIntermediateSize(resource_handle.Get(), 0, 1);
        auto desc = CD3DX12_RESOURCE_DESC::Buffer(size);
        w32::hresult(device->CreateCommittedResource(&UPLOAD_HEAP_PROPERTIES, D3D12_HEAP_FLAG_NONE, &desc, D3D12_RESOURCE_STATE_GENERIC_READ, nullptr, IID_PPV_ARGS(&upload_buffer)));
        set_name(upload_buffer, std::format("Texture Upload Buffer (for Bitmap with SRV index: {})", srv_index));
    }

    pending_bitmaps.emplace_back(std::move(data), upload_buffer, resource_handle.Get(), bitmap_width, bitmap_height);
    Resource resource{ std::move(resource_handle) };
    resource.srv_index = srv_index;
    resources.push_back(std::move(resource));
    return Texture_Reference{ srv_index };
}

void Renderer::draw_rect(RectF rect, Vec4F colour) {
    Vec2F p0{ static_cast<float>(rect.left), static_cast<float>(rect.bottom) };
    Vec2F p1{ static_cast<float>(rect.left), static_cast<float>(rect.top) };
    Vec2F p2{ static_cast<float>(rect.right), static_cast<float>(rect.top) };
    Vec2F p3{ static_cast<float>(rect.left), static_cast<float>(rect.bottom) };
    Vec2F p4{ static_cast<float>(rect.right), static_cast<float>(rect.top) };
    Vec2F p5{ static_cast<float>(rect.right), static_cast<float>(rect.bottom) };
    draw_triangle(p0, p1, p2, colour);
    draw_triangle(p3, p4, p5, colour);
}

void Renderer::enable_mask() {
    drawables.push_back(Enable_Mask{});
}

void Renderer::disable_mask() {
    drawables.push_back(Disable_Mask{});
}

void Renderer::clear_mask() {
    drawables.push_back(Clear_Mask{});
}

void Renderer::target_mask() {
    drawables.push_back(Target_Mask{});
}

void Renderer::untarget_mask() {
    drawables.push_back(Untarget_Mask{});
}

}