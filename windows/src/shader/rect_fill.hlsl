#include "rect.hlsli"
#include "ndcs.hlsli"

struct PSInput {
    float4 position : SV_POSITION;
    float4 colour : COLOR;
    float2 centre : CENTRE;
    float2 dimensions : DIMENSIONS;
    float4 radius : RADIUS;
};

cbuffer Window_Dimensions : register(b0) {
    uint2 window_dimensions;
};

PSInput VSMain(float4 position : SV_POSITION, float4 colour : COLOR, float2 centre : CENTRE, float2 dimensions : DIMENSIONS, float4 radius : RADIUS) {
    PSInput result;
    result.position = float4(get_ndcs(position.xy, window_dimensions), 0.0f, 1.0f);
    result.colour = colour;
    result.centre = centre;
    result.dimensions = dimensions;
    result.radius = radius;
    return result;
}

float4 PSMain(PSInput input) : SV_TARGET {
    float magnitude = rounded_rect_sdf(input.position.xy, input.centre, input.dimensions, input.radius);
    float alpha = 1.0f - smoothstep(-0.5f, 0.5f, magnitude);
    return float4(input.colour.xyz, alpha * input.colour.w);
}