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

float hollow_rounded_rect_sdf(float2 pos, float2 centre, float2 outer_dims, float2 inner_dims, float4 radius) {
    float outer_mag = min(1.0f, -rounded_rect_sdf(pos.xy, centre, outer_dims, radius));
    float inner_mag = max(0.0f, -rounded_rect_sdf(pos.xy, centre, inner_dims, radius));
    float mag = outer_mag - inner_mag;
    return mag;
}

struct PSInput {
    float4 colour : COLOR;
    float4 radius : RADIUS;
    float4 pos : SV_POSITION;
    float2 centre : CENTRE;
    float2 outer_dims : OUTER_DIMENSIONS;
    float2 inner_dims : INNER_DIMENSIONS;
};

PSInput VSMain(float4 colour : COLOR, float4 radius : RADIUS, float4 pos : SV_POSITION, float2 centre : CENTRE, float2 outer_dims : OUTER_DIMENSIONS, float2 inner_dims : INNER_DIMENSIONS) {
    PSInput result;
    result.pos = pos;
    result.colour = colour;
    result.centre = centre;
    result.outer_dims = outer_dims;
    result.inner_dims = inner_dims;
    result.radius = radius;
    return result;
}

float4 PSMain(PSInput input) : SV_TARGET {
    float mag = hollow_rounded_rect_sdf(input.pos.xy, input.centre, input.outer_dims, input.inner_dims, input.radius);
    return float4(input.colour.xyz, mag * input.colour.w);
}