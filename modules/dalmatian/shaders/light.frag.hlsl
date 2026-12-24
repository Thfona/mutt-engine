// The strength of a light, which is added to that of the others (docs/specs/dalmatian.md §7.11).
struct Input {
    float2 offset : TEXCOORD0;
    nointerpolation float falloff : TEXCOORD1;
    nointerpolation float4 color : TEXCOORD2;
};

float4 main(Input input) : SV_Target0 {
    const float rest = 1.0 - dot(input.offset, input.offset);
    return rest > 0.0 ? input.color * pow(rest, input.falloff) : float4(0.0, 0.0, 0.0, 0.0);
}
