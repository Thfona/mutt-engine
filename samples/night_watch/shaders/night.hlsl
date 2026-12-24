// Darkens the corners of the picture.
#include "mutt/screen.hlsli"

float strength;

float4 shade(float2 uv) {
    float4 image = sampleScreen(uv);
    float2 from = uv - 0.5;
    image.rgb *= 1.0 - saturate(dot(from, from) * 2.0) * strength;
    return image;
}
