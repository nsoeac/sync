float rounded_rect_sdf(float2 position, float2 centre, float2 dimensions, float4 radius) {
    float2 offset = centre - position;
    radius.xy = (offset.y > 0.0f) ? radius.xy : radius.wz;
    radius.x = (offset.x > 0.0f) ? radius.x : radius.y;
    float2 bounding_box_offset = abs(offset) - dimensions + radius.x;
    float bounding_box_distance = min(max(bounding_box_offset.x, bounding_box_offset.y), 0.0f);
    float corner_distance = length(max(bounding_box_offset, 0.0f));
    float magnitude = bounding_box_distance + corner_distance - radius.x;
    return magnitude;
}