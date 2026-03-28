#ifndef __SCREEN_SPACE_REFLECTION_HLSLI__
#define __SCREEN_SPACE_REFLECTION_HLSLI__

struct PS_IN
{
    float4 position : SV_POSITION; // ピクセルシェーダではピクセル座標（0 .. width/height）
};



// =========================
// 定数バッファ
// =========================
cbuffer SCREEN_SPACE_REFLECTION_CAMERA_BUFFER : register(b6)
{
    // ビュー/プロジェクション行列（左手・右手いずれでも OK。比較はデバイス深度空間で行う）
    float4x4 ssr_view;
    float4x4 ssr_proj;
    float4x4 ssr_inv_view;
    float4x4 ssr_inv_proj;

    // 画面サイズの逆数 (1/width, 1/height)
    float2 ssr_inv_screen_size;

    // 透視行列で使用した Near/Far
    float ssr_near;
    float ssr_far;
};

// 既存のパラメータに加え、バイナリサーチやフェード等を追加
cbuffer SCREEN_SPACE_REFLECTION_CONSTANT_BUFFER : register(b7)
{
    float screen_space_reflection_max_distance; // 反射の最大距離（ビュー空間 or レイ t の上限のスケールとして使用）
    int screen_space_reflection_iteration; // レイマーチ最大ステップ
    float screen_space_reflection_tickness; // タイポ維持: 深度許容(デバイス深度空間ベースで扱う)
    int screen_space_reflection_flags; // ビットフラグ

    int screen_space_reflection_binary_search; // ヒット後のバイナリサーチ回数
    float screen_space_reflection_stride; // 基本ストライド（大きいほど高速・粗い）
    float screen_space_reflection_fade_start; // フェード開始距離
    float screen_space_reflection_fade_end; // フェード終了距離
};

// フラグ定義（既存を踏襲）
static const int screen_space_reflection_flags_consideration_metalness = 0;
static const int screen_space_reflection_flags_consideration_rougness = 1;

// ビットフラグチェック
bool is_flag(int bitflag)
{
    return (screen_space_reflection_flags & (1 << bitflag)) != 0;
}



// =========================
// ユーティリティ
// =========================

// 0..1 のデバイス深度を線形化 Z に変換（右手/左手いずれも一般式）
float LinearizeDepth(float depth01, float nearZ, float farZ)
{
    // 深度バッファの一般的な非線形性を補正（D3D デフォルトの [0,1]）
    // 注意: 実際の射影の定義に依存します。必要に応じて置換してください。
    float z = depth01 * 2.0f - 1.0f; // NDC z (-1..1)
    // 逆射影: z_view = (2*near*far) / (far + near - z*(far - near))
    return (2.0f * nearZ * farZ) / (farZ + nearZ - z * (farZ - nearZ));
}

// ビュー空間位置 -> UV とデバイス深度(0..1)
void ViewToUVDepth01(float3 view_pos, out float2 uv, out float depth01)
{
    float4 clip = mul(float4(view_pos, 1.0f), ssr_proj);
    float2 ndc = clip.xy / max(clip.w, 1e-6);
    uv = ndc * 0.5f + 0.5f;
    depth01 = clip.z / max(clip.w, 1e-6);
    depth01 = depth01 * 0.5f + 0.5f; // NDC(-1..1) → [0,1]
}

// UV とデバイス深度(0..1) → ビュー空間位置
float3 UVDepth01ToView(float2 uv, float depth01)
{
    float2 ndc = uv * 2.0f - 1.0f;
    float z = depth01 * 2.0f - 1.0f;
    float4 clip = float4(ndc, z, 1.0f);
    float4 view = mul(clip, ssr_inv_proj);
    return view.xyz / max(view.w, 1e-6);
}



// 画面端フェード（エッジアーチファクト低減）
float EdgeFade(float2 uv)
{
    float2 d = min(uv, 1.0f - uv);
    float m = min(d.x, d.y);
    // 2~3px 相当でなだらかに
    float px = 2.0f * max(ssr_inv_screen_size.x, ssr_inv_screen_size.y);
    return saturate(m / px);
}

// 距離フェード（遠距離ほど反射を弱める）
float DistanceFade(float view_distance)
{
    if (screen_space_reflection_fade_end <= screen_space_reflection_fade_start)
        return 1.0f;
    return saturate(1.0f - (view_distance - screen_space_reflection_fade_start) /
                              max(screen_space_reflection_fade_end - screen_space_reflection_fade_start, 1e-6));
}


// 反射寄与の重み（メタルネス考慮）
float ReflectionWeight(float metalness, float roughness)
{
    float w = 1.0f;
    if (is_flag(screen_space_reflection_flags_consideration_metalness))
    {
        w *= saturate(metalness);
    }
    if (is_flag(screen_space_reflection_flags_consideration_rougness))
    {
        // 粗いほど小さく
        w *= (1.0f - saturate(roughness));
    }
    return w;
}

#endif  //  __SCREEN_SPACE_REFLECTION_HLSLI__