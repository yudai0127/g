#include "Water.hlsli"

Texture2D RippleDisplacementMap : register(t6);
SamplerState linearSmp : register(s1);

VSOutput main(VSInput input)
{
    VSOutput o;

    float4 wp = mul(float4(input.Position, 1.0f), gWorld);
    float3 worldPos0 = wp.xyz;

    float3 worldPos, worldN, worldT, worldB;
    ApplyGerstner(worldPos0, worldPos, worldN, worldT, worldB);

   
    float rippleHeight = RippleDisplacementMap.SampleLevel(linearSmp, input.TexCoord, 0).x;
    worldPos.y += rippleHeight * rippleParams.x;

    float4 clip = mul(float4(worldPos, 1.0f), gViewProjection);
    o.SVPosition = clip;
    o.ClipPos = clip; 
    o.WorldPos = worldPos;
    o.WorldNorm = worldN;
    o.WorldTangent = worldT;
    o.WorldBitangent = worldB;
    o.UV = input.TexCoord;
    return o;
}