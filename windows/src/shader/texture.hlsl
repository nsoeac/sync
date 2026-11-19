#include "mask.hlsli"

struct PSInput {
    float4 position : SV_POSITION;
    float2 uv : TEXCOORD;
};

SamplerState point_sampler : register(s0);
Texture2D<float4> mask : register(t0);
SamplerState g_sampler : register(s1);
Texture2D<float4> texture : register(t1);

cbuffer Window_Dimensions : register(b0) {
    uint2 window_dimensions;
};

PSInput VSMain(float4 position : SV_POSITION, float2 uv : TEXCOORD) {
    PSInput result;
    result.position = position;
    result.uv = uv;
    return result;
}

float4 PSMain(PSInput input) : SV_TARGET {
    float4 texture_sample = texture.Sample(g_sampler, input.uv);
    float4 masked = get_masked(mask, point_sampler, input.position.xy, window_dimensions, texture_sample);
    return masked;
}