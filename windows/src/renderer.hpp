#pragma once

#include "declaration.hpp"

template <typename T>
struct Vertices {
    std::vector<T> buffer;
    D3D12_VERTEX_BUFFER_VIEW view = {};
    Microsoft::WRL::ComPtr<ID3D12Resource> resource;

    void reset() {
        view = {};
        resource = nullptr;
    }

    uint32_t view_size() const {
        if (view.SizeInBytes == 0) {
            return 0;
        }

        return view.SizeInBytes / view.StrideInBytes;
    }

    uint32_t buffer_size() const {
        return static_cast<uint32_t>(buffer.size() * sizeof(T));
    }
};

template <typename T, typename Vertex_State = std::conditional<std::same_as<T, std::monostate>, std::monostate, Vertices<T>>::type>
struct Pipeline {
    Microsoft::WRL::ComPtr<ID3D12PipelineState> state;
    Microsoft::WRL::ComPtr<ID3D12RootSignature> root_signature;
    Vertex_State vertices;

    template <typename = std::enable_if_t<!std::same_as<T, std::monostate>>>
    uint32_t vertex_size() const {
        return sizeof(T);
    }
};

using Compute_Pipeline = Pipeline<std::monostate>;

struct CBV_SRV_UAV_Heap_Reference {
    uint32_t index;
    size_t reference_count = 0;
    CBV_SRV_UAV_Heap_Reference(uint32_t index) : index(index) {}
};

struct Texture_Reference {
    uint32_t srv_index;
    Microsoft::WRL::ComPtr<ID3D12Resource> resource;
    Texture_Reference(uint32_t srv_index, Microsoft::WRL::ComPtr<ID3D12Resource> resource) : srv_index(srv_index), resource(resource) {}
};

struct Pending_Bitmap {
    std::vector<std::byte> buffer;
    Microsoft::WRL::ComPtr<ID3D12Resource> upload_buffer;
    Microsoft::WRL::ComPtr<ID3D12Resource> resource;
    uint32_t width;
    uint32_t height;
    Pending_Bitmap(std::vector<std::byte> &&buffer, Microsoft::WRL::ComPtr<ID3D12Resource> upload_buffer, Microsoft::WRL::ComPtr<ID3D12Resource> resource, uint32_t width, uint32_t height) : buffer(std::move(buffer)), upload_buffer(upload_buffer), resource(resource), width(width), height(height) {}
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
    Pipeline<Vertex> texture_pipeline;
    Compute_Pipeline nv12_pipeline;

    HANDLE fence_event = NULL;
    Microsoft::WRL::ComPtr<ID3D12Fence> fence;
    uint64_t fence_value = 0;
    uint32_t frame_index = 0;

    std::vector<std::variant<NV12_Render_State *, Texture_Reference *>> drawables; // Contrived example for now.
    std::vector<Pending_Bitmap> pending_bitmaps;

    void start(HWND window_handle, Window *window);
    void draw_nv12(NV12_Render_State *state);
    void draw_texture(Texture_Reference *texture, Rect_i32 rect);
    [[nodiscard]] NV12_Render_State create_nv12_render_state(uint32_t width, uint32_t height);
    [[nodiscard]] Texture_Reference upload_bitmap(std::vector<std::byte> &&data, uint32_t width, uint32_t height);
    void render();
private:
    void upload_pending_bitmaps();
    void update();
    void create_backbuffers();
    void wait_for_previous_frame();
};