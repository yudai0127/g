#include "Skymap.hlsli" // 

// サンプラーステートの定義
#define POINT 0
#define LINEAR 1
#define ANISOTROPIC 2
SamplerState sampler_states[3] : register(s0);
TextureCube skybox : register(t0);

// ピクセルシェーダーのメイン関数
float4 main(VS_OUT pin) : SV_TARGET
{
    // 1. 視線方向の計算
    float4 R = mul(float4((pin.texcoord.x * 2.0) - 1.0, 1.0 - (pin.texcoord.y * 2.0), 1.0, 1.0), inverse_view_projection);
    R /= R.w;
    float3 viewDir = normalize(R.xyz);

    // 2. CSで生成済みの空色をサンプリング
    const float lod = 0;
    float3 skyColor = skybox.SampleLevel(sampler_states[LINEAR], viewDir, lod).rgb;

    // 3. 太陽ディスク（Procedural 時は重ねない）
    float3 sunColor = 0.0f;
    if (skyType != 2) // SkyType::Procedural = 2
    {
        // 地表遮蔽判定（raySphereIntersect を使わない）
        float3 oc = cameraPosition;
        float b = dot(oc, sunDirection);
        float c = dot(oc, oc) - planetRadius * planetRadius;
        float discriminant = b * b - c;
        bool sunOccluded = false;
        if (discriminant >= 0.0)
        {
            float tHit = -b - sqrt(discriminant);
            sunOccluded = (tHit > 0.0);
        }

        float sunDot = dot(viewDir, sunDirection);
        float sunHighlight = 0.0f;

        if (!sunOccluded)
        {
            const float SUN_RADIUS_DEG = 0.30f;
            const float SUN_SOFT_DEG = 0.20f;
            const float DEG2RAD = 0.017453292519943295f;
            float cosInner = cos(SUN_RADIUS_DEG * DEG2RAD);
            float cosOuter = cos((SUN_RADIUS_DEG + SUN_SOFT_DEG) * DEG2RAD);
            float mask = smoothstep(cosOuter, cosInner, sunDot);
            sunHighlight = pow(saturate(mask), 2.0f);
        }

        sunColor = sunHighlight * sunIntensity;
    }

    float3 finalColor = skyColor + sunColor;

    return float4(finalColor, 1.0);
}