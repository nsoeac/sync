#include "mask.hlsli"

struct PSInput {
    float4 position : SV_POSITION;
    float4 colour : COLOR;
};

SamplerState point_sampler : register(s0);
Texture2D<float4> mask : register(t0);

cbuffer Window_Dimensions : register(b0) {
    uint2 window_dimensions;
};

PSInput VSMain(float4 position : SV_POSITION, float4 colour : COLOR) {
    PSInput result;
    result.position = position;
    result.colour = colour;
    return result;
}

float4 PSMain(PSInput input) : SV_TARGET {
    return get_masked(mask, point_sampler, input.position.xy, window_dimensions, input.colour);
}