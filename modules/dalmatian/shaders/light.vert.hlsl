// One instance is one light: a square around its centre.
cbuffer View : register(b0, space1) {
    float4 rowX;  // world to clip space
    float4 rowY;
};

struct Input {
    float2 position : TEXCOORD0;
    float2 shape : TEXCOORD1;  // radius, falloff
    float4 color : TEXCOORD2;
    uint corner : SV_VertexID;
};

struct Output {
    float2 offset : TEXCOORD0;  // from the centre, where 1 is the radius
    nointerpolation float falloff : TEXCOORD1;
    nointerpolation float4 color : TEXCOORD2;
    float4 position : SV_Position;
};

Output main(Input input) {
    const float2 corner = float2(input.corner & 1, input.corner >> 1) * 2.0 - 1.0;
    const float3 world = float3(input.position + corner * input.shape.x, 1.0);
    Output output;
    output.offset = corner;
    output.falloff = input.shape.y;
    output.color = input.color;
    output.position = float4(dot(rowX.xyz, world), dot(rowY.xyz, world), 0.0, 1.0);
    return output;
}
