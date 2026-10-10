#include "nv12.hlsli"

ByteAddressBuffer subsampled_texture : register(t0);
RWTexture2D<float4> output_texture : register(u0);

cbuffer image_dimensions : register(b0) {
    uint2 dimensions;
};

[numthreads(8, 8, 1)]
void CSMain(uint3 dispatch_thread_id : SV_DispatchThreadID) {
    uint2 position = dispatch_thread_id.xy;
    uint width;
    uint height;
    output_texture.GetDimensions(width, height);
    if ((position.x >= width) ||
        (position.y >= height)) {
        return;
    }
    
    output_texture[position] = sample_nv12(subsampled_texture, dimensions, position);
}