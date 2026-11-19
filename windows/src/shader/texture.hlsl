struct PSInput {
    float4 position : SV_POSITION;
    float2 uv : TEXCOORD;
};

SamplerState point_sampler : register(s0);
SamplerState g_sampler : register(s1);
Texture2D<float4> mask : register(t0);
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

float4 get_masked(float2 pixel_position, float4 colour) {
    float2 mask_uv = pixel_position / window_dimensions;
    float mask_sample = mask.Sample(point_sampler, mask_uv).w;
    float4 new_colour = float4(colour.xyz, colour.w * mask_sample);
    return new_colour;
}

float4 PSMain(PSInput input) : SV_TARGET {
    float4 texture_sample = texture.Sample(g_sampler, input.uv);
    float4 masked = get_masked(input.position.xy, texture_sample);
    return masked;
}