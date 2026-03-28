#include "../Atmosphere.hlsli"
// 頂点シェーダーの出力構造体
struct VS_OUT
{
    float4 position : SV_POSITION; // 頂点の位置
    float2 texcoord : TEXCOORD; // テクスチャ座標
};

// キューボイドの頂点シェーダーの出力構造体
struct VS_OUT_CUBOID
{
    float4 position : SV_POSITION; // 頂点の位置
    float2 texcoord : TEXCOORD; // テクスチャ座標
    float3 bearing : BEARING; // ベアリング（方向）
    uint instance_id : SV_INSTANCEID; // インスタンスID
};

// キューボイドのジオメトリシェーダーの出力構造体
struct GS_OUT_CUBOID
{
    float4 position : SV_POSITION; // 頂点の位置
    float2 texcoord : TEXCOORD; // テクスチャ座標
    float3 bearing : BEARING; // ベアリング（方向）
    uint sv_render_target_array_index : SV_RENDERTARGETARRAYINDEX; // レンダーターゲット配列インデックス
};

cbuffer SKY_MAP_CONSTANT_BUFFER : register(b4)
{
    // クリップ空間 → 惑星中心（km）空間 への変換行列
    row_major float4x4 inverse_view_projection;
    int skyType;
    float3 _paddingSkyMap;
}

