#include "mask.hlsli"

struct PSInput {
    float4 position : SV_POSITION;
    float4 colour : COLOR;
    float2 uv : TEXCOORD;
    uint srv_index : SRV_INDEX;
};

SamplerState point_sampler : register(s0);
Texture2D<float4> mask : register(t0);

cbuffer Window_Dimensions : register(b0) {
    uint2 window_dimensions;
};

PSInput VSMain(float4 position : SV_POSITION, float4 colour: COLOR, float2 uv : TEXCOORD, uint srv_index : SRV_INDEX) {
    PSInput result;
    result.position = position;
    result.colour = colour;
    result.uv = uv;
    result.srv_index = srv_index;
    return result;
}

float4 PSMain(PSInput input) : SV_TARGET {
    Texture2D srv = ResourceDescriptorHeap[NonUniformResourceIndex(input.srv_index)];
    float4 unmasked = srv.Sample(point_sampler, input.uv).r * input.colour;
    float4 masked = get_masked(mask, point_sampler, input.position.xy, window_dimensions, unmasked);
    return masked;
}