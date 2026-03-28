#include "SSR.hlsli"

Texture2D ssr_scene_color : register(t20); // シーンカラー（オペーク後の色）
Texture2D ssr_normal_roughness : register(t21); // 法線(RGB, 0..1→-1..1), Roughness(A, 0..1)
Texture2D ssr_depth : register(t22); // デプス（DSV の SRV）

SamplerState ssr_point_clamp : register(s8);
SamplerState ssr_linear_clamp : register(s9);

// ループ上限（コンパイル時定数）
static const int SSR_MAX_MARCH_STEPS = 128;
static const int SSR_MAX_BINARY_STEPS = 16;

// 法線とラフネスの取得（エンコード: normalRGB 0..1→-1..1、roughness=A）
float3 FetchNormal(float2 uv)
{
    float4 nr = ssr_normal_roughness.SampleLevel(ssr_linear_clamp, uv, 0);
    float3 n = normalize(nr.xyz * 2.0f - 1.0f);
    return n;
}

float FetchRoughness(float2 uv)
{
    float4 nr = ssr_normal_roughness.SampleLevel(ssr_linear_clamp, uv, 0);
    return saturate(nr.a);
}

// =========================
// SSR レイマーチ本体
// =========================
bool RayMarchSSR(float3 view_pos, float3 view_normal, float3 view_dir,
                 float roughness, // 0..1
                 out float2 out_uv, out float out_depth01)
{
    // 反射方向（ビュー空間）
    float3 refl_dir = normalize(reflect(-view_dir, view_normal));

    // ラフネスを考慮してステップ調整
    float stride = screen_space_reflection_stride;
    int max_steps = screen_space_reflection_iteration;
    if (is_flag(screen_space_reflection_flags_consideration_rougness))
    {
        float r = saturate(roughness);
        stride *= lerp(1.0f, 2.5f, r);
        max_steps = (int) round(lerp((float) max_steps, (float) max_steps * 0.5f, r));
    }
    // 実際に回す回数をコンパイル時定数でクランプ
    int steps = min(max_steps, SSR_MAX_MARCH_STEPS);

    float t = 0.0f;
    float t_max = screen_space_reflection_max_distance;

    // マーチング前の位置・深度（ヒット検出のため保持）
    float2 prev_uv;
    float prev_depth01;
    float prev_scene_depth01;

    // 初期サンプル
    {
        float3 sp = view_pos;
        ViewToUVDepth01(sp, prev_uv, prev_depth01);
        prev_scene_depth01 = ssr_depth.SampleLevel(ssr_linear_clamp, prev_uv, 0).r;
    }

    [loop]
    for (int i = 0; i < SSR_MAX_MARCH_STEPS; ++i)
    {
        if (i >= steps)
            break;

        t += stride;
        if (t > t_max)
            break;

        float3 sample_view = view_pos + refl_dir * t;

        // 画面外チェック
        float2 uv;
        float sample_depth01;
        ViewToUVDepth01(sample_view, uv, sample_depth01);
        if (any(uv < 0.0f) || any(uv > 1.0f))
            break;

        // シーン深度（デバイス深度）
        float scene_depth01 = ssr_depth.SampleLevel(ssr_linear_clamp, uv, 0).r;

        // 厚み判定：デバイス深度空間で許容差をとる（簡易）
        float diff = scene_depth01 - sample_depth01;

        // 0 を跨いだら（前ステップと比較）ヒットとみなす（背面→前面交差）
        bool crossed = (diff <= screen_space_reflection_tickness) && (prev_scene_depth01 - prev_depth01) > 0.0f;

        if (crossed)
        {
            // バイナリサーチで境界を詰める
            float t0 = t - stride;
            float t1 = t;
            int bin_steps_dyn = max(0, screen_space_reflection_binary_search);
            int bsteps = min(bin_steps_dyn, SSR_MAX_BINARY_STEPS);

            [unroll(SSR_MAX_BINARY_STEPS)]
            for (int b = 0; b < SSR_MAX_BINARY_STEPS; ++b)
            {
                if (b >= bsteps)
                    break;

                float tm = 0.5f * (t0 + t1);
                float3 mid_view = view_pos + refl_dir * tm;

                float2 mid_uv;
                float mid_depth01;
                ViewToUVDepth01(mid_view, mid_uv, mid_depth01);

                float mid_scene01 = ssr_depth.SampleLevel(ssr_linear_clamp, mid_uv, 0).r;
                float mdiff = mid_scene01 - mid_depth01;

                if (mdiff > screen_space_reflection_tickness)
                {
                    t0 = tm;
                }
                else
                {
                    t1 = tm;
                }
                uv = mid_uv;
                sample_depth01 = mid_depth01;
            }

            out_uv = uv;
            out_depth01 = sample_depth01;
            return true;
        }

        prev_uv = uv;
        prev_depth01 = sample_depth01;
        prev_scene_depth01 = scene_depth01;
    }

    return false;
}

// SV_Position から UV を算出（0..1）
float2 PositionToUV(float4 svpos)
{
    return saturate(svpos.xy * ssr_inv_screen_size);
}
// ピクセルシェーダ エントリポイント
float4 main(PS_IN input) : SV_TARGET
{
    float2 uv = PositionToUV(input.position);

    // 背景（深度=1）は反射無し
    float depth01 = ssr_depth.SampleLevel(ssr_linear_clamp, uv, 0).r;
    if (depth01 >= 1.0f - 1e-6f)
    {
        return float4(0.0f, 0.0f, 0.0f, 0.0f);
    }

    // ビュー空間位置・法線・視線方向
   
    float3 view_pos = UVDepth01ToView(uv, depth01);
   // float3 view_normal = FetchNormal(uv); // G-Buffer がワールド法線なら view へ変換してください
     // Gバッファからデコードした法線は「ワールド空間」
    float3 world_normal = FetchNormal(uv);
    // ワールド空間法線 -> ビュー空間法線 に変換する
    // (ssr_view は cbuffer b6 で定義済み)
    float3 view_normal = normalize(mul(world_normal, (float3x3) ssr_view));
    float roughness = FetchRoughness(uv);
    float3 view_dir = normalize(-view_pos); // カメラはビュー空間原点

    // SSR ヒット判定
    float2 hit_uv;
    float hit_depth01;
    bool hit = RayMarchSSR(view_pos, view_normal, view_dir, roughness, hit_uv, hit_depth01);

    // フェードと重み
    float weight = EdgeFade(uv) * DistanceFade(length(view_pos));
    weight *= ReflectionWeight(1.0f /*metalness不明のため1*/, roughness);

    float3 refl = 0.0.xxx;
    if (hit)
    {
        refl = ssr_scene_color.SampleLevel(ssr_linear_clamp, hit_uv, 0).rgb;
    }

    // アルファに重み
    return float4(refl * weight, weight);
}