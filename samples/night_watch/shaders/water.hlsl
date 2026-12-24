// Bands of light that move down the stream. They fit together at the edges of the tiles, because each tile sees whole waves.
#include "mutt/sprite.hlsli"

float speed;
float strength;

float4 shade(Sprite sprite) {
    static const float turn = 6.2831853;
    float4 image = sampleSprite(sprite.uv) * sprite.tint;
    float bend = sin(sprite.localUv.x * turn) * 0.12;
    float wave = sin((sprite.localUv.y + bend - time * speed) * turn);
    // Only the water, and not the bank, which is less blue than green.
    float water = saturate((image.b - image.g) * 8.0);
    return float4(image.rgb * (1.0 + wave * strength * water), image.a);
}
