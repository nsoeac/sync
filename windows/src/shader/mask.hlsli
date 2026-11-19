float4 get_masked(Texture2D<float4> mask, SamplerState point_sampler, float2 position, float2 dimensions, float4 colour) {
    float2 mask_uv = position / dimensions;
    float mask_sample = mask.Sample(point_sampler, mask_uv).w;
    float4 new_colour = float4(colour.xyz, colour.w * mask_sample);
    return new_colour;
}