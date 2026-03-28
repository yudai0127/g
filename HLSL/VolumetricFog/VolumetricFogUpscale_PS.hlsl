#include "VolumetricFog.hlsli"

// t0: 1/4解像度のフォグテクスチャ
Texture2D g_FogTexture : register(t6);
// t1: フル解像度の深度テクスチャ
Texture2D g_DepthTexture : register(t7);

SamplerState g_LinearSampler : register(s9);
SamplerState g_PointSampler : register(s10);

float3 GetWorldPos(float2 uv, float depth)
{
    float4 clipPos;
    clipPos.x = uv.x * 2.0 - 1.0;
    clipPos.y = -(uv.y * 2.0 - 1.0);
    clipPos.z = depth;
    clipPos.w = 1.0;

    float4 worldPos = mul(clipPos, inverse_view_projection);
    return worldPos.xyz / worldPos.w;
}

float4 main(VS_OUT pin) : SV_TARGET
{
    // フル解像度の深度値を取得
    float center_depth = g_DepthTexture.SampleLevel(g_PointSampler, pin.texcoord, 0).r;

    

    // バイラテラルアップサンプリング
    float total_weight = 0.0;
    float4 final_fog = float4(0, 0, 0, 0);

    float2 texel_size;
    uint width, height;
    g_FogTexture.GetDimensions(width, height);
    texel_size = float2(1.0 / width, 1.0 / height);

    // 4x4のカーネルでサンプリング
    [unroll]
    for (int y = -1; y <= 2; y++)
    {
        [unroll]
        for (int x = -1; x <= 2; x++)
        {
            float2 offset = float2(x, y) * texel_size;
            float2 sample_uv = pin.texcoord + offset;

            // 低解像度フォグテクスチャから色を取得
            float4 fog_sample = g_FogTexture.SampleLevel(g_LinearSampler, sample_uv, 0);

            // フル解像度深度テクスチャから深度を取得
            float sample_depth = g_DepthTexture.SampleLevel(g_PointSampler, sample_uv, 0).r;

            // 深度差に基づいてウェイトを計算（エッジを保持するため）
            float depth_diff = abs(sample_depth - center_depth);
            float weight = 1.0 / (1.0 + 100.0 * depth_diff); // 深度差が大きいほどウェイトを小さくする

            final_fog += fog_sample * weight;
            total_weight += weight;
        }
    }

    if (total_weight > 0)
    {
        final_fog /= total_weight;
    }
    else
    {
        // ウェイトが0の場合は、中央のピクセルを単純にサンプリング
        final_fog = g_FogTexture.SampleLevel(g_LinearSampler, pin.texcoord, 0);
    }
    
    // フォグの色とアルファを適用
    float3 fog_color = final_fog.rgb * _fog_color.a;
    float fog_alpha = saturate(final_fog.a);

    return float4(fog_color, fog_alpha);
}