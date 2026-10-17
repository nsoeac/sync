#include "renderer.hpp"

#include "decoder.hpp"
#include "window.hpp"

#include "lib/lib.hpp"

using Microsoft::WRL::ComPtr;

static constexpr float x_ndc(uint32_t width, float x) {
    float ndc = (x / width) * 2.0f - 1.0f;
    return ndc;
}

static constexpr float y_ndc(uint32_t height, float y) {
    float ndc = x_ndc(height, height - y);
    return ndc;
}

static constexpr std::array<Vertex, 6> texture_vertices(float left, float top, float right, float bottom) {
    std::array<Vertex, 6> vertices{ {
        { left, bottom, 0.0f, 1.0f },
        { left, top, 0.0f, 0.0f },
        { right, top, 1.0f, 0.0f },
        { left, bottom, 0.0f, 1.0f },
        { right, top, 1.0f, 0.0f },
        { right, bottom, 1.0f, 1.0f },
    } };
    return vertices;
};

static constexpr std::array<Text_Vertex, 6> text_vertices(float left, float top, float right, float bottom, float r, float g, float b, float a) {
    std::array<Text_Vertex, 6> vertices{ {
        { left, bottom, r, g, b, a, 0.0f, 1.0f },
        { left, top, r, g, b, a, 0.0f, 0.0f },
        { right, top, r, g, b, a, 1.0f, 0.0f },
        { left, bottom, r, g, b, a, 0.0f, 1.0f },
        { right, top, r, g, b, a, 1.0f, 0.0f },
        { right, bottom, r, g, b, a, 1.0f, 1.0f },
    } };
    return vertices;
};

std::array<Vertex, 6> NV12_Render_State::get_vertices(uint32_t window_width, uint32_t window_height) {
    float aspect_ratio = static_cast<float>(width) / height;
    float rect_width = rect.width();
    float rect_height = rect.height();
    float rect_aspect_ratio = rect_width / rect_height;
    if (rect_aspect_ratio > aspect_ratio) {
        rect_width = aspect_ratio * rect_height;
    } else {
        rect_height = rect_width / aspect_ratio;
    }

    float left = x_ndc(window_width, rect.left);
    float top = y_ndc(window_height, rect.top);
    float right = x_ndc(window_width, rect.left + rect_width);
    float bottom = y_ndc(window_height, rect.top + rect_height);
    check_coordinates({ left, top }, { right, bottom });
    std::array<Vertex, 6> vertices = texture_vertices(left, top, right, bottom);
    return vertices;
}

void NV12_Render_State::set_size(uint32_t new_width, uint32_t new_height) {
    rect.right = rect.left + new_width;
    rect.bottom = rect.top + new_height;
}

void NV12_Render_State::set_position(int32_t x, int32_t y) {
    float rect_width = rect.width();
    float rect_height = rect.height();
    rect.left = static_cast<float>(x);
    rect.top = static_cast<float>(y);
    rect.right = rect.left + rect_width;
    rect.bottom = rect.top + rect_height;
}

void NV12_Render_State::check_coordinates(Vector_2D<float> top_left, Vector_2D<float> bottom_right) const {
    if ((top_left.x > 1.0f) || (top_left.y < -1.0f) || (bottom_right.x < -1.0f) || (bottom_right.y > 1.0f)) {
        throw std::runtime_error("Invalid position (out of bounds)");
    }

    if ((top_left.x >= bottom_right.x) || (top_left.y <= bottom_right.y)) {
        throw std::runtime_error("Invalid position (flipped or zero)");
    }
}

void Renderer::start(HWND window_handle, Window *window_) {
    window = window_;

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
        swap_chain_desc.Width = width;
        swap_chain_desc.Height = height;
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

        create_backbuffers();
    }

    {
        w32::hresult(device->CreateFence(0, D3D12_FENCE_FLAG_NONE, IID_PPV_ARGS(&fence)));
        fence_value = 1;

        if ((fence_event = CreateEventW(nullptr, FALSE, FALSE, nullptr)) == NULL) {
            w32::error("CreateEventW");
        }
    }

    std::println("Initialising texture pipeline");

    {
        static constexpr D3D12_BLEND_DESC blend_desc = {
            .AlphaToCoverageEnable = FALSE,
            .IndependentBlendEnable = FALSE,
            .RenderTarget = { {
                .BlendEnable = TRUE,
                .LogicOpEnable = FALSE,
                .SrcBlend = D3D12_BLEND_ONE,
                .DestBlend = D3D12_BLEND_INV_SRC_ALPHA,
                .BlendOp = D3D12_BLEND_OP_ADD,
                .SrcBlendAlpha = D3D12_BLEND_ONE,
                .DestBlendAlpha = D3D12_BLEND_INV_SRC_ALPHA,
                .BlendOpAlpha = D3D12_BLEND_OP_ADD,
                .RenderTargetWriteMask = D3D12_COLOR_WRITE_ENABLE_ALL,
            } },
        };

        std::vector<CD3DX12_DESCRIPTOR_RANGE1> descriptor_ranges(1);
        descriptor_ranges[0].Init(D3D12_DESCRIPTOR_RANGE_TYPE_SRV, 1, 0);

        CD3DX12_ROOT_PARAMETER1 root_parameters[1] = {};
        root_parameters[0].InitAsDescriptorTable(static_cast<UINT>(descriptor_ranges.size()), descriptor_ranges.data());

        D3D12_STATIC_SAMPLER_DESC sampler_desc = CD3DX12_STATIC_SAMPLER_DESC(0);
        CD3DX12_VERSIONED_ROOT_SIGNATURE_DESC root_signature_desc = {};
        root_signature_desc.Init_1_1(_countof(root_parameters), root_parameters, 1, &sampler_desc, D3D12_ROOT_SIGNATURE_FLAG_ALLOW_INPUT_ASSEMBLER_INPUT_LAYOUT);

        {
            std::vector<D3D12_INPUT_ELEMENT_DESC> input_elements = {
                { "SV_POSITION", 0, DXGI_FORMAT_R32G32_FLOAT, 0, D3D12_APPEND_ALIGNED_ELEMENT, D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0 },
                { "TEXCOORD", 0, DXGI_FORMAT_R32G32_FLOAT, 0, D3D12_APPEND_ALIGNED_ELEMENT, D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0 },
            };

            Microsoft::WRL::ComPtr<ID3DBlob> signature;
            Microsoft::WRL::ComPtr<ID3DBlob> error;
            w32::hresult(D3D12SerializeVersionedRootSignature(&root_signature_desc, &signature, &error));
            w32::hresult(device->CreateRootSignature(0, signature->GetBufferPointer(), signature->GetBufferSize(), IID_PPV_ARGS(&texture_pipeline.root_signature)));

            compile_shader("texture.hlsl", "VSMain", "vs_6_6", "texture_vs.cso");
            compile_shader("texture.hlsl", "PSMain", "ps_6_6", "texture_ps.cso");
            Microsoft::WRL::ComPtr<ID3DBlob> vs = load_shader("texture_vs.cso");
            Microsoft::WRL::ComPtr<ID3DBlob> ps = load_shader("texture_ps.cso");

            D3D12_GRAPHICS_PIPELINE_STATE_DESC pso_desc = {};
            pso_desc.InputLayout = { input_elements.data(), (uint32_t)input_elements.size() };
            pso_desc.pRootSignature = texture_pipeline.root_signature.Get();
            pso_desc.VS = CD3DX12_SHADER_BYTECODE(vs.Get());
            pso_desc.PS = CD3DX12_SHADER_BYTECODE(ps.Get());
            pso_desc.RasterizerState = CD3DX12_RASTERIZER_DESC(D3D12_DEFAULT);
            pso_desc.BlendState = blend_desc;
            pso_desc.SampleMask = UINT_MAX;
            pso_desc.PrimitiveTopologyType = D3D12_PRIMITIVE_TOPOLOGY_TYPE_TRIANGLE;
            pso_desc.NumRenderTargets = 1;
            pso_desc.RTVFormats[0] = SWAP_CHAIN_FORMAT;
            pso_desc.SampleDesc.Count = 1;
            w32::hresult(device->CreateGraphicsPipelineState(&pso_desc, IID_PPV_ARGS(&texture_pipeline.state)));
        }

        {
            std::vector<D3D12_INPUT_ELEMENT_DESC> input_elements = {
                { "SV_POSITION", 0, DXGI_FORMAT_R32G32_FLOAT, 0, D3D12_APPEND_ALIGNED_ELEMENT, D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0 },
                { "COLOR", 0, DXGI_FORMAT_R32G32B32A32_FLOAT, 0, D3D12_APPEND_ALIGNED_ELEMENT, D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0 },
                { "TEXCOORD", 0, DXGI_FORMAT_R32G32_FLOAT, 0, D3D12_APPEND_ALIGNED_ELEMENT, D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0 },
            };

            Microsoft::WRL::ComPtr<ID3DBlob> signature;
            Microsoft::WRL::ComPtr<ID3DBlob> error;
            w32::hresult(D3D12SerializeVersionedRootSignature(&root_signature_desc, &signature, &error));
            w32::hresult(device->CreateRootSignature(0, signature->GetBufferPointer(), signature->GetBufferSize(), IID_PPV_ARGS(&text_pipeline.root_signature)));

            compile_shader("text.hlsl", "VSMain", "vs_6_6", "text_vs.cso");
            compile_shader("text.hlsl", "PSMain", "ps_6_6", "text_ps.cso");
            Microsoft::WRL::ComPtr<ID3DBlob> vs = load_shader("text_vs.cso");
            Microsoft::WRL::ComPtr<ID3DBlob> ps = load_shader("text_ps.cso");

            D3D12_GRAPHICS_PIPELINE_STATE_DESC pso_desc = {};
            pso_desc.InputLayout = { input_elements.data(), (uint32_t)input_elements.size() };
            pso_desc.pRootSignature = text_pipeline.root_signature.Get();
            pso_desc.VS = CD3DX12_SHADER_BYTECODE(vs.Get());
            pso_desc.PS = CD3DX12_SHADER_BYTECODE(ps.Get());
            pso_desc.RasterizerState = CD3DX12_RASTERIZER_DESC(D3D12_DEFAULT);
            pso_desc.BlendState = blend_desc;
            pso_desc.SampleMask = UINT_MAX;
            pso_desc.PrimitiveTopologyType = D3D12_PRIMITIVE_TOPOLOGY_TYPE_TRIANGLE;
            pso_desc.NumRenderTargets = 1;
            pso_desc.RTVFormats[0] = SWAP_CHAIN_FORMAT;
            pso_desc.SampleDesc.Count = 1;
            w32::hresult(device->CreateGraphicsPipelineState(&pso_desc, IID_PPV_ARGS(&text_pipeline.state)));
        }
    }

    std::println("Initialising NV12 pipeline");

    {
        std::vector<CD3DX12_DESCRIPTOR_RANGE1> descriptor_ranges(1);
        descriptor_ranges[0].Init(D3D12_DESCRIPTOR_RANGE_TYPE_UAV, 1, 0);

        CD3DX12_ROOT_PARAMETER1 root_parameters[3] = {};
        root_parameters[0].InitAsShaderResourceView(0);
        root_parameters[1].InitAsDescriptorTable(static_cast<UINT>(descriptor_ranges.size()), descriptor_ranges.data());
        root_parameters[2].InitAsConstants(2, 0);

        CD3DX12_VERSIONED_ROOT_SIGNATURE_DESC root_signature_desc = {};
        root_signature_desc.Init_1_1(_countof(root_parameters), root_parameters);

        Microsoft::WRL::ComPtr<ID3DBlob> signature;
        Microsoft::WRL::ComPtr<ID3DBlob> error;
        w32::hresult(D3D12SerializeVersionedRootSignature(&root_signature_desc, &signature, &error));
        w32::hresult(device->CreateRootSignature(0, signature->GetBufferPointer(), signature->GetBufferSize(), IID_PPV_ARGS(&nv12_pipeline.root_signature)));

        compile_shader("nv12_unpack.hlsl", "CSMain", "cs_6_6", "nv12_unpack_cs.cso");
        Microsoft::WRL::ComPtr<ID3DBlob> cs = load_shader("nv12_unpack_cs.cso");

        D3D12_COMPUTE_PIPELINE_STATE_DESC pso_desc = {};
        pso_desc.pRootSignature = nv12_pipeline.root_signature.Get();
        pso_desc.CS = CD3DX12_SHADER_BYTECODE(cs.Get());
        w32::hresult(device->CreateComputePipelineState(&pso_desc, IID_PPV_ARGS(&nv12_pipeline.state)));
    }
}

static size_t get_nv12_texture_size(uint32_t width, uint32_t height) {
    size_t before_division = width * height * 3;
    if ((before_division % 2) != 0) {
        throw std::runtime_error("Invalid NV12 texture size");
    }
    size_t after_division = before_division / 2;
    return after_division;
}

void Renderer::draw_nv12(NV12_Render_State *state) {
    texture_pipeline.vertices.buffer.append_range(state->get_vertices(width, height));
    drawables.push_back(state);
}

void Renderer::draw_text(Texture_Reference *texture, Vec_4F colour, Rect_i32 rect) {
    float left = x_ndc(width, static_cast<float>(rect.left));
    float right = x_ndc(width, static_cast<float>(rect.right));
    float top = y_ndc(height, static_cast<float>(rect.top));
    float bottom = y_ndc(height, static_cast<float>(rect.bottom));
    std::array<Text_Vertex, 6> vertices = text_vertices(left, top, right, bottom, colour.x, colour.y, colour.z, colour.w);
    text_pipeline.vertices.buffer.append_range(vertices);
    drawables.push_back(texture);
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
    auto render_texture = [this]<typename T>(Pipeline<T> &pipeline, uint32_t srv_index, uint32_t &start_vertex) {
        graphics_command_list->SetPipelineState(pipeline.state.Get());
        graphics_command_list->SetGraphicsRootSignature(pipeline.root_signature.Get());
        graphics_command_list->IASetPrimitiveTopology(D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
        auto srv_handle = CD3DX12_GPU_DESCRIPTOR_HANDLE(cbv_srv_uav_heap->GetGPUDescriptorHandleForHeapStart(), srv_index, cbv_srv_uav_descriptor_size);
        graphics_command_list->SetGraphicsRootDescriptorTable(0, srv_handle);
        graphics_command_list->IASetVertexBuffers(0, 1, &pipeline.vertices.view);
        graphics_command_list->DrawInstanced(6, 1, start_vertex, 0);
        start_vertex += 6;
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

    uint32_t texture_start_vertex = 0;
    for (auto &drawable : drawables) {
        if (std::holds_alternative<NV12_Render_State *>(drawable)) {
            NV12_Render_State *rs = std::get<NV12_Render_State *>(drawable);
            graphics_command_list->SetPipelineState(nv12_pipeline.state.Get());
            graphics_command_list->SetComputeRootSignature(nv12_pipeline.root_signature.Get());
            graphics_command_list->SetComputeRootShaderResourceView(0, rs->buffer->GetGPUVirtualAddress());
            ID3D12DescriptorHeap *heaps[] = { cbv_srv_uav_heap.Get() };
            graphics_command_list->SetDescriptorHeaps(_countof(heaps), heaps);
            // TODO: This could be removed as the dimensions can be retrieved from the target texture.
            graphics_command_list->SetComputeRoot32BitConstant(2, rs->width, 0);
            graphics_command_list->SetComputeRoot32BitConstant(2, rs->height, 1);
            auto uav_handle = CD3DX12_GPU_DESCRIPTOR_HANDLE(cbv_srv_uav_heap->GetGPUDescriptorHandleForHeapStart(), rs->uav_index, cbv_srv_uav_descriptor_size);
            graphics_command_list->SetComputeRootDescriptorTable(1, uav_handle);
            uint32_t groups_x = (rs->width + NUM_THREADS_X - 1) / NUM_THREADS_X;
            uint32_t groups_y = (rs->height + NUM_THREADS_Y - 1) / NUM_THREADS_Y;
            graphics_command_list->Dispatch(groups_x, groups_y, 1);

            D3D12_RESOURCE_BARRIER barrier = CD3DX12_RESOURCE_BARRIER::Transition(rs->texture.Get(), D3D12_RESOURCE_STATE_UNORDERED_ACCESS, D3D12_RESOURCE_STATE_ALL_SHADER_RESOURCE);
            graphics_command_list->ResourceBarrier(1, &barrier);

            render_texture(texture_pipeline, rs->srv_index, texture_start_vertex);
        } else if (std::holds_alternative<Texture_Reference *>(drawable)) {
            Texture_Reference *t = std::get<Texture_Reference *>(drawable);
            ID3D12DescriptorHeap *heaps[] = { cbv_srv_uav_heap.Get() };
            graphics_command_list->SetDescriptorHeaps(_countof(heaps), heaps);
            render_texture(text_pipeline, t->srv_index, texture_start_vertex);
        }
    }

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
    texture_pipeline.vertices.buffer.clear();
    text_pipeline.vertices.buffer.clear();
    pending_bitmaps.clear();
}

void Renderer::wait_for_previous_frame() {
    uint64_t current_fence_value = fence_value;
    w32::hresult(command_queue->Signal(fence.Get(), current_fence_value));
    fence_value++;

    if (fence->GetCompletedValue() < current_fence_value) {
        w32::hresult(fence->SetEventOnCompletion(current_fence_value, fence_event));
        WaitForSingleObject(fence_event, INFINITE);
    }
}

void Renderer::update() {
    {
        std::scoped_lock lock(window->dimensions_mutex);
        bool dimensions_changed = (window->width != width) || (window->height != height);
        bool dimensions_valid = (window->width > 0) && (window->height > 0);
        if (dimensions_changed && dimensions_valid) {
            width = window->width;
            height = window->height;
            viewport = CD3DX12_VIEWPORT(0.0f, 0.0f, (float)width, (float)height);
            scissor = { 0, 0, (long)width, (long)height };

            for (auto &backbuffer : backbuffers) {
                backbuffer = nullptr;
            }

            w32::hresult(swap_chain->ResizeBuffers(FRAME_COUNT, width, height, SWAP_CHAIN_FORMAT, DXGI_SWAP_CHAIN_FLAG_ALLOW_TEARING));
            create_backbuffers();

            frame_index = swap_chain->GetCurrentBackBufferIndex();
        }
    }

    upload_vertices(texture_pipeline);
    upload_vertices(text_pipeline);
}

void Renderer::create_backbuffers() {
    for (unsigned i = 0; i < FRAME_COUNT; i++) {
        D3D12_CPU_DESCRIPTOR_HANDLE rtv_handle = CD3DX12_CPU_DESCRIPTOR_HANDLE(rtv_heap->GetCPUDescriptorHandleForHeapStart(), i, rtv_descriptor_size);
        w32::hresult(swap_chain->GetBuffer(i, IID_PPV_ARGS(&backbuffers[i])));
        device->CreateRenderTargetView(backbuffers[i].Get(), nullptr, rtv_handle);
    }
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
    renderer{ renderer },
    rect{ 0.0f, 0.0f, 0.0f, 0.0f } {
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
    rect = other.rect;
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

void Renderer::upload_pending_bitmaps() {
    for (Pending_Bitmap &bitmap : pending_bitmaps) {
        D3D12_SUBRESOURCE_DATA subresource_data = {};
        subresource_data.pData = bitmap.buffer.data();
        subresource_data.RowPitch = bitmap.width;
        subresource_data.SlicePitch = bitmap.width * bitmap.height;
        UpdateSubresources<1>(graphics_command_list.Get(), bitmap.resource.Get(), bitmap.upload_buffer.Get(), 0, 0, 1, &subresource_data);

        auto barrier = CD3DX12_RESOURCE_BARRIER::Transition(bitmap.resource.Get(), D3D12_RESOURCE_STATE_COPY_DEST, D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE | D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE);
        graphics_command_list->ResourceBarrier(1, &barrier);
    }
}

[[nodiscard]] Texture_Reference Renderer::upload_bitmap(std::vector<std::byte> &&data, uint32_t bitmap_width, uint32_t bitmap_height) {
    ComPtr<ID3D12Resource> resource;
    uint32_t srv_index = allocate_cbv_srv_uav_heap_index();
    D3D12_RESOURCE_DESC texture_desc = CD3DX12_RESOURCE_DESC::Tex2D(DXGI_FORMAT_R8_UNORM, bitmap_width, bitmap_height);
    w32::hresult(device->CreateCommittedResource(&DEFAULT_HEAP_PROPERTIES, D3D12_HEAP_FLAG_NONE, &texture_desc, D3D12_RESOURCE_STATE_COPY_DEST, nullptr, IID_PPV_ARGS(&resource)));
    set_name(resource, std::format("Bitmap (SRV index: {})", srv_index));

    D3D12_SHADER_RESOURCE_VIEW_DESC srv_desc = {};
    srv_desc.Format = texture_desc.Format;
    srv_desc.ViewDimension = D3D12_SRV_DIMENSION_TEXTURE2D;
    srv_desc.Shader4ComponentMapping = D3D12_DEFAULT_SHADER_4_COMPONENT_MAPPING;
    srv_desc.Texture2D = { .MipLevels = 1 };
    auto handle = CD3DX12_CPU_DESCRIPTOR_HANDLE(cbv_srv_uav_heap->GetCPUDescriptorHandleForHeapStart(), srv_index, cbv_srv_uav_descriptor_size);
    device->CreateShaderResourceView(resource.Get(), &srv_desc, handle);

    ComPtr<ID3D12Resource> upload_buffer;
    {
        UINT64 size = GetRequiredIntermediateSize(resource.Get(), 0, 1);
        auto desc = CD3DX12_RESOURCE_DESC::Buffer(size);
        w32::hresult(device->CreateCommittedResource(&UPLOAD_HEAP_PROPERTIES, D3D12_HEAP_FLAG_NONE, &desc, D3D12_RESOURCE_STATE_GENERIC_READ, nullptr, IID_PPV_ARGS(&upload_buffer)));
        set_name(upload_buffer, std::format("Texture Upload Buffer (for Bitmap with SRV index: {})", srv_index));
    }

    pending_bitmaps.emplace_back(std::move(data), upload_buffer, resource, bitmap_width, bitmap_height);
    Texture_Reference reference{ srv_index, resource };
    return reference;
}