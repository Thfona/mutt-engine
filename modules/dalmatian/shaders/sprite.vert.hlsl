// One instance is one sprite: a unit square that is moved into the world.
cbuffer View : register(b0, space1) {
    float4 rowX;  // world to clip space
    float4 rowY;
};

struct Input {
    float2 xAxis : TEXCOORD0;
    float2 yAxis : TEXCOORD1;
    float2 position : TEXCOORD2;
    float4 uv : TEXCOORD3;  // left, top, right, bottom
    float4 color : TEXCOORD4;
    uint corner : SV_VertexID;
};

struct Output {
    float2 uv : TEXCOORD0;
    nointerpolation float4 bounds : TEXCOORD1;
    nointerpolation float4 color : TEXCOORD2;
    float4 position : SV_Position;
};

Output main(Input input) {
    const float2 corner = float2(input.corner & 1, input.corner >> 1);  // Y up
    const float3 world = float3(input.xAxis * corner.x + input.yAxis * corner.y + input.position, 1.0);
    Output output;
    output.position = float4(dot(rowX.xyz, world), dot(rowY.xyz, world), 0.0, 1.0);
    output.uv = lerp(input.uv.xy, input.uv.zw, float2(corner.x, 1.0 - corner.y));
    output.bounds = float4(min(input.uv.xy, input.uv.zw), max(input.uv.xy, input.uv.zw));
    output.color = float4(input.color.rgb * input.color.a, input.color.a);
    return output;
}
