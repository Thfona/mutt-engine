// The part of the engine in every full-screen effect. A game's shader includes it as "mutt/screen.hlsli" and defines
// `float4 shade(float2 uv)`, which returns the colour of a pixel. Colours have premultiplied alpha.

cbuffer MuttFrame : register(b0, space3) {
    float2 screenSize;  // in pixels
    float time;         // of the game, in seconds
};

Texture2D muttImage : register(t0, space2);
SamplerState muttImageSampler : register(s0, space2);

struct MuttInput {
    float2 uv : TEXCOORD0;
};

// The picture so far. 0, 0 is the top left, and 1, 1 the bottom right.
float4 sampleScreen(float2 uv) { return muttImage.SampleLevel(muttImageSampler, uv, 0); }

// Another texture of the material, such as `Texture2D noise;`.
#define sampleTexture(name, uv) name.SampleLevel(name##Sampler, uv, 0)

float4 shade(float2 uv);

float4 main(MuttInput input) : SV_Target0 { return shade(input.uv); }
