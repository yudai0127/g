#ifndef WATER_COMMON_H
#define WATER_COMMON_H

static const float PI = 3.14159265359f;

struct Wave
{
    float2 direction; // 正規化された水平単位ベクトル
    float amplitude; // A
    float wavelength; // λ
    float speed; // 位相速度のスケール (0 なら深海分散を使用)
    float steepness; // Q (0..1推奨)
    float2 _pad; // 16B アラインメント
};

// b6: WaterCB (VS/PS 両方にバインドする想定)
cbuffer WaterCB : register(b6)
{
   row_major float4x4 gWorld;
   row_major float4x4 gViewProjection;

    // カメラ位置（PS で反射/屈折に使う）
    float3 gCameraPos;
    float _pad_cam;

    float gTime;
    float gGravity; // 例: 9.81
    uint gWaveCount; // 有効な波の数
    float _pad0;

    Wave gWaves[8]; // 最大8波
};

cbuffer WaterPSParams : register(b7)
{
    float4 normal0; // xy=scroll, z=tiling, w=weight
    float4 normal1;
    float4 normal2;
    float4 misc; // x = F0 (reflectance at 0deg), y = refractionScale, z = specularIntensity, w = unused

    float4 waterTint; // rgb=tint, a=absorptionStrength
    float4 alphaParam; // x=alphaMin, y=alphaMax, z,w=unused
    float4 rippleParams;
};



struct PSIn
{
    float4 SVPosition : SV_POSITION;
    float3 WorldPos : TEXCOORD0;
    float3 WorldNorm : TEXCOORD1;
    float2 UV : TEXCOORD2;
    float3 WorldTangent : TEXCOORD3;
    float3 WorldBitangent : TEXCOORD4;
    float4 ClipPos : TEXCOORD5;
};

struct VSInput
{
    float3 Position : POSITION;
    float3 Normal : NORMAL;
    float2 TexCoord : TEXCOORD0;
};

struct VSOutput
{
    float4 SVPosition : SV_POSITION;
    float3 WorldPos : TEXCOORD0;
    float3 WorldNorm : TEXCOORD1;
    float2 UV : TEXCOORD2; 
    float3 WorldTangent : TEXCOORD3; 
    float3 WorldBitangent : TEXCOORD4; 
    float4 ClipPos : TEXCOORD5;
};

// Gerstner の偏微分に基づき tangent/bitangent を求め、外積で正しい法線を得る実装。
// さらに Gram?Schmidt により接線基底を直交化して返す（T, B, N はワールド空間）
void ApplyGerstner(in float3 inPos, out float3 outPos, out float3 outNormal, out float3 outTangent, out float3 outBitangent)
{
    float3 P = inPos;

    float2 dispXZ = float2(0.0f, 0.0f);
    float dispY = 0.0f;

    // ∂P/∂x, ∂P/∂z の初期値（恒等）
    float3 tangentX = float3(1.0f, 0.0f, 0.0f);
    float3 tangentZ = float3(0.0f, 0.0f, 1.0f);

    [loop]
    for (uint i = 0; i < gWaveCount; ++i)
    {
        Wave w = gWaves[i];

        float2 D = normalize(w.direction);
        float k = 2.0f * PI / max(w.wavelength, 1e-4f); // 波数
        float omega = (w.speed > 0.0f) ? (w.speed * k) : sqrt(gGravity * k);

        float theta = dot(D, P.xz) * k - omega * gTime;

        float s = sin(theta);
        float c = cos(theta);

        float QA = w.steepness * w.amplitude;

        // 位置変位合成
        dispXZ += QA * D * c;
        dispY += w.amplitude * s;

        // 偏微分を積算して接線を計算
        // ∂X'/∂x, ∂Y'/∂x, ∂Z'/∂x
        tangentX.x += -QA * k * D.x * D.x * s;
        tangentX.y += w.amplitude * k * D.x * c;
        tangentX.z += -QA * k * D.y * D.x * s;

        // ∂X'/∂z, ∂Y'/∂z, ∂Z'/∂z
        tangentZ.x += -QA * k * D.x * D.y * s;
        tangentZ.y += w.amplitude * k * D.y * c;
        tangentZ.z += -QA * k * D.y * D.y * s;
    }

    // 変形後の位置
    P.xz += dispXZ;
    P.y += dispY;

    // 法線（外積）
    float3 n = normalize(cross(tangentZ, tangentX));

    // Gram?Schmidt による直交化（T を N に直交化して正規化し、B を N×T）
    float3 t = normalize(tangentX - n * dot(tangentX, n));
    float3 b = normalize(cross(n, t));

    outPos = P;
    outNormal = n;
    outTangent = t;
    outBitangent = b;
}


#endif