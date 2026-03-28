#include "../Atmosphere.hlsli"
#include "../CascadeShadowMap.hlsli"

struct VS_OUT
{
    float4 position : SV_POSITION;
    float2 texcoord : TEXCOORD;
};

cbuffer SCENE_CONSTANT_BUFFER : register(b1)
{
    row_major float4x4 view_projection;
    float4 camera_position;
    row_major float4x4 inverse_view_projection;
}

cbuffer FOG_CONSTANT_BUFFER : register(b9)
{
    float4 _fog_color;

    float _fog_density;
    float _fog_height_falloff;
    float _ground_level;
    float _fog_cutoff_distance;

    float _mie_scattering_coef;
    int _enable_dither;
    float _time_scale;
    float _noise_scale;

    float time;
    float _multi_scatter_strength;
    float _ambient_boost;
    float _padding0;
    
    float3 _wind_direction;
    float _wind_speed;
    
};