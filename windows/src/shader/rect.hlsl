float rounded_rect_sdf(float2 pos, float2 centre, float2 dims, float4 radius) {
    float2 offset = centre - pos;
    radius.xy = (offset.y > 0.0f) ? radius.xy : radius.wz;
    radius.x = (offset.x > 0.0f) ? radius.x : radius.y;
    float2 bbox_offset = abs(offset) - dims + radius.x;
    float bbox_distance = min(max(bbox_offset.x, bbox_offset.y), 0.0f);
    float corner_distance = length(max(bbox_offset, 0.0f));
    float mag = bbox_distance + corner_distance - radius.x;
    return mag;
}

float hollow_rounded_rect_sdf(float2 position, float2 centre, float2 dimensions, float thickness, float4 radius) {
    float2 centreline_offset = dimensions - (thickness * 0.5f);
    float4 corners = max(0.0f, radius - (thickness * 0.5f));
    float distance = rounded_rect_sdf(position, centre, centreline_offset, corners);
    return abs(distance) - (thickness * 0.5f);
}

float4 ndcs(float4 position, uint2 dimensions) {
    float2 ndcs;
    ndcs.x = (position.x / dimensions.x) * 2.0f - 1.0f;
    ndcs.y = ((dimensions.y - position.y) / dimensions.y) * 2.0f - 1.0f;
    return float4(ndcs, 0.0f, 1.0f);
}

struct PSInput {
    float4 position : SV_POSITION;
    float4 colour : COLOR;
    float2 centre : CENTRE;
    float2 dimensions : DIMENSIONS;
    float thickness : THICKNESS;
    float4 radius : RADIUS;
};

cbuffer Window_Dimensions : register(b0) {
    uint2 window_dimensions;
};

PSInput VSMain(float4 position : SV_POSITION, float4 colour : COLOR, float2 centre : CENTRE, float2 dimensions : DIMENSIONS, float thickness : THICKNESS, float4 radius : RADIUS) {
    PSInput result;
    // Position is passed in as pixel coordinates.
    result.position = ndcs(position, window_dimensions);
    result.colour = colour;
    result.centre = centre;
    result.dimensions = dimensions;
    result.thickness = thickness;
    result.radius = radius;
    return result;
}

float4 PSMain(PSInput input) : SV_TARGET {
    float magnitude = hollow_rounded_rect_sdf(input.position.xy, input.centre, input.dimensions, input.thickness, input.radius);
    float alpha = 1.0f - smoothstep(-0.5f, 0.5f, magnitude);
    return float4(input.colour.xyz, alpha * input.colour.w);
}