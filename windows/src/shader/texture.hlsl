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

float2 get_window_uv(float2 pixel_coordinates) {
    return (pixel_coordinates + 0.5f) / window_dimensions;
}

PSInput VSMain(float4 position : SV_POSITION, float2 uv : TEXCOORD) {
    PSInput result;
    result.position = position;
    result.uv = uv;
    return result;
}

float4 PSMain(PSInput input) : SV_TARGET {
    float4 texture_sample = texture.Sample(g_sampler, input.uv);
    float2 mask_uv = get_window_uv(input.position.xy);
    float4 mask_sample = mask.Sample(point_sampler, input.position.xy);
    texture_sample.w *= mask_sample.w;
    return texture_sample;
}