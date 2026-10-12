#pragma once

#include "declaration.hpp"

struct Vertex {
    float x;
    float y;
    float u;
    float v;
};

struct Pipeline {
    Microsoft::WRL::ComPtr<ID3D12PipelineState> state;
    Microsoft::WRL::ComPtr<ID3D12RootSignature> root_signature;
};

struct CBV_SRV_UAV_Heap_Reference {
    uint32_t index;
    size_t reference_count = 0;
    CBV_SRV_UAV_Heap_Reference(uint32_t index) : index(index) {}
};

struct Renderer {
    Window *window = nullptr;

    static constexpr unsigned FRAME_COUNT = 2;
    static constexpr uint32_t NUM_THREADS_X = 8;
    static constexpr uint32_t NUM_THREADS_Y = 8;
    static const DXGI_FORMAT SWAP_CHAIN_FORMAT = DXGI_FORMAT_R8G8B8A8_UNORM;
    const D3D12_HEAP_PROPERTIES UPLOAD_HEAP_PROPERTIES = CD3DX12_HEAP_PROPERTIES(D3D12_HEAP_TYPE_UPLOAD);
    const D3D12_HEAP_PROPERTIES DEFAULT_HEAP_PROPERTIES = CD3DX12_HEAP_PROPERTIES(D3D12_HEAP_TYPE_DEFAULT);
    unsigned width = 1280;
    unsigned height = 720;

    Microsoft::WRL::ComPtr<ID3D12Device> device;
    Microsoft::WRL::ComPtr<IDXGISwapChain3> swap_chain;
    Microsoft::WRL::ComPtr<ID3D12DescriptorHeap> rtv_heap;
    uint32_t rtv_descriptor_size = 0;
    D3D12_VIEWPORT viewport = CD3DX12_VIEWPORT(0.0f, 0.0f, (float)width, (float)height);
    D3D12_RECT scissor = { 0, 0, (long)width, (long)height };
    std::array<Microsoft::WRL::ComPtr<ID3D12Resource>, FRAME_COUNT> backbuffers;

    std::mutex cbv_srv_uav_heap_index_mutex;
    std::vector<CBV_SRV_UAV_Heap_Reference> cbv_srv_uav_heap_references;
    Microsoft::WRL::ComPtr<ID3D12DescriptorHeap> cbv_srv_uav_heap;
    uint32_t cbv_srv_uav_descriptor_size = 0;
    uint32_t allocate_cbv_srv_uav_heap_index();
    void increment_cbv_srv_uav_heap_reference(uint32_t index);
    void decrement_cbv_srv_uav_heap_reference(uint32_t index);

    Microsoft::WRL::ComPtr<ID3D12CommandAllocator> command_allocator;
    Microsoft::WRL::ComPtr<ID3D12CommandQueue> command_queue;
    Microsoft::WRL::ComPtr<ID3D12GraphicsCommandList> graphics_command_list;
    Pipeline nv12_pipeline;
    Pipeline texture_pipeline;
    Pipeline compute_pipeline;

    Microsoft::WRL::ComPtr<ID3D12Resource> vertex_buffer;
    D3D12_VERTEX_BUFFER_VIEW vertex_buffer_view = {};

    HANDLE fence_event = NULL;
    Microsoft::WRL::ComPtr<ID3D12Fence> fence;
    uint64_t fence_value = 0;
    uint32_t frame_index = 0;

    std::vector<NV12_Render_State *> drawables; // Contrived example for now.

    void start(HWND window_handle, Window *window);
    void draw_nv12(NV12_Render_State *render_state);
    [[nodiscard]] NV12_Render_State create_nv12_render_state(uint32_t width, uint32_t height);
    void render();
private:
    void update();
    void create_backbuffers();
    void wait_for_previous_frame();
};