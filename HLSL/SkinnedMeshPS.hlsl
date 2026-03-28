// SkinnedMeshPS.hlsl - 物理ベースレンダリングとスキニングの統合版

#include "SkinnedMesh.hlsli"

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

// レジスタ番号の重複を避けるため、t8以降を使用
TextureCube diffuse_iem : register(t8); // 拡散反射用IBLキューブマップ
TextureCube specular_pmrem : register(t9); // 鏡面反射用IBLキューブマップ
Texture2D lut_ggx : register(t10); // BRDF LUTテクスチャ

// シャドウマップ
Texture2D shadow_map : register(t7);
SamplerState shadow_sampler_state : register(s3);

float4 main(VS_OUT pin, bool is_front_face : SV_IsFrontFace) : SV_TARGET
{
    // --- 1. マテリアルプロパティの準備 ---
    material_constants m = materials[material];

    // ベースカラーとアルファ
    //float4 base_color_srgb = textureMap.Sample(sampler_aniso, pin.texcoord);
    //float alpha = base_color_srgb.a;
    //float3 base_color_linear = pow(base_color_srgb.rgb, GammaFactor); // sRGB to Linear

    float4 base_color_srgb = m.pbr_metallic_roughness.basecolor_factor = float4(1, 1, 1, 1.0f);
    if (m.pbr_metallic_roughness.basecolor_texture.index > -1)
    {
        float4 sampled = material_textures[BASECOLOR_TEXTURE].Sample(sampler_aniso, pin.texcoord);
        // リニア空間へ
        sampled.rgb = pow(sampled.rgb, GammaFactor);
        base_color_srgb *= sampled;
    }
    
    // 自己発光
    float3 emissive = m.emissive_factor;
    if (m.emissive_texture.index > -1)
    {
        emissive *= pow(material_textures[EMISSIVE_TEXTURE].Sample(sampler_aniso, pin.texcoord).rgb, 2.2);
    }
    
    // --- 法線と各種ベクトルの準備 ---
    float3 N_geom = normalize(pin.world_normal.xyz); // ジオメトリ法線
    if (!is_front_face && m.double_sided)
    {
        N_geom = -N_geom;
    }
    float3 N = N_geom; // シェーディング法線

    // 法線マッピング
    if (m.normal_texture.index > -1 && has_tangent > 0)
    {
        float3 T = normalize(pin.world_tangent.xyz);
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
    // 最小ラフネスを保証して0除算を防ぐ
    roughness = max(roughness, 0.04);

    
    
     // --- 6. 遮蔽 (Occlusion) の適用 ---
    float occlusion = 1.0;
    if (m.occlusion_texture.index > -1)
    {
        // OcclusionはRチャンネルに格納
        occlusion = material_textures[OCCLUSION_TEXTURE].Sample(sampler_linear, pin.texcoord).r;
        occlusion = lerp(1.0, occlusion, m.occlusion_texture.strength);
    }
    
    float3 V = normalize(camera_position.xyz - pin.world_position.xyz); // View vector
    float3 L = normalize(-directional_light_direction.xyz); // Light vector
    float3 H = normalize(V + L); // Halfway vector
    
    float NdotV = max(dot(N, V), 1e-4);
    float NdotL = max(dot(N, L), 0.0);
    float NdotH = max(dot(N, H), 0.0);
    float VdotH = max(dot(V, H), 0.0);

    // --- 3. BRDFの基本パラメータ計算 ---
    //float3 albedo = base_color_linear;
    float3 albedo =base_color_srgb;
    float3 F0 = lerp(float3(0.04, 0.04, 0.04), albedo, metallic);

    // --- 4. 直接光 (Direct Lighting) の計算 ---
    float3 direct_light_radiance = 0.0f;
    if (NdotL > 0.0f)
    {
        // BRDF計算
        float D = D_GGX(NdotH, roughness);
        float G = G_Smith(NdotV, NdotL, roughness);
        float3 F = F_Schlick(VdotH, F0);
        
        // 分母 (Cook-Torrance BRDF)
        float denominator = 4.0 * NdotV * NdotL + 1e-4; // ゼロ除算防止
        float3 specular_brdf = (D * G * F) / denominator;

        // エネルギー保存
        // kSは鏡面反射で反射した光の割合
        float3 kS = F;
        // kDは鏡面反射"しなかった"光の割合
        float3 kD = 1.0 - kS;
        kD *= (1.0 - metallic); // 金属は拡散反射しない

        // 拡散反射光 = Lambert * 光の色 * 光量
        float3 diffuse_contrib = (kD * albedo / PI);

        // 直接光 = (拡散 + 鏡面) * ライトカラー * NdotL * 影
        direct_light_radiance = (diffuse_contrib + specular_brdf) * directional_light_color.rgb * NdotL;
    
      
    }

    // --- 5. 間接光 (Indirect Lighting / IBL) の計算 ---
    // フレネル (IBL用)
    float3 F_ibl = F_SchlickRoughness(NdotV, F0, roughness);

    // エネルギー保存 (IBL用)
    float3 kS_ibl = F_ibl;
    float3 kD_ibl = (1.0 - kS_ibl) * (1.0 - metallic);
    
    // 間接拡散光 (Diffuse IBL)
    float3 irradiance = diffuse_iem.SampleLevel(sampler_linear, N, 0).rgb;
    float3 diffuse_ibl = kD_ibl * albedo * irradiance;

    // 間接鏡面光 (Specular IBL)
    // PMREMのミップレベルを粗さに応じて選択
    const float MAX_REFLECTION_LOD = 7.0; // PMREMキューブマップの最大LODレベル
    float lod = roughness * MAX_REFLECTION_LOD;
    float3 R = reflect(-V, N); // 反射ベクトル
    float3 specular_pmrem_sample = specular_pmrem.SampleLevel(sampler_linear, R, lod).rgb;

    // BRDFルックアップテーブル(LUT)から補正項を取得
    float2 brdf_lut_sample = lut_ggx.Sample(sampler_linear, float2(NdotV, roughness)).rg;
    float3 specular_ibl = specular_pmrem_sample * (F_ibl * brdf_lut_sample.x + brdf_lut_sample.y);
    
    float3 indirect_light_radiance = diffuse_ibl + specular_ibl;

    float3 ambient_contribution = ambient_color.rgb * albedo;
    indirect_light_radiance += ambient_contribution;
    
    // 間接光にのみ適用するのが一般的
    float3 ambient_radiance = indirect_light_radiance * occlusion;
    // --- 7. 最終合成 ---
   
    float3 final_color = direct_light_radiance + ambient_radiance + emissive;

    // トーンマッピング & ガンマ補正 (最後に適用)
    //final_color = ACESFilmicToneMapping(final_color);
    
    final_color = pow(final_color, 1.0 / GammaFactor); // Linear to sRGB

    //return float4(final_color, alpha);
    return float4(final_color, base_color_srgb.a);
}

////クロノスPBR
//float4 main(VS_OUT pin, bool is_front_face : SV_IsFrontFace) : SV_TARGET
//{
//    // マテリアル情報取得
//    material_constants m = materials[material];

//    // ベースカラー取得
//    float4 basecolor = textureMap.Sample(sampler_aniso, pin.texcoord) * pin.color;
//    float alpha = basecolor.a;
//    basecolor = pow(basecolor, GammaFactor); // リニア空間に変換
    
    
    
//    // 金属質/粗さを取得
//    float roughness_value = m.pbr_metallic_roughness.roughness_factor;
//    float metallic = m.pbr_metallic_roughness.metallic_factor;
//    if (m.pbr_metallic_roughness.metallic_roughness_texture.index > -1)
//    {
//        float4 sampled = material_textures[METALLIC_ROUGHNESS_TEXTURE].Sample(sampler_linear, pin.texcoord);
//        roughness_value *= sampled.g; // 粗さはGチャンネルに格納されている
//        metallic *= sampled.b; // 金属度はBチャンネルに格納されている
//    }

//    // 値の範囲を適正に保つ
//    roughness_value = clamp(roughness, 0.08f, 0.95f);
//    metallic = saturate(metalness);

//    // クリアコートパラメータ
//    float coat_strength = saturate(clearcoat_strength);
//    float coat_roughness = max(saturate(clearcoat_roughness), 0.04f);
    
//     // 自己発光色
//    float3 emisive_color = m.emissive_factor;
//    if (m.emissive_texture.index > -1)
//    {
//        float3 emisive = material_textures[EMISSIVE_TEXTURE].Sample(sampler_aniso, pin.texcoord).rgb;
//        // リニア空間へ
//        emisive.rgb = pow(emisive.rgb, GammaFactor);
//        emisive_color.rgb *= emisive.rgb;
//    }
//    // 法線・視線・光線の計算
//    float3 N = normalize(pin.world_normal.xyz);
//    float3 T = normalize(pin.world_tangent.xyz);
//    float3 B = normalize(cross(N, T));
    
//    // 面の裏側の場合は法線を反転
//    if (is_front_face == false && m.double_sided == 1)
//    {
//        N = -N;
//        T = -T;
//        B = -B;
//    }
    
//    // 法線マッピングの適用
//    if (m.normal_texture.index > -1 && has_tangent > 0)
//    {
//        float4 sampled = material_textures[NORMAL_TEXTURE].Sample(sampler_linear, pin.texcoord);
//        float3 normal_factor = sampled.xyz;
//        normal_factor = (normal_factor * 2.0f) - 1.0f;
//        normal_factor = normalize(normal_factor * float3(m.normal_texture.scale, m.normal_texture.scale, 1.0f));
//        N = normalize((normal_factor.x * T) + (normal_factor.y * B) + (normal_factor.z * N));
//    }

//    // 視線と光源の計算
//    float3 V = normalize(camera_position.xyz - pin.world_position.xyz);
//    float3 L = normalize(-directional_light_direction.xyz);
//    float3 H = normalize(V + L);

//    // 拡散反射率（非金属ならアルベド、金属なら0）
//    float3 albedo = basecolor.rgb;
//    float3 diffuse_reflectance = lerp(albedo, float3(0.0, 0.0, 0.0), metallic);

//    // フレネル係数の基本値（F0）
//    // 非金属の場合は0.04、金属の場合はアルベド
//    float3 F0 = lerp(float3(0.04f, 0.04f, 0.04f), albedo, metallic);

//    float3 total_diffuse = 0;
//    float3 total_specular = 0;
//    float3 total_clearcoat = 0;
    
//    // -------------------------
//    // 直接光の計算
//    // -------------------------
//    float NdotL = max(dot(N, L), 0.0);
    
//    if (NdotL > 0.0)
//    {
//        // スペキュラBRDF計算
//        float3 specular = CalcImageBasedSpecularBRDF(N, H, V, L, roughness_value, F0);
        
//        // エネルギー保存則に基づいた拡散反射
//        float3 kS = specular;
//        float3 kD = float3(1.0, 1.0, 1.0) - kS;
//        kD *= (1.0 - metallic); // 金属は拡散反射しない
        
//        // 拡散反射項（Lambert）
//        float3 diffuse = kD * diffuse_reflectance / PI;
        
//        // シャドウマッピングの適用
//        //float shadow_factor = 1.0;
//        //float depth = shadow_map.Sample(shadow_sampler_state, pin.shadow_texcoord.xy).r;
//        //if (pin.shadow_texcoord.z - depth > shadow_bias)
//        //{
//        //    shadow_factor = shadow_attenuation;
//        //}
        
//        // 直接光への寄与
//        total_diffuse += diffuse * directional_light_color.rgb * NdotL /** shadow_factor*/;
//        total_specular += specular * directional_light_color.rgb * NdotL /** shadow_factor*/;
        
//        // クリアコート層の計算
//        if (coat_strength > 0.0)
//        {
//            float3 clearcoat = CalcClearCoatBRDF(N, V, L, H, coat_roughness) * directional_light_color.rgb /** shadow_factor*/;
//            total_clearcoat += clearcoat * coat_strength;
//        }
//    }
    
    
    
//    // -------------------------
//    // IBL（間接光）の計算
//    // -------------------------
//    // 拡散IBL
//    float3 irradiance = diffuse_iem.Sample(sampler_linear, N).rgb;
    
//    // 粗さに基づいたフレネル
//    float3 F_ibl = CalcFresnelSchlickRoughness(max(dot(N, V), 0.0), F0, roughness_value);
//    float3 kS_ibl = F_ibl;
//    float3 kD_ibl = (1.0 - kS_ibl) * (1.0 - metallic);
    
//    // 拡散IBLの寄与
//    total_diffuse += kD_ibl * diffuse_reflectance * irradiance;
    
//    // 鏡面反射IBL
//    total_specular += ImageBasedSpecularIBL(N, V, roughness_value, F0, lut_ggx, specular_pmrem, sampler_linear);
    
//    // クリアコートのIBL反射
//    if (coat_strength > 0.0)
//    {
//        float3 R = reflect(-V, N);
//        float NdotV = max(dot(N, V), 0.0);
//        float3 coat_F0 = float3(0.04, 0.04, 0.04);
        
//        // クリアコート用の画像ベースIBL
//        float3 coat_specular = ImageBasedSpecularIBL(N, V, coat_roughness, coat_F0,
//                                                    lut_ggx, specular_pmrem, sampler_linear);
//        total_clearcoat += coat_specular * coat_strength;
//    }
    
//     // -------------------------
//    // 光の遮蔽値を取得
//    // -------------------------
//    float occlusion_factor = 1.0f;
//    if (m.occlusion_texture.index > -1)
//    {
//        float4 sampled = material_textures[OCCLUSION_TEXTURE].Sample(sampler_linear, pin.texcoord);
//        occlusion_factor *= sampled.r;
//    }
//    const float occlusion_strength = m.occlusion_texture.strength;
    
//    // 遮蔽処理を適用（主に間接光に影響）
//    total_diffuse = lerp(total_diffuse, total_diffuse * occlusion_factor, occlusion_strength);
//    total_specular = lerp(total_specular, total_specular * occlusion_factor, occlusion_strength);
    
    
//    // -------------------------
//    // アンビエント光
//    // -------------------------
//    float3 ambient = ambient_color.rgb * albedo * 0.1;
    
//    // -------------------------
//    // 全体合成
//    // -------------------------
//    float3 base_material = total_diffuse + total_specular;
//    float coat_attenuation = lerp(1.0, 0.8, coat_strength);
    
//    // 最終カラーの計算
//    float3 final_color = base_material * coat_attenuation + total_clearcoat + ambient + emisive_color;

//    //// トーンマッピングを適用
//    //final_color = ACESFilmicToneMapping(final_color);

//    //// ガンマ補正
//    //final_color = pow(final_color, 1.0f / GammaFactor);

//    return float4(final_color, alpha);
//}

//授業PBR
//float4 main(VS_OUT pin, bool is_front_face : SV_IsFrontFace) : SV_TARGET
//{
//    material_constants m = materials[material];
    
//    // ベースカラーを取得
//    // ベースカラー取得
//    float4 base_color = textureMap.Sample(sampler_aniso, pin.texcoord) * pin.color;
//    float alpha = base_color.a;
//    base_color = pow(base_color, GammaFactor); // リニア空間に変換
    
//    // 自己発光色
//    float3 emisive_color = m.emissive_factor;
//    if (m.emissive_texture.index > -1)
//    {
//        float3 emisive = material_textures[EMISSIVE_TEXTURE].Sample(sampler_aniso, pin.texcoord).rgb;
//        // リニア空間へ
//        emisive.rgb = pow(emisive.rgb, GammaFactor);
//        emisive_color.rgb *= emisive.rgb;
//    }
    
//    // 法線/従法線/接線
//    float3 N = normalize(pin.world_normal.xyz);
//    float3 T = has_tangent ? normalize(pin.world_tangent.xyz) : float3(1, 0, 0);
//    float sigma = has_tangent ? pin.world_tangent.w : 1.0;
//    T = normalize(T - N * dot(N, T));
//    float3 B = normalize(cross(N, T) * sigma);
//    // 裏面描画の場合は反転しておく
//    if (is_front_face == false)
//    {
//        T = -T;
//        B = -B;
//        N = -N;
//    }
    
//    // 法線マッピング
//    if (m.normal_texture.index > -1)
//    {
//        float4 sampled = material_textures[NORMAL_TEXTURE].Sample(sampler_linear, pin.texcoord);
//        float3 normal_factor = sampled.xyz;
//        normal_factor = (normal_factor * 2.0f) - 1.0f;
//        normal_factor = normalize(normal_factor * float3(m.normal_texture.scale, m.normal_texture.scale, 1.0f));
//        N = normalize((normal_factor.x * T) + (normal_factor.y * B) + (normal_factor.z * N));
//    }
    
//    // 金属質/粗さを取得
//    float roughness = m.pbr_metallic_roughness.roughness_factor;
//    float metalness = m.pbr_metallic_roughness.metallic_factor;
//    if (m.pbr_metallic_roughness.metallic_roughness_texture.index > -1)
//    {
//        float4 sampled = material_textures[METALLIC_ROUGHNESS_TEXTURE].Sample(sampler_linear, pin.texcoord);
//        roughness *= sampled.g;
//        metalness *= sampled.b;
//    }
//#if 01 // 確認用のコードなので本来は不要
//    roughness = clamp(roughness + roughness, 0.0001f, 1.0f);
//    metalness = clamp(metalness + metalness, 0.0001f, 1.0f);
//#endif
    
//    // 光の遮蔽値を取得
//    float occlusion_factor = 1.0f;
//    if (m.occlusion_texture.index > -1)
//    {
//        float4 sampled = material_textures[OCCLUSION_TEXTURE].Sample(sampler_linear, pin.texcoord);
//        occlusion_factor *= sampled.r;
//    }
//    const float occlusion_strength = m.occlusion_texture.strength;
    
//    // (非金属部分)
//    float4 albedo = base_color;
    
//    // 入射光のうち拡散反射になる割合
//    float3 diffuse_reflectance = lerp(albedo.rgb, 0.0f, metalness);
    
//    // 垂直反射時のフレネル反射率(非金属でも最低4%は鏡面反射する)
//    float3 F0 = lerp(0.04f, albedo.rgb, metalness);
    
//    // 視線ベクトル
//    float3 V = normalize(pin.world_position.xyz - camera_position.xyz);

//    // 直接光のシェーディング
//    float3 total_diffuse = 0, total_specular = 0;
//    {
//        // 平行光源の処理
//        {
//            float3 diffuse = (float3) 0, specular = (float3) 0;
//            float3 L = normalize(directional_light_direction.xyz);
//            float3 LC = directional_light_color.rgb * directional_light_color.a;
//            DirectBRDF(diffuse_reflectance, F0, N, V, L, LC, roughness, diffuse, specular);
            
            
//            total_diffuse += diffuse;
//            total_specular += specular;
//        }
//    }
    
//    // IBL処理
//    float3 ambient = ambient_color.rgb * ambient_color.a;
//    total_diffuse += ambient * DiffuseIBL(N, V, roughness, diffuse_reflectance, F0, diffuse_iem, sampler_linear);
//    total_specular += ambient * SpecularIBL(N, V, roughness, F0, lut_ggx, specular_pmrem, sampler_linear);
    
//    // 遮蔽処理
//    total_diffuse = lerp(total_diffuse, total_diffuse * occlusion_factor, occlusion_strength);
//    total_specular = lerp(total_specular, total_specular * occlusion_factor, occlusion_strength);
    
//    // 色生成
//    float3 color = total_diffuse + total_specular + emisive_color;
//    // sRGB空間へ
//    color.rgb = pow(color.rgb, 1.0f / GammaFactor);
//    return float4(color, base_color.a);
//}


//ディズニーPBR
//float4 main(VS_OUT pin, bool is_front_face : SV_IsFrontFace) : SV_TARGET
//{
//    // ガンマ係数
//    static const float GammaFactor = 2.2f;

//    // マテリアル情報取得
//    material_constants m = materials[material];

//    // ベースカラー取得
//    float4 basecolor = textureMap.Sample(sampler_aniso, pin.texcoord) * pin.color;
//    float alpha = basecolor.a;
//    basecolor = pow(basecolor, GammaFactor); // リニア空間に変換
    
//    // 金属度・粗さ
//    float roughness_value = max(saturate(roughness), 0.04f);
//    float metallic = saturate(metalness);

//    // クリアコートパラメータ
//    float coat_strength = saturate(clearcoat_strength);
//    float coat_roughness = max(saturate(clearcoat_roughness), 0.04f);
    
//    // 法線・視線・光線の計算
//    float3 N = normalize(pin.world_normal.xyz);
//    float3 T = normalize(pin.world_tangent.xyz);
//    float3 B = normalize(cross(N, T));
    
//    // 面の裏側の場合は法線を反転
//    if (is_front_face == false && m.double_sided == 1)
//    {
//        N = -N;
//        T = -T;
//        B = -B;
//    }
    
//    // 法線マッピングの適用
//    if (m.normal_texture.index > -1 && has_tangent > 0)
//    {
//        float4 sampled = material_textures[NORMAL_TEXTURE].Sample(sampler_linear, pin.texcoord);
//        float3 normal_factor = sampled.xyz;
//        normal_factor = (normal_factor * 2.0f) - 1.0f;
//        normal_factor = normalize(normal_factor * float3(m.normal_texture.scale, m.normal_texture.scale, 1.0f));
//        N = normalize((normal_factor.x * T) + (normal_factor.y * B) + (normal_factor.z * N));
//    }
    
//    // 視線と光源の計算
//    float3 V = normalize(camera_position.xyz - pin.world_position.xyz);
//    float3 L = normalize(-directional_light_direction.xyz);
//    float3 H = normalize(V + L);
    
//    // ディズニーPBR用のパラメータ設定
//    float3 albedo = basecolor.rgb;
    
//    // ディズニーPBR用の追加パラメータ
//    float subsurface = 0.0; // サブサーフェス散乱の強さ（0.0-1.0）
//    float specular = 0.5; // 非金属の場合のスペキュラ強度
//    float specularTint = 0.0; // スペキュラがベースカラー方向に調整される量
//    float anisotropic = 0.0; // 異方性の量（0.0=等方性）
//    float sheen = 0.0; // シーン反射量
//    float sheenTint = 0.5; // シーンがベースカラー方向に調整される量
//    float clearcoat = coat_strength; // クリアコート強度
//    float clearcoatGloss = 1.0 - coat_roughness; // クリアコートの光沢（1.0-roughness）

//    float3 total_lighting = float3(0.0, 0.0, 0.0);
    
//    // 直接光のディズニーPBR計算
//    float NdotL = max(dot(N, L), 0.0);
//    if (NdotL > 0.0)
//    {
//        // ディズニーBRDFを使った直接光の計算
//        float3 brdf = DisneyBRDF(L, V, N, H, T, B, albedo,
//                            subsurface, metallic, specular, specularTint,
//                            roughness_value, anisotropic, sheen, sheenTint,
//                            clearcoat, clearcoatGloss);
                            
//        total_lighting += brdf * directional_light_color.rgb * NdotL;
//    }
    
//    // IBL (Image Based Lighting) 環境光の計算
//    {
//        // 拡散IBLの計算
//        float3 irradiance = diffuse_iem.Sample(sampler_linear, N).rgb;
        
//        // 金属でない部分のみ拡散反射を適用（金属は拡散反射しない）
//        float3 diffuse_ibl = irradiance * albedo * (1.0 - metallic);
        
//        // 鏡面反射IBL
//        float3 R = reflect(-V, N);
//        float NdotV = max(dot(N, V), 0.0);
        
//        // フレネル反射率F0（非金属は0.04、金属はalbedo）
//        float3 F0 = lerp(float3(0.04, 0.04, 0.04), albedo, metallic);
        
//        // 粗さに基づいた鏡面反射
//        float lod = roughness_value * 7.0; // ミップマップレベル
//        float3 prefiltered_color = specular_pmrem.SampleLevel(sampler_linear, R, lod).rgb;
        
//        // BRDFの積分値を参照
//        float2 brdf = lut_ggx.Sample(sampler_linear, float2(NdotV, roughness_value)).rg;
//        float3 specular_ibl = prefiltered_color * (F0 * brdf.x + brdf.y);
        
//        // 環境光の合計
//        float ibl_strength = 1.0; // IBLの強さ調整
//        total_lighting += (diffuse_ibl + specular_ibl) * ibl_strength;
//    }
    
//    // アンビエント項
//    total_lighting += ambient_color.rgb * albedo * 0.1;
    
//    // トーンマッピングを適用 (ACESフィルミック)
//    total_lighting = ACESFilmicToneMapping(total_lighting);
    
//    // ガンマ補正
//    float3 final_color = pow(total_lighting, 1.0f / GammaFactor);

//    return float4(final_color, alpha);
//}


// ハイブリッドPBRシェーダー（ディズニーPBRとクロノスPBRの組み合わせ）
//float4 main(VS_OUT pin, bool is_front_face : SV_IsFrontFace) : SV_TARGET
//{
//    // マテリアル情報取得
//    material_constants m = materials[material];
    
//    // ベースカラーを取得
//    // ベースカラー取得
//    float4 basecolor = textureMap.Sample(sampler_aniso, pin.texcoord) * pin.color;
//    float alpha = basecolor.a;
//    basecolor = pow(basecolor, GammaFactor); // リニア空間に変換
    
//    // 金属質/粗さを取得
//    float roughness_value = m.pbr_metallic_roughness.roughness_factor;
//    float metallic = m.pbr_metallic_roughness.metallic_factor;
//    if (m.pbr_metallic_roughness.metallic_roughness_texture.index > -1)
//    {
//        float4 sampled = material_textures[METALLIC_ROUGHNESS_TEXTURE].Sample(sampler_linear, pin.texcoord);
//        roughness_value *= sampled.g; // 粗さはGチャンネルに格納されている
//        metallic *= sampled.b; // 金属度はBチャンネルに格納されている
//    }

//    // 値の範囲を適正に保つ
//    roughness_value = clamp(roughness_value, 0.08f, 0.95f);
//    metallic = saturate(metallic);

//    // クリアコートパラメータ
//    float coat_strength = saturate(clearcoat_strength);
//    float coat_roughness = max(saturate(clearcoat_roughness), 0.04f);
    
//    // 自己発光色
//    float3 emisive_color = m.emissive_factor;
//    if (m.emissive_texture.index > -1)
//    {
//        float3 emisive = material_textures[EMISSIVE_TEXTURE].Sample(sampler_aniso, pin.texcoord).rgb;
//        // リニア空間へ
//        emisive.rgb = pow(emisive.rgb, GammaFactor);
//        emisive_color.rgb *= emisive.rgb;
//    }
    
//    // 法線・視線・光線の計算
//    float3 N = normalize(pin.world_normal.xyz);
//    float3 T = normalize(pin.world_tangent.xyz);
//    float3 B = normalize(cross(N, T));
    
//    // 面の裏側の場合は法線を反転
//    if (is_front_face == false && m.double_sided == 1)
//    {
//        N = -N;
//        T = -T;
//        B = -B;
//    }
    
//    // 法線マッピングの適用
//    if (m.normal_texture.index > -1 && has_tangent > 0)
//    {
//        float4 sampled = material_textures[NORMAL_TEXTURE].Sample(sampler_linear, pin.texcoord);
//        float3 normal_factor = sampled.xyz;
//        normal_factor = (normal_factor * 2.0f) - 1.0f;
//        normal_factor = normalize(normal_factor * float3(m.normal_texture.scale, m.normal_texture.scale, 1.0f));
//        N = normalize((normal_factor.x * T) + (normal_factor.y * B) + (normal_factor.z * N));
//    }

//    // 視線と光源の計算
//    float3 V = normalize(camera_position.xyz - pin.world_position.xyz);
//    float3 L = normalize(-directional_light_direction.xyz);
//    float3 H = normalize(V + L);
    
//    // ディズニーPBR用の追加パラメータ設定
//    DisneyParams disney;
//    disney.subsurface = 0.0; // サブサーフェス散乱の強さ（0.0-1.0）
//    disney.specular = 0.5; // 非金属の場合のスペキュラ強度
//    disney.specularTint = 0.0; // スペキュラがベースカラー方向に調整される量
//    disney.anisotropic = 0.0; // 異方性の量（0.0=等方性）
//    disney.sheen = 0.0; // シーン反射量
//    disney.sheenTint = 0.5; // シーンがベースカラー方向に調整される量

//    // 光の遮蔽値を取得
//    float occlusion_factor = 1.0f;
//    if (m.occlusion_texture.index > -1)
//    {
//        float4 sampled = material_textures[OCCLUSION_TEXTURE].Sample(sampler_linear, pin.texcoord);
//        occlusion_factor *= sampled.r;
//    }
//    const float occlusion_strength = m.occlusion_texture.strength;
    
//    // 最終的なライティング結果を格納
//    float3 total_direct_lighting = float3(0.0, 0.0, 0.0);
//    float3 total_indirect_lighting = float3(0.0, 0.0, 0.0);
//    float3 total_clearcoat = float3(0.0, 0.0, 0.0);
    
//    // 拡散反射率（非金属ならアルベド、金属なら0）
//    float3 albedo = basecolor.rgb;
//    float3 diffuse_reflectance = lerp(albedo, float3(0.0, 0.0, 0.0), metallic);
    
//    // フレネル係数の基本値（F0）
//    // 非金属の場合は0.04、金属の場合はアルベド
//    float3 F0 = lerp(float3(0.04f, 0.04f, 0.04f), albedo, metallic);
    
//    float NdotL = max(dot(N, L), 0.0);
//    float NdotV = max(dot(N, V), 0.0);
    
//    // シャドウマッピングの適用
//    float shadow_factor = 1.0;
//    //float depth = shadow_map.Sample(shadow_sampler_state, pin.shadow_texcoord.xy).r;
//    //if (pin.shadow_texcoord.z - depth > shadow_bias)
//    //{
//    //    shadow_factor = shadow_attenuation;
//    //}
    
//    // -------------------------
//    // 直接光の計算 - ハイブリッドモデル
//    // -------------------------
//    if (NdotL > 0.0)
//    {
//        // クロノスPBRによる計算
//        {
//            // スペキュラBRDF計算
//            float3 specular = CalcImageBasedSpecularBRDF(N, H, V, L, roughness_value, F0);
            
//            // エネルギー保存則に基づいた拡散反射
//            float3 kS = specular;
//            float3 kD = float3(1.0, 1.0, 1.0) - kS;
//            kD *= (1.0 - metallic); // 金属は拡散反射しない
            
//            // 拡散反射項（Lambert）
//            float3 diffuse = kD * diffuse_reflectance / PI;
            
//            // 直接光への寄与
//            total_direct_lighting += (diffuse + specular) * directional_light_color.rgb * NdotL * shadow_factor * 0.5; // 0.5を乗じて50%の寄与とする
//        }
        
//        // ディズニーBRDFによる計算
//        {
//            float clearcoat = coat_strength;
//            float clearcoatGloss = 1.0 - coat_roughness;
            
//            // ディズニーBRDFを使った直接光の計算
//            float3 brdf = DisneyBRDF(L, V, N, H, T, B, albedo,
//                                disney.subsurface, metallic, disney.specular, disney.specularTint,
//                                roughness_value, disney.anisotropic, disney.sheen, disney.sheenTint,
//                                clearcoat, clearcoatGloss);
                                
//            total_direct_lighting += brdf * directional_light_color.rgb * NdotL * shadow_factor * 0.5; // 0.5を乗じて50%の寄与とする
//        }
        
//        // クリアコート層の計算 - 共通処理
//        if (coat_strength > 0.0)
//        {
//            float3 clearcoat = CalcClearCoatBRDF(N, V, L, H, coat_roughness) * directional_light_color.rgb * shadow_factor;
//            total_clearcoat += clearcoat * coat_strength;
//        }
//    }
    
//    // -------------------------
//    // IBL（間接光）の計算
//    // -------------------------
//    // 拡散IBL
//    float3 irradiance = diffuse_iem.Sample(sampler_linear, N).rgb;
    
//    // クロノスPBR方式のIBL
//    {
//        // 粗さに基づいたフレネル
//        float3 F_ibl = CalcFresnelSchlickRoughness(max(dot(N, V), 0.0), F0, roughness_value);
//        float3 kS_ibl = F_ibl;
//        float3 kD_ibl = (1.0 - kS_ibl) * (1.0 - metallic);
        
//        // 拡散IBLの寄与
//        float3 diffuse_ibl = kD_ibl * diffuse_reflectance * irradiance;
        
//        // 鏡面反射IBL
//        float3 specular_ibl = ImageBasedSpecularIBL(N, V, roughness_value, F0, lut_ggx, specular_pmrem, sampler_linear);
        
//        total_indirect_lighting += (diffuse_ibl + specular_ibl) * 0.5; // 0.5を乗じて50%の寄与とする
//    }
    
//    // ディズニーPBR方式のIBL
//    {
//        // 金属でない部分のみ拡散反射を適用（金属は拡散反射しない）
//        float3 diffuse_ibl = irradiance * albedo * (1.0 - metallic);
        
//        // 反射ベクトル
//        float3 R = reflect(-V, N);
        
//        // 粗さに基づいた鏡面反射
//        float lod = roughness_value * 7.0; // ミップマップレベル
//        float3 prefiltered_color = specular_pmrem.SampleLevel(sampler_linear, R, lod).rgb;
        
//        // BRDFの積分値を参照
//        float2 brdf = lut_ggx.Sample(sampler_linear, float2(NdotV, roughness_value)).rg;
//        float3 specular_ibl = prefiltered_color * (F0 * brdf.x + brdf.y);
        
//        // IBLの寄与
//        float ibl_strength = 1.0; // IBLの強さ調整
//        total_indirect_lighting += (diffuse_ibl + specular_ibl) * ibl_strength * 0.5; // 0.5を乗じて50%の寄与とする
//    }
    
//    // クリアコートのIBL反射
//    if (coat_strength > 0.0)
//    {
//        float3 R = reflect(-V, N);
//        float3 coat_F0 = float3(0.04, 0.04, 0.04);
        
//        // クリアコート用の画像ベースIBL
//        float3 coat_specular = ImageBasedSpecularIBL(N, V, coat_roughness, coat_F0,
//                                                  lut_ggx, specular_pmrem, sampler_linear);
//        total_clearcoat += coat_specular * coat_strength;
//    }
    
//    // 遮蔽処理を適用（主に間接光に影響）
//    total_indirect_lighting = lerp(total_indirect_lighting, total_indirect_lighting * occlusion_factor, occlusion_strength);
    
//    // -------------------------
//    // アンビエント光
//    // -------------------------
//    float3 ambient = ambient_color.rgb * albedo * 0.1;
    
//    // -------------------------
//    // 全体合成
//    // -------------------------
//    float coat_attenuation = lerp(1.0, 0.8, coat_strength);
//    float3 base_lighting = (total_direct_lighting + total_indirect_lighting) * coat_attenuation;
    
//    // 最終カラーの計算
//    float3 final_color = base_lighting + total_clearcoat + ambient + emisive_color;
    
//    // トーンマッピングを適用
//    //final_color = ACESFilmicToneMapping(final_color);
    
//    // ガンマ補正
//    //final_color = pow(final_color, 1.0f / GammaFactor);

//    return float4(final_color, alpha);
//}