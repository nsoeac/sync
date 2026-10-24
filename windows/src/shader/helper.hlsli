float4 ndcs(float2 pixel_coordinates, uint2 dimensions) {
    float2 ndcs;
    ndcs.x = (pixel_coordinates.x / dimensions.x) * 2.0f - 1.0f;
    ndcs.y = ((dimensions.y - pixel_coordinates.y) / dimensions.y) * 2.0f - 1.0f;
    return float4(ndcs, 0.0f, 1.0f);
}