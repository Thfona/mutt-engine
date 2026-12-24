// The sprite shader for layers with lights. See sprite.frag.hlsl.
cbuffer Frame : register(b0, space3) {
    float2 targetSize;
    float time;
    float unused;
    float2 lightScale;  // from pixels of the target to the light texture
    float2 lightOffset;
};

Texture2D image : register(t0, space2);
SamplerState imageSampler : register(s0, space2);
Texture2D light : register(t1, space2);
SamplerState lightSampler : register(s1, space2);

struct Input {
    float2 uv : TEXCOORD0;
    nointerpolation float4 bounds : TEXCOORD1;
    nointerpolation float4 color : TEXCOORD2;
    float4 position : SV_Position;
};

float4 main(Input input) : SV_Target0 {
    float2 size;
    image.GetDimensions(size.x, size.y);
    const float2 inset = min(0.5 / size, (input.bounds.zw - input.bounds.xy) * 0.5);
    const float2 uv = clamp(input.uv, input.bounds.xy + inset, input.bounds.zw - inset);
    const float4 color = image.Sample(imageSampler, uv) * input.color;
    return float4(color.rgb * light.Sample(lightSampler, input.position.xy * lightScale + lightOffset).rgb, color.a);
}
