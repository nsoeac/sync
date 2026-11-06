#pragma once

#include "../font/font.hpp"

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

template <typename T, typename Vertex_State = typename std::conditional<std::same_as<T, std::monostate>, std::monostate, Vertices<T>>::type>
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
    CBV_SRV_UAV_Heap_Reference(uint32_t index);
};

struct Texture_Reference {
    uint32_t srv_index;
    Texture_Reference() noexcept;
    Texture_Reference(uint32_t srv_index) noexcept;
    operator bool() const;
};

struct Triangle_Drawable {
    uint32_t vertex_count = 3;
};

struct Rect_Drawable {
    uint32_t vertex_count = 6;
};

struct Texture_Drawable {
    uint32_t vertex_count = 6;
};

struct Filled_Rect_Drawable : Rect_Drawable {};

struct Resource {
    Microsoft::WRL::ComPtr<ID3D12Resource> resource;
    uint32_t srv_index = UINT32_MAX;
    Resource(Microsoft::WRL::ComPtr<ID3D12Resource> &&resource);
};

struct Pending_Bitmap {
    std::vector<std::byte> buffer;
    Microsoft::WRL::ComPtr<ID3D12Resource> upload_buffer;
    ID3D12Resource *resource; // We do not want ref counting on this as it's tracked by the ComPtr in Resource.
    uint32_t width;
    uint32_t height;
    Pending_Bitmap(std::vector<std::byte> &&buffer, Microsoft::WRL::ComPtr<ID3D12Resource> upload_buffer, ID3D12Resource *resource, uint32_t width, uint32_t height);
};

struct Renderer {
    using Drawable = std::variant<NV12_Render_State *, Texture_Drawable, Triangle_Drawable, Rect_Drawable, Filled_Rect_Drawable>;
    static constexpr unsigned FRAME_COUNT = 2;
    static constexpr uint32_t NUM_THREADS_X = 8;
    static constexpr uint32_t NUM_THREADS_Y = 8;
    static const DXGI_FORMAT SWAP_CHAIN_FORMAT = DXGI_FORMAT_R8G8B8A8_UNORM;
    const D3D12_HEAP_PROPERTIES UPLOAD_HEAP_PROPERTIES = CD3DX12_HEAP_PROPERTIES(D3D12_HEAP_TYPE_UPLOAD);
    const D3D12_HEAP_PROPERTIES DEFAULT_HEAP_PROPERTIES = CD3DX12_HEAP_PROPERTIES(D3D12_HEAP_TYPE_DEFAULT);
    Vec2U32 window_dimensions{ 1280, 720 };

    Microsoft::WRL::ComPtr<ID3D12Device> device;
    Microsoft::WRL::ComPtr<IDXGISwapChain3> swap_chain;
    Microsoft::WRL::ComPtr<ID3D12DescriptorHeap> rtv_heap;
    uint32_t rtv_descriptor_size = 0;
    uint32_t dpi = 96; // TODO: Get DPI via Window events.
    D3D12_VIEWPORT viewport = CD3DX12_VIEWPORT(0.0f, 0.0f, static_cast<float>(window_dimensions.x), static_cast<float>(window_dimensions.y));
    D3D12_RECT scissor{ 0, 0, static_cast<long>(window_dimensions.x), static_cast<long>(window_dimensions.y) };
    std::array<Microsoft::WRL::ComPtr<ID3D12Resource>, FRAME_COUNT> backbuffers;

    std::mutex cbv_srv_uav_heap_index_mutex;
    std::vector<CBV_SRV_UAV_Heap_Reference> cbv_srv_uav_heap_references;
    std::vector<Resource> resources;
    Microsoft::WRL::ComPtr<ID3D12DescriptorHeap> cbv_srv_uav_heap;
    uint32_t cbv_srv_uav_descriptor_size = 0;
    uint32_t allocate_cbv_srv_uav_heap_index();
    void increment_cbv_srv_uav_heap_reference(uint32_t index);
    void decrement_cbv_srv_uav_heap_reference(uint32_t index);

    Microsoft::WRL::ComPtr<ID3D12CommandAllocator> command_allocator;
    Microsoft::WRL::ComPtr<ID3D12CommandQueue> command_queue;
    Microsoft::WRL::ComPtr<ID3D12GraphicsCommandList> graphics_command_list;
    Pipeline<Text_Vertex> text_pipeline;
    static constexpr uint32_t TEXT_PIPELINE_PER_DRAW_VERTICES = 6;
    Pipeline<Texture_Vertex> texture_pipeline;
    Pipeline<Vertex> triangle_pipeline;
    Pipeline<Rect_Vertex> rect_pipeline;
    Pipeline<Filled_Rect_Vertex> filled_rect_pipeline;
    Compute_Pipeline nv12_pipeline;

    w32::event fence_event{ false, false };
    Microsoft::WRL::ComPtr<ID3D12Fence> fence;
    uint64_t fence_value = 0;
    uint32_t frame_index = 0;

    std::vector<Drawable> drawables;
    std::vector<Pending_Bitmap> pending_bitmaps;

    Renderer(struct Wrapper *wrapper);
    void update_dimensions(uint32_t width, uint32_t height);
    void draw_nv12(NV12_Render_State *state, RectF rect);
    void draw_text(std::string_view font, std::string_view text, uint32_t text_size, RectI32 container, Alignment alignment, Vec4F colour);
    void draw_texture(uint32_t srv_index, Vec4F colour, RectI32 rect);
    void draw_triangle(Vec2F first_point, Vec2F second_point, Vec2F third_point, Vec4F colour);
    void draw_rounded_rect(RectF rect, Vec4F colour, uint32_t thickness, Vec4F radius);
    void fill_rounded_rect(RectF rect, Vec4F colour, Vec4F radius);
    void draw_rect(RectF rect, Vec4F colour);
    [[nodiscard]] NV12_Render_State create_nv12_render_state(uint32_t width, uint32_t height);
    [[nodiscard]] Texture_Reference upload_bitmap(std::vector<std::byte> &&data, uint32_t width, uint32_t height);
    void render();
private:
    struct Glyph_Descriptor {
        uint32_t advance;
        RectI32 rect{};
        Texture_Reference texture_reference;
    };

    struct Glyph_Draw_Descriptor {
        RectI32 rect{};
        Texture_Reference texture_reference;
    };

    struct Font_Format {
        otf::Metrics metrics;
        Ordered_Map<uint32_t, Glyph_Descriptor> glyph_descriptors; // Indexed by glyph ID.
    };

    struct Font_State {
        otf::Font font;
        Ordered_Map<uint32_t, uint32_t> glyph_indices; // Indexed by code point.
        Ordered_Map<otf::Format, Font_Format> formats;

        Font_State(otf::Font &&font) : font{ std::move(font) } {}
    };

    struct Text_State {
        Ordered_Map<std::string, Font_State> fonts;
    };

    struct Draw_Text_State {
        Font_State &font_state;
        Font_Format &font_format;

        Draw_Text_State(Font_State &font_state, Font_Format &font_format) : font_state{ font_state }, font_format{ font_format } {}
    };

    struct Draw_Text_Loop_State {
        std::string_view &text;
        RectI32 container;
        Alignment alignment;

        otf::Format format;
        Font_State &font_state;
        Font_Format &font_format;
        std::vector<Glyph_Draw_Descriptor> gdds;
        const size_t code_point_count;
        Vec2I32 cursor;
        int32_t last_glyph_right;
        size_t line_start_index = 0;
        size_t line_count = 1;
        std::string_view::iterator text_it;

        Draw_Text_Loop_State(std::string_view &text, RectI32 container, Alignment alignment, otf::Format format, Font_State &font_state, Font_Format &font_format);
        void do_draw_text_loop_iteration(Renderer *renderer, size_t i);
        void do_draw_text_epilogue(Renderer *renderer, Vec4F colour);
    };

    Draw_Text_Loop_State get_draw_text_loop_state(std::string_view font_name, std::string_view &text, uint32_t text_size, RectI32 container, Alignment alignment);
    Font_State &get_font_state(std::string_view font_name);
    static uint32_t get_glyph_id(Renderer::Font_State &font_state, uint32_t code_point);
    static Font_Format &get_font_format(Font_State &font_state, const otf::Format &format);
    const Glyph_Descriptor &get_glyph_descriptor(Font_State &font_state, Font_Format &font_format, uint32_t code_point);
    static void do_horizontal_layout(std::span<Glyph_Draw_Descriptor> gdds, int32_t line_width, Alignment alignment, RectI32 container);
    static void do_vertical_layout(std::span<Glyph_Draw_Descriptor> glyph_descriptors, size_t line_count, RectI32 container, const otf::Metrics &metrics, Alignment alignment);

    Text_State text_state;

    void upload_pending_bitmaps();
    void update();
    void create_backbuffers();
    void wait_for_previous_frame();
    void init_pipelines();

    template <typename T>
    void upload_vertices(Pipeline<T> &pipeline) {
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
};