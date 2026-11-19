#pragma once

#include <common/rect.hpp>
#include <common/synchronisation.hpp>

namespace renderer {

struct Renderer;
struct NV12_Render_State;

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

}

using Renderer = renderer::Renderer;
using NV12_Render_State = renderer::NV12_Render_State;

using RectF = Rect<float>;
using RectI32 = Rect<int32_t>;
using Vec2I32 = Vector_2D<int32_t>;
using Vec2U32 = Vector_2D<uint32_t>;
using Vec2F = Vector_2D<float>;
using Vec4F = Vector_4D<float>;

struct Wrapper;
struct Window;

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

struct NV12_Render_State {
    Microsoft::WRL::ComPtr<ID3D12Resource> buffer; // Contains packed NV12 texture data.
    Microsoft::WRL::ComPtr<ID3D12Resource> texture;
    Heap_Reference srv;
    Heap_Reference uav;
    Vec2U32 dimensions{};
    renderer::Renderer *renderer = nullptr; // For reference counting. Assumes the renderer doesn't go out of scope before this does and that the renderer pointer is stable.
    NV12_Render_State(Microsoft::WRL::ComPtr<ID3D12Resource> &&buffer, Microsoft::WRL::ComPtr<ID3D12Resource> &&texture, Heap_Reference &&srv, Heap_Reference &&uav, Vec2U32 dimensions, renderer::Renderer *renderer);
    operator bool() const;
    std::array<Texture_Vertex, 6> get_vertices(Vec2U32 window_dimensions, RectF rect);
    uint32_t get_width(uint32_t available_height) const;
private:
    static void check_coordinates(Vec2F top_left, Vec2F bottom_right);
};

}

template <typename T>
struct Thread_Initialisation_Lock {
    T *object;

    Thread_Initialisation_Lock(T *object) : object{ object } {}

    void signal() {
        initialised_event.signal();
    }

    void wait() {
        initialised_event.wait();
        initialised_event.~event();
    }

    ~Thread_Initialisation_Lock() {
        check_on_destroy();
    }
private:
    void check_on_destroy() {
        if (initialised_event) {
            throw std::runtime_error("Wait for thread to signal initialisation");
        }
    }

    lib::event initialised_event;
};

enum class Text_Alignment {
    Left,
    Centre,
    Right,
};

enum class Paragraph_Alignment {
    Top,
    Middle,
    Bottom,
};

struct Alignment {
    Text_Alignment text;
    Paragraph_Alignment paragraph;
    Alignment(Text_Alignment text = Text_Alignment::Left, Paragraph_Alignment paragraph = Paragraph_Alignment::Top);
};