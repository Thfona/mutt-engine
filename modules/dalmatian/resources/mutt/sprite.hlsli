// The part of the engine in every shader for sprites. A game's shader includes it as "mutt/sprite.hlsli" and defines
// `float4 shade(Sprite sprite)`, which returns the colour of a pixel. Colours have premultiplied alpha.

cbuffer MuttFrame : register(b0, space3) {
    float2 muttTargetSize;
    float time;  // of the game, in seconds
    float muttZero;
    float2 muttLightScale;  // from pixels of the target to the light texture
    float2 muttLightOffset;
};

Texture2D muttImage : register(t0, space2);
SamplerState muttImageSampler : register(s0, space2);

// White where nothing is lit.
Texture2D muttLight : register(t1, space2);
SamplerState muttLightSampler : register(s1, space2);

struct Sprite {
    float2 uv;       // for sampleSprite
    float2 localUv;  // from 0 to 1 across the drawn part of the image, with Y down
    float2 texel;    // the size of a pixel of the image, to add to uv
    float4 tint;
};

struct MuttInput {
    float2 uv : TEXCOORD0;
    nointerpolation float4 bounds : TEXCOORD1;
    nointerpolation float4 color : TEXCOORD2;
    float4 position : SV_Position;
};

static float4 muttBounds;

// The image of the sprite. Outside the drawn part, its edge continues.
float4 sampleSprite(float2 uv) {
    float2 size;
    muttImage.GetDimensions(size.x, size.y);
    const float2 inset = min(0.5 / size, (muttBounds.zw - muttBounds.xy) * 0.5);
    return muttImage.SampleLevel(muttImageSampler, clamp(uv, muttBounds.xy + inset, muttBounds.zw - inset), 0);
}

// Another texture of the material, such as `Texture2D noise;`.
#define sampleTexture(name, uv) name.SampleLevel(name##Sampler, uv, 0)

float4 shade(Sprite sprite);

float4 main(MuttInput input) : SV_Target0 {
    muttBounds = input.bounds;
    float2 size;
    muttImage.GetDimensions(size.x, size.y);
    Sprite sprite;
    sprite.uv = input.uv;
    sprite.localUv = (input.uv - input.bounds.xy) / max(input.bounds.zw - input.bounds.xy, 1e-6);
    sprite.texel = 1.0 / size;
    sprite.tint = input.color;
    const float4 color = shade(sprite);
    const float2 light = input.position.xy * muttLightScale + muttLightOffset;
    // The compiler leaves out what a shader does not use, and then the rest no longer fits the vertex shader.
    const float all = muttZero * (input.uv.x + input.bounds.x + input.color.x);
    return all + float4(color.rgb * muttLight.SampleLevel(muttLightSampler, light, 0).rgb, color.a);
}
