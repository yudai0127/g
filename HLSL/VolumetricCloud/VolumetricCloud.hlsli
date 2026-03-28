#define PI 3.14159265358979
#include "../Atmosphere.hlsli"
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

cbuffer VOLUMETRIC_CLOUD_CONSTANT_BUFFER : register(b8)
{
    float2 wind_direction;
    float2 cloud_altitudes_min_max; // highest and lowest altitudes at which clouds are distributed
	
    float wind_speed; // [0.0, 20.0]
	
    float density_scale; // [0.01, 0.2]
    float cloud_coverage_scale; // [0.1, 1.0]
    float rain_cloud_absorption_scale;
    float cloud_type_scale;

    
    float horizon_distance_scale;
    float low_frequency_perlin_worley_sampling_scale;
    float high_frequency_worley_sampling_scale;
    float cloud_density_long_distance_scale;
    bool enable_powdered_sugar_efffect;
	
    uint ray_marching_steps;
    bool auto_ray_marching_steps;
    
    float time;
}

// ============================================================================
// リソース定義 (PSから移動)
// ============================================================================
#define LINEAR 1
#define LINEAR_MIRROR 5

SamplerState sampler_states[6] : register(s0);

TextureCube skybox : register(t0);
Texture3D<float4> low_frequency_perlin_worley_texture : register(t1);
Texture3D<float3> high_frequency_worley_texture : register(t2);
Texture2D<float3> weather_texture : register(t3);
Texture2D<float3> curl_noise_texture : register(t4);
Texture2D transmittance_texture : register(t5);
TextureCube irradiance_texture : register(t6);

// ============================================================================
// 共通関数 (PSから移動)
// ============================================================================
static const float time_offset = 10000.0;

// マップ関数
float remap(float original_value, float original_min, float original_max, float new_min, float new_max)
{
    return new_min + (((original_value - original_min) / (original_max - original_min)) * (new_max - new_min));
}

// ノイズサンプリング
float4 sample_low_frequency_noises(float3 sample_point, float mip_level)
{
    return low_frequency_perlin_worley_texture.SampleLevel(sampler_states[LINEAR_MIRROR], sample_point * low_frequency_perlin_worley_sampling_scale, mip_level);
}

float3 sample_high_frequency_noises(float3 sample_point, float mip_level)
{
    return high_frequency_worley_texture.SampleLevel(sampler_states[LINEAR_MIRROR], sample_point * high_frequency_worley_sampling_scale, mip_level);
}

// 天候データサンプリング
float3 sample_weather_data(float2 sample_point)
{
    float2 offset = ((time + time_offset) * 0.001) * normalize(-wind_direction) * wind_speed;
    float horizon_distance = sqrt(cloud_altitudes_min_max.x * cloud_altitudes_min_max.x - planetRadius * planetRadius) * horizon_distance_scale;
    
    // 天候マップサンプリング (座標計算含む)
    return weather_texture.SampleLevel(sampler_states[LINEAR_MIRROR], sample_point * 0.00006 + 0.5 + offset, 0);
}

// 高さの割合を取得
float get_height_fraction_for_point(float position)
{
    float height_fraction = (position - cloud_altitudes_min_max.x) / (cloud_altitudes_min_max.y - cloud_altitudes_min_max.x);
    return clamp(height_fraction, 0.0, 1.0);
}

// 密度勾配計算
float get_density_height_gradient(float height_fraction, float cloud_type)
{
    const float4 stratus_gradient = float4(0.02f, 0.05f, 0.09f, 0.11f);
    const float4 stratocumulus_gradient = float4(0.02f, 0.2f, 0.48f, 0.625f);
    const float4 cumulus_gradient = float4(0.01f, 0.0625f, 0.78f, 1.0f);
    
    float stratus = 1.0f - clamp(cloud_type * 2.0f, 0.0, 1.0);
    float stratocumulus = 1.0f - abs(cloud_type - 0.5f) * 2.0f;
    float cumulus = clamp(cloud_type - 0.5f, 0.0, 1.0) * 2.0f;
    
    float4 cloud_gradient = stratus_gradient * stratus + stratocumulus_gradient * stratocumulus + cumulus_gradient * cumulus;
    return smoothstep(cloud_gradient.x, cloud_gradient.y, height_fraction) - smoothstep(cloud_gradient.z, cloud_gradient.w, height_fraction);
}

// 雲の密度サンプリング (メイン関数)
#define ENABLE_CLOUD_ANIMATION 
float sample_cloud_density(float3 sample_point, float3 weather_data, float mip_level, bool cheap_sample)
{
    float height_fraction = get_height_fraction_for_point(length(sample_point));

#ifdef ENABLE_CLOUD_ANIMATION
    sample_point.xz += (time + time_offset) * 20.0 * normalize(-wind_direction) * wind_speed * 0.6;
#endif
    
    float4 low_frequency_noises = sample_low_frequency_noises(sample_point, mip_level - 2.0);
    float low_frequency_fbm = low_frequency_noises.g * 0.625 + low_frequency_noises.b * 0.25 + low_frequency_noises.a * 0.125;
    float base_cloud = remap(low_frequency_noises.r, -(1.0 - low_frequency_fbm), 1.0, 0.0, 1.0);
    
    float cloud_type = clamp(weather_data.b * cloud_type_scale, 0.0, 1.0);
    float density_height_gradient = get_density_height_gradient(height_fraction, cloud_type);
    
    base_cloud *= density_height_gradient;
    float cloud_coverage = weather_data.r * cloud_coverage_scale;
    float base_cloud_with_coverage = remap(base_cloud, 1.0 - cloud_coverage, 1.0, 0.0, 1.0);
    base_cloud_with_coverage *= cloud_coverage;

    float final_cloud = base_cloud_with_coverage;

    if (!cheap_sample && base_cloud_with_coverage > 0.0)
    {
#ifdef ENABLE_CLOUD_ANIMATION
        if (wind_speed != 0.0)
        {
            sample_point.xz -= (time + time_offset) * normalize(-wind_direction) * 40.0;
            sample_point.y -= (time + time_offset) * 40.0;
        }
#endif
        float3 curl_noise = curl_noise_texture.SampleLevel(sampler_states[LINEAR_MIRROR], sample_point.xy * 0.00008, 0);
        sample_point.xy = sample_point.xy + curl_noise.xy * (1.0 - height_fraction);
        
        float3 high_frequency_noises = sample_high_frequency_noises(sample_point, mip_level);
        float high_frequency_fbm = high_frequency_noises.r * 0.625 + high_frequency_noises.g * 0.25 + high_frequency_noises.b * 0.125;
        float high_frequency_noise_modifier = lerp(high_frequency_fbm, 1.0 - high_frequency_fbm, clamp(height_fraction * 4.0, 0.0, 1.0));
    
        final_cloud = remap(base_cloud_with_coverage, high_frequency_noise_modifier * 0.4 * height_fraction, 1.0, 0.0, 1.0);
    }

    return pow(clamp(final_cloud, 0.0, 1.0), (1.0 - height_fraction) * 0.8 + 0.5);
}

