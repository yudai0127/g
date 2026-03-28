#include "Water.hlsli"

Texture2D NormalMap0 : register(t0);
Texture2D NormalMap1 : register(t1);
Texture2D NormalMap2 : register(t2);
Texture2D SceneColor : register(t3);
TextureCube SkyCube : register(t4);
Texture2D SSRColor : register(t5); // ← 追加
Texture2D RippleDisplacementMap : register(t6);

SamplerState linearSmp : register(s1);

cbuffer LightCB : register(b2)
{
    float4 ambientColor;
    float4 lightDirection;
    float4 lightColor;
    float4 iblParams;
}

inline float3 SchlickFresnel(float3 F0, float cosTheta)
{
    return F0 + (1.0f - F0) * pow(1.0f - cosTheta, 5.0f);
}

float4 main(PSIn IN) : SV_TARGET
{
    // --- 法線合成 ---
    float2 uv = IN.UV;
    float2 uv0 = uv * normal0.z + normal0.xy * gTime;
    float2 uv1 = uv * normal1.z + normal1.xy * gTime;
    float2 uv2 = uv * normal2.z + normal2.xy * gTime;

    float3 n0 = NormalMap0.Sample(linearSmp, uv0).xyz * 2.0f - 1.0f;
    float3 n1 = NormalMap1.Sample(linearSmp, uv1).xyz * 2.0f - 1.0f;
    float3 n2 = NormalMap2.Sample(linearSmp, uv2).xyz * 2.0f - 1.0f;

    float3 nTS_Gerstner = normalize(n0 * normal0.w + n1 * normal1.w + n2 * normal2.w);

    // --- 波紋による法線計算 ---
    float2 du = float2(1.0f / 200.0f, 0.0f); // 水面メッシュのサイズに依存
    float2 dv = float2(0.0f, 1.0f / 200.0f);
    float h_c = RippleDisplacementMap.SampleLevel(linearSmp, uv, 0).x;
    float h_u = RippleDisplacementMap.SampleLevel(linearSmp, uv + du, 0).x;
    float h_v = RippleDisplacementMap.SampleLevel(linearSmp, uv + dv, 0).x;
    float3 rippleN_TS = normalize(float3((h_c - h_u) * 50.0f, (h_c - h_v) * 50.0f, 1.0f));


    //float3 nTS = normalize(n0 * normal0.w + n1 * normal1.w + n2 * normal2.w);
     // --- 法線の合成 ---
    float3 nTS = normalize(nTS_Gerstner + rippleN_TS);

    float3 T = IN.WorldTangent;
    float3 B = IN.WorldBitangent;
    float3 N_world_fromMap = normalize(nTS.x * T + nTS.y * B + nTS.z * IN.WorldNorm);
    float3 N = normalize(N_world_fromMap);

    float3 V = normalize(gCameraPos - IN.WorldPos);
    float3 R = reflect(-V, N);
    R.y = abs(R.y);

    // --- スクリーン座標計算（既存屈折） ---
    float2 ndc = IN.ClipPos.xy / IN.ClipPos.w;
    float2 screenUV = ndc * float2(0.5f, -0.5f) + float2(0.5f, 0.5f);

    // 波による歪み
    float2 distortion = nTS.xy * misc.y;
    float2 refractUV = saturate(screenUV + distortion);

    // 屈折元カラー
    float3 refr = SceneColor.Sample(linearSmp, refractUV).rgb;

    // --- SSR 反射サンプル ---
    // 歪みを反射にも適用して揺らぎを演出（好みで screenUV 使用も可）
    float2 ssrUV = saturate(screenUV + distortion * 0.5f);

    float4 ssrSample = SSRColor.Sample(linearSmp, ssrUV);
    
    float ssrWeight = saturate(ssrSample.a); // SSR ???p?E?^?C?}?[
   
    float3 envRefl = SkyCube.Sample(linearSmp, R).rgb;
    
    float3 refl = lerp(envRefl, ssrSample.rgb, ssrWeight);
    // --- フレネル ---
    float cosTheta = saturate(dot(N, V));
    float3 F0 = float3(misc.x, misc.x, misc.x);
    float3 F = SchlickFresnel(F0, cosTheta);
    float fresPow = max(iblParams.z, 1.0f);
    float f = saturate(pow(F.x, fresPow));

    // --- 擬似吸収 ---
    float thickness = 1.0f / max(cosTheta, 0.15f);
    float att = exp(-waterTint.a * thickness);
    float3 refrTinted = lerp(waterTint.rgb, refr, att);

    // --- 太陽スペキュラ ---
    float3 L = normalize(-lightDirection.xyz);
    float3 H = normalize(L + V);
    float specSun = pow(saturate(dot(N, H)), 512.0f) * misc.z;
    float sunLuma = dot(lightColor.rgb, float3(0.2126f, 0.7152f, 0.0722f));
    float3 spec = specSun * lightColor.rgb * saturate(sunLuma + 0.0001f);

    // --- ミックス ---
    float3 baseColor = (misc.w > 0.5f) ? float3(0.02f, 0.06f, 0.12f) : refrTinted;
    float3 color = lerp(baseColor, refl * iblParams.y, f) + spec;

    return float4(color, 1.0f);
}