// Turns a sprite into one colour, for a moment.
#include "mutt/sprite.hlsli"

float4 color;
float amount;

float4 shade(Sprite sprite) {
    float4 image = sampleSprite(sprite.uv) * sprite.tint;
    return lerp(image, color * image.a, amount);
}
