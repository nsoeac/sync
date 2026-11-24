#pragma once

#include "../declaration.hpp"
#include "../font/font.hpp"

#include <common/map.hpp>

namespace renderer {

struct Vertex {
    float x;
    float y;
    float r;
    float g;
    float b;
    float a;
};

struct Texture_Vertex {
    float x;
    float y;
    float u;
    float v;
};

struct Text_Vertex {
    float x;
    float y;
    float r;
    float g;
    float b;
    float a;
    float u;
    float v;
    uint32_t srv_index;
};

struct Rect_Vertex {
    Vec2F position;
    Vec4F colour;
    Vec2F centre;
    Vec2F dimensions;
    float thickness;
    Vec4F radius;
};

struct Filled_Rect_Vertex {
    Vec2F position;
    Vec4F colour;
    Vec2F centre;
    Vec2F dimensions;
    Vec4F radius;
};

struct Heap_Reference {
    Heap_Reference() = default;
    Heap_Reference(Heap_Reference &&other);
    Heap_Reference &operator=(Heap_Reference &&other);
    ~Heap_Reference();
    uint32_t index() const;
private:
    friend struct Heap;
    uint32_t index_ = UINT32_MAX;
    explicit Heap_Reference(uint32_t index);
    Heap_Reference(const Heap_Reference &other);
};

struct Heap {
    [[nodiscard]] Heap_Reference get_reference();
    [[nodiscard]] Heap_Reference duplicate_reference(const Heap_Reference &reference);
    void destroy_reference(Heap_Reference &&reference);
private:
    struct Reference {
        uint32_t count = 1;
    };

    friend struct Renderer;
    std::mutex mutex;
    std::vector<Reference> references;
    std::vector<uint32_t> free_indices;
    Microsoft::WRL::ComPtr<ID3D12DescriptorHeap> resource;
};

struct NV12_Render_State {
    Microsoft::WRL::ComPtr<ID3D12Resource> buffer; // Contains packed NV12 texture data.
    Microsoft::WRL::ComPtr<ID3D12Resource> texture;
    Heap_Reference srv;
    Heap_Reference uav;
    Vec2U32 dimensions{};
    renderer::Renderer *renderer = nullptr; // For reference counting. Assumes the renderer doesn't go out of scope before this does and that the renderer pointer is stable.
    NV12_Render_State(Microsoft::WRL::ComPtr<ID3D12Resource> &&buffer, Microsoft::WRL::ComPtr<ID3D12Resource> &&texture, Heap_Reference &&srv, Heap_Reference &&uav, Vec2U32 dimensions, renderer::Renderer *renderer);
    operator bool() const;
    uint32_t get_width(uint32_t available_height) const;
};

float x_ndc(uint32_t width, float x);
float y_ndc(uint32_t height, float y);
Vec2F point_ndc(uint32_t width, uint32_t height, Vec2F point);
std::array<Texture_Vertex, 6> texture_vertices(RectF ndcs);
std::array<Text_Vertex, 6> text_vertices(RectF ndcs, Vec4F colour, uint32_t srv_index);
RectF offset_rect_for_border(RectF rect, float thickness);

template <typename T>
struct Vertices {
    std::vector<T> buffer;
    D3D12_VERTEX_BUFFER_VIEW view = {};
    Microsoft::WRL::ComPtr<ID3D12Resource> resource;
    void reset();
    uint32_t view_size() const;
    uint32_t buffer_size() const;
};

template <typename T, typename Vertex_State = typename std::conditional<std::same_as<T, std::monostate>, std::monostate, Vertices<T>>::type>
struct Pipeline {
    Microsoft::WRL::ComPtr<ID3D12PipelineState> state;
    Microsoft::WRL::ComPtr<ID3D12RootSignature> root_signature;
    Vertex_State vertices;
    uint32_t vertex_size() const;
};

using Compute_Pipeline = Pipeline<std::monostate>;

struct Texture_Reference {
    Heap_Reference srv;
    Texture_Reference() noexcept = default;
    Texture_Reference(Heap_Reference &&srv) noexcept;
};

struct Triangle_Drawable {
    uint32_t vertex_count = 3;
};

struct Rect_Drawable {
    uint32_t vertex_count = 6;
};

struct Text_Drawable {
    uint32_t vertex_count = 6;
};

struct Filled_Rect_Drawable : Rect_Drawable {};

struct Enable_Mask {};
struct Disable_Mask {};
struct Clear_Mask {};
struct Target_Mask {};
struct Untarget_Mask {};

struct Resource {
    Microsoft::WRL::ComPtr<ID3D12Resource> resource;
    uint32_t srv_index = UINT32_MAX;
    Resource(Microsoft::WRL::ComPtr<ID3D12Resource> &&resource);
};

struct Mask_Resource {
    Microsoft::WRL::ComPtr<ID3D12Resource> resource;
    Heap_Reference srv;
    uint32_t rtv_index = UINT32_MAX;

    Mask_Resource() = default;

    Mask_Resource(Microsoft::WRL::ComPtr<ID3D12Resource> &&resource, Heap_Reference &&srv, uint32_t rtv_index) : resource{ std::move(resource) }, srv{ std::move(srv) }, rtv_index{ rtv_index } {}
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
    Vec2U32 window_dimensions{ 1280, 720 };

    Renderer(struct Wrapper *wrapper);
    void update_dimensions(uint32_t width, uint32_t height);
    void draw_nv12(NV12_Render_State *state, RectF rect);
    void draw_text(std::string_view font, std::string_view text, uint32_t text_size, RectI32 container, Alignment alignment, Vec4F colour);
    uint32_t get_text_height(std::string_view font_name, std::string_view text, uint32_t text_size, uint32_t width);
    uint32_t get_text_width(std::string_view font_name, std::string_view text, uint32_t text_size);
    void draw_text_and_cursor(std::string_view font, std::span<const uint32_t> code_points, uint32_t text_size, RectI32 container, Alignment alignment, Vec4F colour, size_t text_cursor_character_index);
    void draw_texture(uint32_t srv_index, Vec4F colour, RectI32 rect);
    void draw_triangle(Vec2F first_point, Vec2F second_point, Vec2F third_point, Vec4F colour);
    void draw_rounded_rect(RectF rect, Vec4F colour, uint32_t thickness, Vec4F radius);
    void fill_rounded_rect(RectF rect, Vec4F colour, Vec4F radius);
    void draw_rect(RectF rect, Vec4F colour);
    void enable_mask();
    void disable_mask();
    void clear_mask();
    void target_mask();
    void untarget_mask();
    [[nodiscard]] NV12_Render_State create_nv12_render_state(Vec2U32 texture_dimensions);
    void destroy_nv12_render_state(NV12_Render_State &&render_state);
    [[nodiscard]] Heap_Reference upload_bitmap(std::vector<std::byte> &&data, uint32_t width, uint32_t height);
    void render();
private:
    using Drawable = std::variant<NV12_Render_State *, Text_Drawable, Triangle_Drawable, Rect_Drawable, Filled_Rect_Drawable, Enable_Mask, Disable_Mask, Clear_Mask, Target_Mask, Untarget_Mask>;
    static constexpr uint32_t FRAME_COUNT = 2;
    static constexpr uint32_t MASK_RTV_INDEX = FRAME_COUNT;
    static constexpr uint32_t MASK_PLACEHOLDER_RTV_INDEX = FRAME_COUNT + 1;
    static constexpr uint32_t NUM_THREADS_X = 8;
    static constexpr uint32_t NUM_THREADS_Y = 8;
    static const DXGI_FORMAT SWAP_CHAIN_FORMAT = DXGI_FORMAT_R8G8B8A8_UNORM;
    const D3D12_HEAP_PROPERTIES UPLOAD_HEAP_PROPERTIES = CD3DX12_HEAP_PROPERTIES(D3D12_HEAP_TYPE_UPLOAD);
    const D3D12_HEAP_PROPERTIES DEFAULT_HEAP_PROPERTIES = CD3DX12_HEAP_PROPERTIES(D3D12_HEAP_TYPE_DEFAULT);
    static constexpr uint32_t TEXT_PIPELINE_PER_DRAW_VERTICES = 6;

    Microsoft::WRL::ComPtr<ID3D12Device> device;
    Microsoft::WRL::ComPtr<IDXGISwapChain3> swap_chain;
    Microsoft::WRL::ComPtr<ID3D12DescriptorHeap> rtv_heap; // FRAME_COUNT backbuffers followed by mask followed by mask_placeholder.
    uint32_t rtv_descriptor_size = 0;
    uint32_t dpi = 96; // TODO: Get DPI via Window events.
    D3D12_VIEWPORT viewport = CD3DX12_VIEWPORT(0.0f, 0.0f, static_cast<float>(window_dimensions.x), static_cast<float>(window_dimensions.y));
    D3D12_RECT scissor{ 0, 0, static_cast<long>(window_dimensions.x), static_cast<long>(window_dimensions.y) };
    std::array<Microsoft::WRL::ComPtr<ID3D12Resource>, FRAME_COUNT> backbuffers;

    std::vector<Resource> resources;
    Microsoft::WRL::ComPtr<ID3D12DescriptorHeap> dsv_heap;
    Microsoft::WRL::ComPtr<ID3D12Resource> depth_stencil_buffer;
    Heap cbv_srv_uav_heap;
    Mask_Resource mask_resource;
    Mask_Resource mask_placeholder_resource;
    uint32_t cbv_srv_uav_descriptor_size = 0;

    Microsoft::WRL::ComPtr<ID3D12CommandAllocator> command_allocator;
    Microsoft::WRL::ComPtr<ID3D12CommandQueue> command_queue;
    Microsoft::WRL::ComPtr<ID3D12GraphicsCommandList> graphics_command_list;
    Pipeline<Text_Vertex> text_pipeline;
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

    struct Glyph_Descriptor {
        uint32_t advance;
        RectI32 rect{};
        renderer::Heap_Reference srv;
    };

    struct Glyph_Draw_Descriptor {
        RectI32 rect{};
        uint32_t srv_index;
    };

    struct Font_Format {
        otf::Metrics metrics;
        Ordered_Map<uint32_t, Glyph_Descriptor> glyph_descriptors; // Indexed by glyph ID.
    };

    struct Font_State {
        otf::Font font;
        Ordered_Map<uint32_t, uint32_t> glyph_indices; // Indexed by code point.
        Ordered_Map<otf::Format, Font_Format> formats;
        Font_State(otf::Font &&font);
    };

    struct Text_State {
        Ordered_Map<std::string, Font_State> fonts;
    };

    struct Draw_Text_State {
        Font_State &font_state;
        Font_Format &font_format;
        Draw_Text_State(Font_State &font_state, Font_Format &font_format);
    };

    struct Render_State {
        uint32_t texture_start_vertex = 0;
        uint32_t triangle_start_vertex = 0;
        uint32_t text_start_vertex = 0;
        uint32_t rect_start_vertex = 0;
        uint32_t filled_rect_start_vertex = 0;
        bool mask_enabled = false; // Whether the mask will be used in place of the placeholder mask (all white).
        bool mask_targeted = false; // Whether the mask is the current backbuffer.
        bool mask_drawn = false; // Whether anything has been drawn onto the mask.
    };

    Font_State &get_font_state(std::string_view font_name);
    static uint32_t get_glyph_id(Renderer::Font_State &font_state, uint32_t code_point);
    static Font_Format &get_font_format(Font_State &font_state, const otf::Format &format);
    const Glyph_Descriptor &get_glyph_descriptor(Font_State &font_state, Font_Format &font_format, uint32_t code_point);
    static void do_horizontal_layout(std::span<Glyph_Draw_Descriptor> gdds, int32_t line_width, Alignment alignment, RectI32 container);
    static void do_vertical_layout(std::span<Glyph_Draw_Descriptor> glyph_descriptors, size_t line_count, RectI32 container, const otf::Metrics &metrics, Alignment alignment);
    static int32_t get_vertical_offset(size_t line_count, RectI32 container, const otf::Metrics &metrics, Alignment alignment);
    static int32_t get_horizontal_offset(int32_t line_width, Alignment alignment, RectI32 container);
    std::array<Texture_Vertex, 6> nv12_vertices(RectF rect) const;
    RectF rect_ndcs(RectF rect) const;
    Mask_Resource create_mask_resource(uint32_t rtv_index, const D3D12_CLEAR_VALUE &clear_value);

    Text_State text_state;
    Render_State render_state{};

    void render_texture(uint32_t srv_index);
    void render_text(uint32_t vertex_count);
    void render_nv12(NV12_Render_State *drawable);
    void render_triangle(uint32_t vertex_count);
    void set_mask_graphics_state();

    template <typename T>
    void render_rounded_rect(Pipeline<T> &pipeline, Rect_Drawable &drawable, uint32_t &start_vertex);

    void upload_pending_bitmaps();
    void update();
    void create_backbuffers();
    void create_mask_resources();
    void wait_for_previous_frame();
    void init_pipelines();
    void create_depth_stencil_buffer();

    template <typename T>
    void upload_vertices(Pipeline<T> &pipeline);
};

}