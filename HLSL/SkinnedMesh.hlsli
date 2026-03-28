// SkinnedMesh.hlsli - 物理ベースレンダリングとスキニングの統合版

struct VS_IN
{
    float4 position : POSITION;
    float4 normal : NORMAL;
    float4 tangent : TANGENT;
    float2 texcoord : TEXCOORD;
    float4 bone_weights : WEIGHTS;
    uint4 bone_indices : BONES;
};

// カスケードシャドウマップの最大数
static const int MAX_CASCADES = 4;
struct VS_OUT
{
    float4 position : SV_POSITION;
    float4 world_position : POSITION;
    float4 world_normal : NORMAL;
    float4 world_tangent : TANGENT;
    float2 texcoord : TEXCOORD0;
    float4 color : COLOR;
    float3 shadow_texcoord : TEXCOORD1; // シャドウマップ用テクスチャ座標
};

static const int MAX_BONES = 256;

// 定数
static const float GammaFactor = 2.2f;

cbuffer OBJECT_CONSTANT_BUFFER : register(b0)
{
    row_major float4x4 world;
    float4 material_color;
    row_major float4x4 bone_transforms[MAX_BONES];
    float4 ka;
    float4 kd;
    float4 ks;
    float metalness;
    float roughness;
    float clearcoat_strength;
    float clearcoat_roughness;
    int material;
    
    int has_tangent;
    int skin;
    int pad;
};

cbuffer SCENE_CONSTANT_BUFFER : register(b1)
{
    row_major float4x4 view_projection;
    float4 camera_position;
};

cbuffer LIGHT_CONSTANT_BUFFER : register(b2)
{
    float4 ambient_color;
    float4 directional_light_direction;
    float4 directional_light_color;
};

// シャドウマップ用定数バッファ
cbuffer SHADOWMAP_CONSTANT_BUFFER : register(b3)
{
    row_major float4x4 light_view_projection;
    float shadow_attenuation;
    float shadow_bias;
    float2 shadow_dummy;
};

struct DisneyParams
{
    float subsurface; // サブサーフェス散乱の強さ（0.0-1.0）
    float specular; // 非金属の場合のスペキュラ強度
    float specularTint; // スペキュラがベースカラー方向に調整される量
    float anisotropic; // 異方性の量（0.0=等方性）
    float sheen; // シーン反射量
    float sheenTint; // シーンがベースカラー方向に調整される量
};

// CASCADED_SHADOW_MAPS
struct VS_OUT_CSM
{
    float4 position : SV_POSITION;
    uint instance_id : INSTANCEID;
};

struct GS_OUTPUT_CSM
{
    float4 position : SV_POSITION;
    uint render_target_array_index : SV_RENDERTARGETARRAYINDEX;
};

#include "shading_functions.hlsli"
