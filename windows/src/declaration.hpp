#pragma once

#include <common/geometry.hpp>
#include <common/synchronisation.hpp>

namespace renderer {

struct Renderer;
struct NV12_Render_State;

}

using Renderer = renderer::Renderer;
using NV12_Render_State = renderer::NV12_Render_State;

using RectF = Rect<float>;
using RectI32 = Rect<int32_t>;
using Vec2I32 = Vector_2D<int32_t>;
using Vec2U32 = Vector_2D<uint32_t>;
using Vec2F = Vector_2D<float>;
using Vec4F = Vector_4D<float>;

struct Application;
struct Window;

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