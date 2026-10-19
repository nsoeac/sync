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
    float4 position : SV_POSITION;
    float4 colour : COLOR;
    float2 centre : CENTRE;
    float2 outer_dimensions : OUTER_DIMENSIONS;
    float2 inner_dimensions : INNER_DIMENSIONS;
    float4 radius : RADIUS;
};

PSInput VSMain(float4 position : SV_POSITION, float4 colour : COLOR, float2 centre : CENTRE, float2 outer_dimensions : OUTER_DIMENSIONS, float2 inner_dimensions : INNER_DIMENSIONS, float4 radius : RADIUS) {
    PSInput result;
    result.position = position;
    result.colour = colour;
    result.centre = centre;
    result.outer_dimensions = outer_dimensions;
    result.inner_dimensions = inner_dimensions;
    result.radius = radius;
    return result;
}

float4 PSMain(PSInput input) : SV_TARGET {
    float mag = hollow_rounded_rect_sdf(input.position.xy, input.centre, input.outer_dimensions, input.inner_dimensions, input.radius);
    return float4(input.colour.xyz, mag * input.colour.w);
}