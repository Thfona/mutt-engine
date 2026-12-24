// Shows where something is whose material cannot be used.
Texture2D image : register(t0, space2);
SamplerState imageSampler : register(s0, space2);

float4 main() : SV_Target0 { return float4(1.0, 0.0, 1.0, 1.0); }
