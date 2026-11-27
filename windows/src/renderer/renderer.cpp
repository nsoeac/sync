#include "renderer.hpp"

#include "../application/application.hpp"

#include "../lib/lib.hpp"

using Microsoft::WRL::ComPtr;

namespace renderer {

// So we can keep a pointer to it in NV12_Render_State and free the references and so we can destroy other references later on.
static_assert(!std::movable<Renderer>);

Heap_Reference::Heap_Reference(Heap_Reference &&other) : index_{ other.index_ } {
    other.index_ = UINT32_MAX;
}

Heap_Reference &Heap_Reference::operator=(Heap_Reference &&other) {
    if (index_ == UINT32_MAX) {
        std::swap(index_, other.index_);
        return *this;
    } else {
        if (other.index_ != UINT32_MAX) {
            print_error("Did not free heap reference {} before replacing it with {}", index_, other.index_);
        } else {
            print_error("Did not free heap reference {} before replacing it with an invalid reference", index_);
        }
        throw std::runtime_error("Invalid move");
    }
}

Heap_Reference::~Heap_Reference() {
    if (index_ != UINT32_MAX) {
        print_warn("Heap reference leaked: {}", index_);
    }

    index_ = UINT32_MAX;
}

uint32_t Heap_Reference::index() const {
    return index_;
}

Heap_Reference::Heap_Reference(uint32_t index) : index_{ index } {}

Heap_Reference::Heap_Reference(const Heap_Reference &other) : index_{ other.index_ } {}

[[nodiscard]] Heap_Reference Heap::get_reference() {
    std::scoped_lock lock{ mutex };

    if (free_indices.empty()) {
        // The next index is just the size of the references array before this reference.

        uint32_t index = static_cast<uint32_t>(references.size());
        references.emplace_back();
        return Heap_Reference{ index };
    } else {
        uint32_t index = free_indices.back();
        free_indices.pop_back();

        Reference &reference = references[index];
        assert(reference.count == 0);
        reference.count = 1;

        return Heap_Reference{ index };
    }
}

[[nodiscard]] Heap_Reference Heap::duplicate_reference(const Heap_Reference &reference) {
    if (reference.index_ == UINT32_MAX) {
        return {};
    }

    std::scoped_lock lock{ mutex };

    Reference &internal_reference = references[reference.index_];
    assert(internal_reference.count > 0);

    internal_reference.count += 1;

    return Heap_Reference{ reference };
}

void Heap::destroy_reference(Heap_Reference &&reference) {
    if (reference.index_ == UINT32_MAX) {
        return;
    }

    std::scoped_lock lock{ mutex };
    assert(reference.index_ < references.size());

    Reference &internal_reference = references[reference.index_];
    if (internal_reference.count == 0) {
        print_error("Invalid attempt to destroy reference {} which has already been deallocated", reference.index_);
        throw std::runtime_error("Invalid reference");
    }

    internal_reference.count -= 1;
    if (internal_reference.count == 0) {
        free_indices.push_back(reference.index_);
    }

    reference.index_ = UINT32_MAX;
}

Texture_Reference::Texture_Reference(Heap_Reference &&srv) noexcept : srv{ std::move(srv) } {}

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

Renderer::Renderer(HWND window_handle) {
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
        w32::hresult(factory->CreateSwapChainForHwnd(command_queue.Get(), window_handle, &swap_chain_desc, nullptr, nullptr, &swap_chain_1));
        w32::hresult(swap_chain_1.As(&swap_chain));

        std::println("Creating descriptor heaps");

        {
            D3D12_DESCRIPTOR_HEAP_DESC desc = {};
            desc.Type = D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV;
            desc.NumDescriptors = 32767;
            desc.Flags = D3D12_DESCRIPTOR_HEAP_FLAG_SHADER_VISIBLE;
            device->CreateDescriptorHeap(&desc, IID_PPV_ARGS(&cbv_srv_uav_heap.resource));

            set_name(cbv_srv_uav_heap.resource, L"CBV/SRV/UAV Descriptor Heap");
        }

        {
            D3D12_DESCRIPTOR_HEAP_DESC desc = {};
            desc.Type = D3D12_DESCRIPTOR_HEAP_TYPE_RTV;
            desc.NumDescriptors = 32767;
            device->CreateDescriptorHeap(&desc, IID_PPV_ARGS(&rtv_heap));

            set_name(rtv_heap, L"RTV Descriptor Heap");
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

std::array<Texture_Vertex, 6> Renderer::nv12_vertices(RectF rect) const {
    RectF ndcs = rect_ndcs(rect);

    if ((ndcs.left > 1.0f) || (ndcs.top < -1.0f) || (ndcs.right < -1.0f) || (ndcs.bottom > 1.0f)) {
        throw std::runtime_error("Invalid position (out of bounds)");
    }

    if ((ndcs.left >= ndcs.right) || (ndcs.top <= ndcs.bottom)) {
        throw std::runtime_error("Invalid position (flipped or zero)");
    }

    std::array<Texture_Vertex, 6> vertices = texture_vertices(ndcs);
    return vertices;
}

void Renderer::draw_nv12(NV12_Render_State *state, RectF rect) {
    texture_pipeline.vertices.buffer.append_range(nv12_vertices(rect));
    drawables.push_back(state);
}

void Renderer::draw_texture(uint32_t srv_index, Vec4F colour, RectI32 rect) {
    RectF ndcs = rect_ndcs(cast<float>(rect));
    std::array<Text_Vertex, 6> vertices = text_vertices(ndcs, colour, srv_index);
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

Mask_Resource Renderer::create_mask_resource(uint32_t rtv_index, const D3D12_CLEAR_VALUE &clear_value) {
    const D3D12_RESOURCE_DESC resource_desc = CD3DX12_RESOURCE_DESC::Tex2D(SWAP_CHAIN_FORMAT, window_dimensions.x, window_dimensions.y, 1, 0, 1, 0, D3D12_RESOURCE_FLAG_ALLOW_RENDER_TARGET);
    const D3D12_SHADER_RESOURCE_VIEW_DESC srv_desc{
        .Format = resource_desc.Format,
        .ViewDimension = D3D12_SRV_DIMENSION_TEXTURE2D,
        .Shader4ComponentMapping = D3D12_DEFAULT_SHADER_4_COMPONENT_MAPPING,
        .Texture2D = {
            .MipLevels = 1,
        },
    };

    Heap_Reference srv = cbv_srv_uav_heap.get_reference();

    ComPtr<ID3D12Resource> resource;
    w32::hresult(device->CreateCommittedResource(&DEFAULT_HEAP_PROPERTIES, D3D12_HEAP_FLAG_NONE, &resource_desc, D3D12_RESOURCE_STATE_ALL_SHADER_RESOURCE, &clear_value, IID_PPV_ARGS(&resource)));

    auto srv_handle = CD3DX12_CPU_DESCRIPTOR_HANDLE(cbv_srv_uav_heap.resource->GetCPUDescriptorHandleForHeapStart(), srv.index(), cbv_srv_uav_descriptor_size);
    device->CreateShaderResourceView(resource.Get(), &srv_desc, srv_handle);

    auto rtv_handle = CD3DX12_CPU_DESCRIPTOR_HANDLE(rtv_heap->GetCPUDescriptorHandleForHeapStart(), rtv_index, rtv_descriptor_size);
    device->CreateRenderTargetView(resource.Get(), nullptr, rtv_handle);

    return Mask_Resource{ std::move(resource), std::move(srv), rtv_index };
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

    cbv_srv_uav_heap.destroy_reference(std::move(mask_resource.srv));
    mask_resource = create_mask_resource(MASK_RTV_INDEX, CLEAR_VALUE_TRANSPARENT);
    set_name(mask_resource.resource, "Mask");
    cbv_srv_uav_heap.destroy_reference(std::move(mask_placeholder_resource.srv));
    mask_placeholder_resource = create_mask_resource(MASK_PLACEHOLDER_RTV_INDEX, CLEAR_VALUE_WHITE);
    set_name(mask_placeholder_resource.resource, "Mask Placeholder");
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

[[nodiscard]] Heap_Reference Renderer::upload_bitmap(std::vector<std::byte> &&data, uint32_t bitmap_width, uint32_t bitmap_height) {
    ComPtr<ID3D12Resource> resource_handle;
    Heap_Reference srv = cbv_srv_uav_heap.get_reference();
    D3D12_RESOURCE_DESC texture_desc = CD3DX12_RESOURCE_DESC::Tex2D(DXGI_FORMAT_R8_UNORM, bitmap_width, bitmap_height);
    w32::hresult(device->CreateCommittedResource(&DEFAULT_HEAP_PROPERTIES, D3D12_HEAP_FLAG_NONE, &texture_desc, D3D12_RESOURCE_STATE_COPY_DEST, nullptr, IID_PPV_ARGS(&resource_handle)));
    set_name(resource_handle, std::format("Bitmap (SRV index: {})", srv.index()));

    D3D12_SHADER_RESOURCE_VIEW_DESC srv_desc = {};
    srv_desc.Format = texture_desc.Format;
    srv_desc.ViewDimension = D3D12_SRV_DIMENSION_TEXTURE2D;
    srv_desc.Shader4ComponentMapping = D3D12_DEFAULT_SHADER_4_COMPONENT_MAPPING;
    srv_desc.Texture2D = { .MipLevels = 1 };
    auto handle = CD3DX12_CPU_DESCRIPTOR_HANDLE(cbv_srv_uav_heap.resource->GetCPUDescriptorHandleForHeapStart(), srv.index(), cbv_srv_uav_descriptor_size);
    device->CreateShaderResourceView(resource_handle.Get(), &srv_desc, handle);

    ComPtr<ID3D12Resource> upload_buffer;
    {
        UINT64 size = GetRequiredIntermediateSize(resource_handle.Get(), 0, 1);
        auto desc = CD3DX12_RESOURCE_DESC::Buffer(size);
        w32::hresult(device->CreateCommittedResource(&UPLOAD_HEAP_PROPERTIES, D3D12_HEAP_FLAG_NONE, &desc, D3D12_RESOURCE_STATE_GENERIC_READ, nullptr, IID_PPV_ARGS(&upload_buffer)));
        set_name(upload_buffer, std::format("Texture Upload Buffer (for Bitmap with SRV index: {})", srv.index()));
    }

    pending_bitmaps.emplace_back(std::move(data), upload_buffer, resource_handle.Get(), bitmap_width, bitmap_height);
    Resource resource{ std::move(resource_handle) };
    resource.srv_index = srv.index();
    resources.push_back(std::move(resource));
    return srv;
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

void Renderer::destroy_reference(Heap_Reference &&reference) {
    cbv_srv_uav_heap.destroy_reference(std::move(reference));
}

}