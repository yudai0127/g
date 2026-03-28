#include "Skymap.hlsli"

// サンプラーステートの定義
SamplerState sampler_point : register(s0);
SamplerState sampler_linear : register(s1);
SamplerState sampler_aniso : register(s2);

// テクスチャをTextureCubeに変更
TextureCube skymap : register(t0);

// 球とレイの交差判定
float2 raySphereIntersect(float3 rayOrigin, float3 rayDir, float3 sphereCenter, float radius)
{
    float3 oc = rayOrigin - sphereCenter;
    float b = dot(oc, rayDir);
    float c = dot(oc, oc) - radius * radius;
    float discriminant = b * b - c;
    if (discriminant < 0.0)
    {
        return float2(-1.0, -1.0);
    }
    float sqrt_discriminant = sqrt(discriminant);
    return float2(-b - sqrt_discriminant, -b + sqrt_discriminant);
}


// ピクセルシェーダーのメイン関数
float4 main(VS_OUT pin) : SV_TARGET
{
    // 1. ビュー方向ベクトルを計算
    float4 R = mul(float4((pin.texcoord.x * 2.0) - 1.0, 1.0 - (pin.texcoord.y * 2.0), 1.0, 1.0), inverse_view_projection);
    R /= R.w;
    float3 viewDir = normalize(R.xyz);

    // 2. CSで計算済みのキューブマップから空の色をサンプリング
    const float lod = 0;
    float3 skyColor = skymap.SampleLevel(sampler_linear, viewDir, lod).rgb;
    
    // 3. 太陽のハイライトを追加 (SkyboxPS.hlslから移植)
    // 惑星による太陽の遮蔽判定
    float2 sunInter = raySphereIntersect(cameraPosition, sunDirection, float3(0.0, 0.0, 0.0), planetRadius);
    bool sunOccluded = (sunInter.x > 0.0);

    float sunDot = dot(viewDir, sunDirection);
    float sunHighlight = 0.0f;

    if (!sunOccluded)
    {
        // 太陽の視半径（度）
        const float SUN_RADIUS_DEG = 0.30f;
        // 縁のソフトネス（度）
        const float SUN_SOFT_DEG = 0.20f;
        const float DEG2RAD = 0.017453292519943295f;
        float cosInner = cos(SUN_RADIUS_DEG * DEG2RAD);
        float cosOuter = cos((SUN_RADIUS_DEG + SUN_SOFT_DEG) * DEG2RAD);
        
        float mask = smoothstep(cosOuter, cosInner, sunDot);
        sunHighlight = pow(saturate(mask), 2.0f);
    }

    float3 sunColor = sunHighlight * sunIntensity;

    // 最終的な色 = 空の色 + 太陽の色
    float3 finalColor = skyColor + sunColor;

    return float4(finalColor, 1.0);
}