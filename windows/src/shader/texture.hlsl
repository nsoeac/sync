struct PSInput {
    float4 position : SV_POSITION;
    float2 uv : TEXCOORD;
};

SamplerState g_sampler : register(s0);
Texture2D<float4> texture : register(t0);

PSInput VSMain(float4 position : SV_POSITION, float2 uv : TEXCOORD) {
    PSInput result;
    result.position = position;
    result.uv = uv;
    return result;
}

float4 PSMain(PSInput input) : SV_TARGET {
    return texture.Sample(g_sampler, input.uv);
}