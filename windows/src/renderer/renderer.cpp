#include "renderer.hpp"

#include "../application/application.hpp"

#include "../lib/lib.hpp"

using Microsoft::WRL::ComPtr;

namespace renderer {

static constexpr float x_ndc(uint32_t width, float x) {
    float ndc = (x / width) * 2.0f - 1.0f;
    return ndc;
}

static constexpr float y_ndc(uint32_t height, float y) {
    float ndc = x_ndc(height, height - y);
    return ndc;
}

static constexpr Vec2F point_ndc(uint32_t width, uint32_t height, Vec2F point) {
    Vec2F ndc;
    ndc.x = x_ndc(width, point.x);
    ndc.y = y_ndc(height, point.y);
    return ndc;
}

static constexpr std::array<Texture_Vertex, 6> texture_vertices(float left, float top, float right, float bottom) {
    std::array<Texture_Vertex, 6> vertices{ {
        { left, bottom, 0.0f, 1.0f },
        { left, top, 0.0f, 0.0f },
        { right, top, 1.0f, 0.0f },
        { left, bottom, 0.0f, 1.0f },
        { right, top, 1.0f, 0.0f },
        { right, bottom, 1.0f, 1.0f },
    } };
    return vertices;
};

static constexpr std::array<Text_Vertex, 6> text_vertices(float left, float top, float right, float bottom, float r, float g, float b, float a, uint32_t srv_index) {
    std::array<Text_Vertex, 6> vertices{ {
        { left, bottom, r, g, b, a, 0.0f, 1.0f, srv_index },
        { left, top, r, g, b, a, 0.0f, 0.0f, srv_index },
        { right, top, r, g, b, a, 1.0f, 0.0f, srv_index },
        { left, bottom, r, g, b, a, 0.0f, 1.0f, srv_index },
        { right, top, r, g, b, a, 1.0f, 0.0f, srv_index },
        { right, bottom, r, g, b, a, 1.0f, 1.0f, srv_index },
    } };
    return vertices;
};

constexpr RectF offset_rect_for_border(RectF rect, float thickness) {
    float half_thickness = thickness / 2.0f;
    Rect result = translate(rect, half_thickness, half_thickness);
    result.left -= 1.0f;
    result.top -= 1.0f;
    result.right += 1.0f;
    result.bottom += 1.0f;
    return result;
}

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

static size_t get_nv12_texture_size(uint32_t width, uint32_t height) {
    size_t before_division = width * height * 3;
    if ((before_division % 2) != 0) {
        throw std::runtime_error("Invalid NV12 texture size");
    }
    size_t after_division = before_division / 2;
    return after_division;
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

    if (!drawables.empty() && std::holds_alternative<Texture_Drawable>(drawables.back())) {
        Texture_Drawable &d = std::get<Texture_Drawable>(drawables.back());
        d.vertex_count += 6;
    } else {
        drawables.push_back(Texture_Drawable{});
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

void Renderer::render() {
    auto render_texture = [this](uint32_t srv_index, uint32_t &start_vertex) {
        graphics_command_list->SetPipelineState(texture_pipeline.state.Get());
        graphics_command_list->SetGraphicsRootSignature(texture_pipeline.root_signature.Get());
        graphics_command_list->IASetPrimitiveTopology(D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
        auto srv_handle = CD3DX12_GPU_DESCRIPTOR_HANDLE(cbv_srv_uav_heap->GetGPUDescriptorHandleForHeapStart(), srv_index, cbv_srv_uav_descriptor_size);
        graphics_command_list->SetGraphicsRootDescriptorTable(0, srv_handle);
        graphics_command_list->IASetVertexBuffers(0, 1, &texture_pipeline.vertices.view);
        graphics_command_list->DrawInstanced(6, 1, start_vertex, 0);
        start_vertex += 6;
    };

    auto render_text = [this](uint32_t vertex_count, uint32_t &start_vertex) {
        graphics_command_list->SetPipelineState(text_pipeline.state.Get());
        ID3D12DescriptorHeap *heaps[] = { cbv_srv_uav_heap.Get() };
        graphics_command_list->SetDescriptorHeaps(_countof(heaps), heaps);
        graphics_command_list->SetGraphicsRootSignature(text_pipeline.root_signature.Get());
        graphics_command_list->IASetPrimitiveTopology(D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
        graphics_command_list->IASetVertexBuffers(0, 1, &text_pipeline.vertices.view);
        graphics_command_list->DrawInstanced(vertex_count, 1, start_vertex, 0);
        start_vertex += vertex_count;
    };

    auto render_rounded_rect = [this]<typename T>(Pipeline<T> &pipeline, Rect_Drawable &drawable, uint32_t &start_vertex) {
        graphics_command_list->SetPipelineState(pipeline.state.Get());
        graphics_command_list->SetGraphicsRootSignature(pipeline.root_signature.Get());
        graphics_command_list->SetGraphicsRoot32BitConstant(0, window_dimensions.x, 0);
        graphics_command_list->SetGraphicsRoot32BitConstant(0, window_dimensions.y, 1);
        graphics_command_list->IASetPrimitiveTopology(D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
        graphics_command_list->IASetVertexBuffers(0, 1, &pipeline.vertices.view);
        graphics_command_list->DrawInstanced(drawable.vertex_count, 1, start_vertex, 0);
        start_vertex += drawable.vertex_count;
    };

    uint32_t texture_start_vertex = 0;
    uint32_t triangle_start_vertex = 0;
    uint32_t text_start_vertex = 0;
    uint32_t rect_start_vertex = 0;
    uint32_t filled_rect_start_vertex = 0;
    auto draw_overloads = Overloads{
        [&](NV12_Render_State *drawable) {
            graphics_command_list->SetPipelineState(nv12_pipeline.state.Get());
            graphics_command_list->SetComputeRootSignature(nv12_pipeline.root_signature.Get());
            graphics_command_list->SetComputeRootShaderResourceView(0, drawable->buffer->GetGPUVirtualAddress());
            // TODO: This could be removed as the dimensions can be retrieved from the target texture.
            graphics_command_list->SetComputeRoot32BitConstant(2, drawable->width, 0);
            graphics_command_list->SetComputeRoot32BitConstant(2, drawable->height, 1);
            auto uav_handle = CD3DX12_GPU_DESCRIPTOR_HANDLE(cbv_srv_uav_heap->GetGPUDescriptorHandleForHeapStart(), drawable->uav_index, cbv_srv_uav_descriptor_size);
            graphics_command_list->SetComputeRootDescriptorTable(1, uav_handle);
            uint32_t groups_x = (drawable->width + NUM_THREADS_X - 1) / NUM_THREADS_X;
            uint32_t groups_y = (drawable->height + NUM_THREADS_Y - 1) / NUM_THREADS_Y;
            graphics_command_list->Dispatch(groups_x, groups_y, 1);

            D3D12_RESOURCE_BARRIER barrier = CD3DX12_RESOURCE_BARRIER::Transition(drawable->texture.Get(), D3D12_RESOURCE_STATE_UNORDERED_ACCESS, D3D12_RESOURCE_STATE_ALL_SHADER_RESOURCE);
            graphics_command_list->ResourceBarrier(1, &barrier);

            render_texture(drawable->srv_index, texture_start_vertex);
        },
        [&](Texture_Drawable drawable) {
            render_text(drawable.vertex_count, text_start_vertex);
        },
        [&](Triangle_Drawable drawable) {
            graphics_command_list->SetPipelineState(triangle_pipeline.state.Get());
            graphics_command_list->SetGraphicsRootSignature(triangle_pipeline.root_signature.Get());
            graphics_command_list->IASetPrimitiveTopology(D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
            graphics_command_list->IASetVertexBuffers(0, 1, &triangle_pipeline.vertices.view);
            graphics_command_list->DrawInstanced(drawable.vertex_count, 1, triangle_start_vertex, 0);
            triangle_start_vertex += drawable.vertex_count;
        },
        [&](Rect_Drawable drawable) {
            render_rounded_rect(rect_pipeline, drawable, rect_start_vertex);
        },
        [&](Filled_Rect_Drawable drawable) {
            render_rounded_rect(filled_rect_pipeline, drawable, filled_rect_start_vertex);
        },
    };

    update();

    w32::hresult(command_allocator->Reset());
    w32::hresult(graphics_command_list->Reset(command_allocator.Get(), nullptr));

    upload_pending_bitmaps();

    {
        std::vector<D3D12_RESOURCE_BARRIER> barriers;
        barriers.push_back(CD3DX12_RESOURCE_BARRIER::Transition(backbuffers[frame_index].Get(), D3D12_RESOURCE_STATE_PRESENT, D3D12_RESOURCE_STATE_RENDER_TARGET));
        for (auto &drawable : drawables) {
            if (std::holds_alternative<NV12_Render_State *>(drawable)) {
                NV12_Render_State *rs = std::get<NV12_Render_State *>(drawable);
                barriers.push_back(CD3DX12_RESOURCE_BARRIER::Transition(rs->texture.Get(), D3D12_RESOURCE_STATE_ALL_SHADER_RESOURCE, D3D12_RESOURCE_STATE_UNORDERED_ACCESS));
            }
        }
        graphics_command_list->ResourceBarrier((UINT)barriers.size(), barriers.data());
    }

    graphics_command_list->RSSetViewports(1, &viewport);
    graphics_command_list->RSSetScissorRects(1, &scissor);
    auto backbuffer_handle = CD3DX12_CPU_DESCRIPTOR_HANDLE(rtv_heap->GetCPUDescriptorHandleForHeapStart(), frame_index, rtv_descriptor_size);
    graphics_command_list->OMSetRenderTargets(1, &backbuffer_handle, FALSE, nullptr);
    FLOAT clear_colour[4] = { 1.0f, 1.0f, 1.0f, 1.0f };
    graphics_command_list->ClearRenderTargetView(backbuffer_handle, clear_colour, 0, nullptr);

    ID3D12DescriptorHeap *heaps[] = { cbv_srv_uav_heap.Get() };
    graphics_command_list->SetDescriptorHeaps(_countof(heaps), heaps);

    std::ranges::for_each(drawables, [&](auto &&drawable) { std::visit(draw_overloads, std::forward<decltype(drawable)>(drawable)); });

    {
        D3D12_RESOURCE_BARRIER barrier = CD3DX12_RESOURCE_BARRIER::Transition(backbuffers[frame_index].Get(), D3D12_RESOURCE_STATE_RENDER_TARGET, D3D12_RESOURCE_STATE_PRESENT);
        graphics_command_list->ResourceBarrier(1, &barrier);
    }

    graphics_command_list->Close();
    ID3D12CommandList *command_lists[] = { graphics_command_list.Get() };
    command_queue->ExecuteCommandLists(_countof(command_lists), command_lists);

    HRESULT present_result = swap_chain->Present(0, 0);
    switch (present_result) {
    case DXGI_STATUS_OCCLUDED:
        break;
    default:
        w32::hresult(present_result);
    }

    wait_for_previous_frame();
    frame_index = swap_chain->GetCurrentBackBufferIndex();

    drawables.clear();
    // TODO: Make a tuple and clear them more cleanly.
    triangle_pipeline.vertices.buffer.clear();
    texture_pipeline.vertices.buffer.clear();
    rect_pipeline.vertices.buffer.clear();
    filled_rect_pipeline.vertices.buffer.clear();
    text_pipeline.vertices.buffer.clear();
    pending_bitmaps.clear();
}

void Renderer::wait_for_previous_frame() {
    uint64_t current_fence_value = fence_value;
    w32::hresult(command_queue->Signal(fence.Get(), current_fence_value));
    fence_value++;

    if (fence->GetCompletedValue() < current_fence_value) {
        w32::hresult(fence->SetEventOnCompletion(current_fence_value, fence_event.base()));
        WaitForSingleObject(fence_event.base(), INFINITE);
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

Mask_Resource Renderer::create_mask_resource(uint32_t previous_srv_index, uint32_t rtv_index) {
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
    w32::hresult(device->CreateCommittedResource(&DEFAULT_HEAP_PROPERTIES, D3D12_HEAP_FLAG_NONE, &resource_desc, D3D12_RESOURCE_STATE_ALL_SHADER_RESOURCE, nullptr, IID_PPV_ARGS(&resource)));

    auto srv_handle = CD3DX12_CPU_DESCRIPTOR_HANDLE(cbv_srv_uav_heap->GetCPUDescriptorHandleForHeapStart(), srv_index, cbv_srv_uav_descriptor_size);
    device->CreateShaderResourceView(resource.Get(), &srv_desc, srv_handle);

    auto rtv_handle = CD3DX12_CPU_DESCRIPTOR_HANDLE(rtv_heap->GetCPUDescriptorHandleForHeapStart(), rtv_index, rtv_descriptor_size);
    device->CreateRenderTargetView(resource.Get(), nullptr, rtv_handle);

    return Mask_Resource{ std::move(resource), srv_index, rtv_index };
}

void Renderer::create_mask_resources() {
    mask_resource = create_mask_resource(mask_resource.srv_index, FRAME_COUNT);
    mask_placeholder_resource = create_mask_resource(mask_placeholder_resource.srv_index, FRAME_COUNT + 1);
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

}