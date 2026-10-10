#include "nv12.hlsli"

ByteAddressBuffer subsampled_texture : register(t0);

cbuffer image_dimensions : register(b0) {
    uint2 dimensions;
};

struct PSInput {
    float4 position : SV_POSITION;
};

PSInput VSMain(float4 position : SV_Position) {
    PSInput result;
    result.position = position;
    return result;
}

float4 PSMain(PSInput input) : SV_Target {
    uint2 position = uint2(input.position.x, input.position.y);
    return sample_nv12(subsampled_texture, dimensions, position);
}