// The visible part of an image in one colour, to be laid over the same image.
// Colours are premultiplied and stay in sRGB (docs/specs/dalmatian.md §3).
Texture2D image : register(t0, space2);
SamplerState imageSampler : register(s0, space2);

struct Input {
    float2 uv : TEXCOORD0;
    nointerpolation float4 bounds : TEXCOORD1;
    nointerpolation float4 color : TEXCOORD2;
};

float4 main(Input input) : SV_Target0 {
    // Keeps to the centres of the outermost pixels, so that neighbours in the same image never show.
    float2 size;
    image.GetDimensions(size.x, size.y);
    const float2 inset = min(0.5 / size, (input.bounds.zw - input.bounds.xy) * 0.5);
    const float2 uv = clamp(input.uv, input.bounds.xy + inset, input.bounds.zw - inset);
    return image.Sample(imageSampler, uv).a * input.color;
}
