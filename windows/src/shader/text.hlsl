struct PSInput {
    float4 position : SV_POSITION;
    float4 colour : COLOR;
    float2 uv : TEXCOORD;
    uint srv_index : SRV_INDEX;
};

SamplerState point_sampler : register(s0);

PSInput VSMain(float4 position : SV_POSITION, float4 colour: COLOR, float2 uv : TEXCOORD, uint srv_index : SRV_INDEX) {
    PSInput result;
    result.position = position;
    result.colour = colour;
    result.uv = uv;
    result.srv_index = srv_index;
    return result;
}

float4 PSMain(PSInput input) : SV_TARGET {
    Texture2D srv = ResourceDescriptorHeap[NonUniformResourceIndex(input.srv_index)];
    return srv.Sample(point_sampler, input.uv).r * input.colour;
}