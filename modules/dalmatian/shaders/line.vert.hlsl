cbuffer View : register(b0, space1) {
    float4 rowX;  // world to clip space
    float4 rowY;
};

struct Input {
    float2 position : TEXCOORD0;
    float4 color : TEXCOORD1;
};

struct Output {
    float4 color : TEXCOORD0;
    float4 position : SV_Position;
};

Output main(Input input) {
    const float3 world = float3(input.position, 1.0);
    Output output;
    output.position = float4(dot(rowX.xyz, world), dot(rowY.xyz, world), 0.0, 1.0);
    output.color = float4(input.color.rgb * input.color.a, input.color.a);
    return output;
}
