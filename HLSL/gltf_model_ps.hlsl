#include "gltf_model.hlsli"


// https://www.khronos.org/registry/glTF/specs/2.0/glTF-2.0.html#reference-textureinfo
struct texture_info
{
    int index; // required.
    int texcoord; // The set index of texture's TEXCOORD attribute used for texture coordinate mapping.
};

// https://www.khronos.org/registry/glTF/specs/2.0/glTF-2.0.html#reference-material-normaltextureinfo
struct normal_texture_info
{
    int index; // required
    int texcoord; // The set index of texture's TEXCOORD attribute used for texture coordinate mapping.
    float scale; // scaledNormal = normalize((<sampled normal texture value> * 2.0 - 1.0) * vec3(<normal scale>, <normal scale>, 1.0))
};

// https://www.khronos.org/registry/glTF/specs/2.0/glTF-2.0.html#reference-material-occlusiontextureinfo
struct occlusion_texture_info
{
    int index; // required
    int texcoord; // The set index of texture's TEXCOORD attribute used for texture coordinate mapping.
    float strength; // A scalar parameter controlling the amount of occlusion applied. A value of `0.0` means no occlusion. A value of `1.0` means full occlusion. This value affects the final occlusion value as: `1.0 + strength * (<sampled occlusion texture value> - 1.0)`.
};

// https://www.khronos.org/registry/glTF/specs/2.0/glTF-2.0.html#reference-material-pbrmetallicroughness
struct pbr_metallic_roughness
{
    float4 basecolor_factor; // len = 4. default [1,1,1,1]
    texture_info basecolor_texture;
    float metallic_factor; // default 1
    float roughness_factor; // default 1
    texture_info metallic_roughness_texture;
};

struct material_constants
{
    float3 emissive_factor; // length 3. default [0, 0, 0]
    int alpha_mode; // "OPAQUE" : 0, "MASK" : 1, "BLEND" : 2
    float alpha_cutoff; // default 0.5
    int double_sided; // default false;

    pbr_metallic_roughness pbr_metallic_roughness;

    normal_texture_info normal_texture;
    occlusion_texture_info occlusion_texture;
    texture_info emissive_texture;
};

StructuredBuffer<material_constants> materials : register(t11);

#define BASECOLOR_TEXTURE 0
#define METALLIC_ROUGHNESS_TEXTURE 1
#define NORMAL_TEXTURE 2
#define EMISSIVE_TEXTURE 3
#define OCCLUSION_TEXTURE 4

Texture2D<float4> material_textures[5] : register(t2);

SamplerState sampler_point : register(s0);
SamplerState sampler_linear : register(s1);
SamplerState sampler_aniso : register(s2);

Texture2D textureMap : register(t0);
Texture2D color_map : register(t1);

// IBL用テクスチャ
Texture2D lut_charlie : register(t7);
TextureCube diffuse_iem : register(t8);
TextureCube specular_pmrem : register(t9);
Texture2D lut_ggx : register(t10);


Texture2D cascade_shadow_map[4] : register(t12);
SamplerState shadow_sampler_state : register(s10);




static float D_Charlie(float NdotH, float roughness)
{
    // Estevez & Kulla に基づく簡易近似（sinθ 依存の近似）
    float a = max(roughness, 1e-4);
    float invA = rcp(a);
    float sin2 = saturate(1.0 - NdotH * NdotH);
    // pow(sinθ, 1/α) 近似（sinθ^2 を使用）
    float p = pow(sin2, 0.5 * invA);
    return (2.0 + invA) * p * (1.0 / (2.0 * PI));
}

static float V_Neubelt(float NdotL, float NdotV)
{
    return rcp(4.0 * (NdotL + NdotV - NdotL * NdotV + 1e-4));
}

struct PS_OUTPUT
{
    float4 color : SV_TARGET0; // SceneColor
    float4 normal_roughness : SV_TARGET1; // Normal (0..1) + Roughness(A)
    float4 material : SV_TARGET2; // Metallic(R), Occlusion(G), unused, 1
};

PS_OUTPUT main(VS_OUT pin, bool is_front_face : SV_IsFrontFace) : SV_TARGET
{
    // --- 1. マテリアルプロパティの初期化 ---
    material_constants m = materials[material];

    // ベースカラーとアルファ
    float4 base_color_srgb = m.pbr_metallic_roughness.basecolor_factor;
    if (m.pbr_metallic_roughness.basecolor_texture.index > -1)
    {
        float4 sampled = material_textures[BASECOLOR_TEXTURE].Sample(sampler_aniso, pin.texcoord);
        // リニア空間へ
        sampled.rgb = pow(sampled.rgb, GammaFactor);
        base_color_srgb *= sampled;
    }
    
    if (m.alpha_mode == 1) // MASK mode
    {
        if (base_color_srgb.a < m.alpha_cutoff)
        {
            discard; // ピクセルを破棄（描き込まない）
        }
    }
    
    // 自発光
    float3 emissive = m.emissive_factor;
    if (m.emissive_texture.index > -1)
    {
        emissive *= pow(material_textures[EMISSIVE_TEXTURE].Sample(sampler_aniso, pin.texcoord).rgb, 2.2);
    }
    
    // --- 法線と接線ベクトルの準備 ---
    float3 N_geom = normalize(pin.w_normal.xyz); // ジオメトリ法線
    if (!is_front_face && m.double_sided)
    {
        N_geom = -N_geom;
    }
    float3 N = N_geom; // シェーディング法線

    // 法線マッピング
    if (m.normal_texture.index > -1 && has_tangent > 0)
    {
        float3 T = normalize(pin.w_tangent.xyz);
        float3 B = normalize(cross(N, T));
        if (!is_front_face && m.double_sided)
        {
            T = -T;
            B = -B;
        }

        float3 normal_sample = material_textures[NORMAL_TEXTURE].Sample(sampler_linear, pin.texcoord).xyz;
        float3 normal_tan = (normal_sample * 2.0 - 1.0) * float3(m.normal_texture.scale, m.normal_texture.scale, 1.0);
        
        float3x3 TBN = float3x3(T, B, N);
        N = normalize(mul(normal_tan, TBN));
    }

    // メタリックとラフネス
    float roughness = m.pbr_metallic_roughness.roughness_factor;
    float metallic = m.pbr_metallic_roughness.metallic_factor;
    if (m.pbr_metallic_roughness.metallic_roughness_texture.index > -1)
    {
        float4 mr_sample = material_textures[METALLIC_ROUGHNESS_TEXTURE].Sample(sampler_linear, pin.texcoord);
        roughness *= mr_sample.g; // Roughness from G channel
        metallic *= mr_sample.b; // Metallic from B channel
    }
    // 最小ラフネスを保証（0除算を防ぐ）
    roughness = max(roughness, 0.04);

    // グローバルラフネススケールを適用
    roughness = saturate(roughness * global_roughness_scale);
    roughness = max(roughness, 0.04);
    
 
    // --- 遮蔽 (Occlusion) の適用 ---
    float occlusion = 1.0;
    if (m.occlusion_texture.index > -1)
    {
        // OcclusionはR チャンネル値に格納
        occlusion = material_textures[OCCLUSION_TEXTURE].Sample(sampler_linear, pin.texcoord).r;
        occlusion = lerp(1.0, occlusion, m.occlusion_texture.strength);
    }
    
    float3 V = normalize(camera_position.xyz - pin.w_position.xyz); // View vector
    float3 L = normalize(-directional_light_direction.xyz); // Light vector
    float3 H = normalize(V + L); // Halfway vector
    
    float NdotV = max(dot(N, V), 1e-4);
    float NdotL = max(dot(N, L), 0.0);
    float NdotH = max(dot(N, H), 0.0);
    float VdotH = max(dot(V, H), 0.0);

    // --- BRDFの基本パラメータ計算 ---
    float3 albedo = base_color_srgb;
    float3 F0 = lerp(float3(0.04, 0.04, 0.04), albedo, metallic);

    // --- 直接光 (Direct Lighting) の計算 ---
    float3 direct_light_radiance = 0.0f;
    if (NdotL > 0.0f)
    {
        // BRDF計算
        float D = D_GGX(NdotH, roughness);
        float G = G_Smith(NdotV, NdotL, roughness);
        float3 F = F_Schlick(VdotH, F0);
        
        // 鏡面 (Cook-Torrance BRDF)
        float denominator = 4.0 * NdotV * NdotL + 1e-4; // ゼロ除算回避
        float3 specular_brdf = (D * G * F) / denominator;

        // エネルギー保存
        float3 kS = F;
        float3 kD = 1.0 - kS;
        kD *= (1.0 - metallic); // 金属は拡散反射しない

        // 拡散反射項
        float3 diffuse_contrib = (kD * albedo / PI);

        // カスケードシャドウマップによる影の計算（gltf_model_forward_cascade_shadowmap_ps.hlslと同じ実装）
        float shadow_factor = 1.0f;
       
        
        for (int index = 0; index < ShadowBufferSize; ++index)
        {
            // ライトから見たNDC座標を計算
            float4 wvpPos = mul(float4(pin.w_position.xyz, 1.0f), cascade_light_view_projection[index]);

            // NDC座標からUV座標を計算する
            wvpPos /= wvpPos.w;
            wvpPos.y = -wvpPos.y;
            wvpPos.xy = 0.5f * wvpPos.xy + 0.5f;

            // シャドウマップのUV範囲内、深度値範囲内か確認する
            if (wvpPos.z >= 0 && wvpPos.z <= 1 && wvpPos.x >= 0 && wvpPos.x <= 1 && wvpPos.y >= 0 && wvpPos.y <= 1)
            {
                // シャドウマップから深度値取得
                float depth = cascade_shadow_map[index].Sample(shadow_sampler_state, wvpPos.xy).r;

                
                // 深度値を比較して影かどうかを判定する
                if (wvpPos.z - depth > cascade_shadow_bias[index])
                {
                    shadow_factor = cascade_shadow_attenuation;
                }
                
                break;
            }
        }
        
        float3 sheen_color = 1.0; // 必要ならマテリアルに拡張可
        float sheen_roughness = saturate(roughness); // 簡易: 既存 roughness を流用
        float FH = pow(1.0 - VdotH, 5.0); // シーン用 Fresnel 近似
        float Dsh = D_Charlie(NdotH, sheen_roughness);
        float Vsh = V_Neubelt(NdotL, NdotV);
        float3 sheen_brdf = FH * Dsh * Vsh * sheen_color;

        
        // 直接光 = (拡散 + 鏡面) * ライトカラー * NdotL * 影
        float3 direct_terms = diffuse_contrib + specular_brdf + sheen_brdf * ibl_params.w;

        direct_light_radiance = direct_terms * directional_light_color.rgb * NdotL * shadow_factor;
    }

    // --- 間接光 (Indirect Lighting / IBL) の計算 ---
    // フレネル項 (IBL用)
    float3 F_ibl = F_SchlickRoughness(NdotV, F0, roughness);

    // エネルギー保存 (IBL用)
    float3 kS_ibl = F_ibl;
    float3 kD_ibl = (1.0 - kS_ibl) * (1.0 - metallic);

    // 間接拡散光 (Diffuse IBL)
    float3 irradiance = diffuse_iem.SampleLevel(sampler_linear, N, 0).rgb;
    float3 diffuse_ibl = kD_ibl * albedo * irradiance;

    // 間接鏡面光 (Specular IBL)
    const float MAX_REFLECTION_LOD = 7.0;
    float lod = roughness * MAX_REFLECTION_LOD;
    float3 R = reflect(-V, N);
    float3 specular_pmrem_sample = specular_pmrem.SampleLevel(sampler_linear, R, lod).rgb;

    // BRDFルックアップテーブル(LUT)から補正値を取得
    float2 brdf_lut_sample = lut_ggx.Sample(sampler_linear, float2(NdotV, roughness)).rg;
    float3 specular_ibl = specular_pmrem_sample * (F_ibl * brdf_lut_sample.x + brdf_lut_sample.y);

    float sheen_lut = lut_charlie.Sample(sampler_linear, float2(NdotV, roughness)).r;
    float3 sheen_ibl = specular_pmrem_sample * sheen_lut;
    
    diffuse_ibl *= ibl_params.x;
    specular_ibl *= ibl_params.y;
    sheen_ibl *= ibl_params.z;
    
    // IBLの合計と環境光の追加
    float3 indirect_light_radiance = diffuse_ibl + specular_ibl+sheen_ibl;
    
    float3 ambient_contribution = ambient_color.rgb * albedo;
    indirect_light_radiance += ambient_contribution;

    // 間接光にのみ適用するのが一般的
    float3 ambient_radiance = indirect_light_radiance * occlusion;

    // --- 最終カラー ---
    float3 final_color = direct_light_radiance + ambient_radiance + emissive;

#if 01  //  本来はデバッグ用の機能なので残しておく
    // カスケードエリア表示（デバッグ用）
    int debug_shadowmap_index = -1;
#endif  //  defined(_DEBUG)

    // カスケードエリア表示（デバッグ用）
    if (display_cascade_area)
    {
#if 01  //  本来はデバッグ用の機能なので残しておく
        debug_shadowmap_index = -1;
#endif  //  defined(_DEBUG)
        
        // どのカスケードに属するかを再計算
        for (int index = 0; index < ShadowBufferSize; ++index)
        {
            float4 wvpPos = mul(float4(pin.w_position.xyz, 1.0f), cascade_light_view_projection[index]);
            wvpPos /= wvpPos.w;
            wvpPos.y = -wvpPos.y;
            wvpPos.xy = 0.5f * wvpPos.xy + 0.5f;
            
            if (wvpPos.z >= 0 && wvpPos.z <= 1 && wvpPos.x >= 0 && wvpPos.x <= 1 && wvpPos.y >= 0 && wvpPos.y <= 1)
            {
#if 01  //  本来はデバッグ用の機能なので残しておく
                debug_shadowmap_index = index;
#endif  //  defined(_DEBUG)
                break;
            }
        }
        
#if 01  //  本来はデバッグ用の機能なので残しておく
        if (debug_shadowmap_index >= 0)
        {
            float col = rcp((float) (debug_shadowmap_index / 3 + 1));
            float r = debug_shadowmap_index % 3 == 0;
            float g = debug_shadowmap_index % 3 == 1;
            float b = debug_shadowmap_index % 3 == 2;
            final_color = float3(r, g, b) * col;
        }
        else
        {
            final_color = 0;
        }
#endif  //  defined(_DEBUG)
    }

    // トーンマッピング & ガンマ補正 (最後に適用)
    final_color = pow(final_color, 1.0f / GammaFactor); // Linear to sRGB
    
    PS_OUTPUT o;
    o.color = float4(final_color, base_color_srgb.a);

    // 法線を 0..1 にパックし Roughness を A に格納
    float3 n_packed = normalize(N) * 0.5f + 0.5f;
    o.normal_roughness = float4(n_packed, saturate(roughness));

    // Metallic, Occlusion を格納（残りは予約）
    o.material = float4(saturate(metallic), saturate(occlusion), 0.0f, 1.0f);
    return o;
    //return float4(final_color, base_color_srgb.a);
}