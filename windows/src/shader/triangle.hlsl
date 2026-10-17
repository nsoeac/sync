struct PSInput {
    float4 position : SV_POSITION;
    float4 colour : COLOR;
};

PSInput VSMain(float4 position : SV_POSITION, float4 colour : COLOR) {
    PSInput result;
    result.position = position;
    result.colour = colour;
    return result;
}

float4 PSMain(PSInput input) : SV_TARGET {
    return input.colour;
}