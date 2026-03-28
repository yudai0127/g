#include "VolumetricFog.hlsli" 
// VolumetricFog.hlsli 内で Atmosphere.hlsli と CascadeShadowMap.hlsli がincludeされている前提です

// ================================================================================================
// 定義 & リソース
// ================================================================================================
#define POINT 0
#define LINEAR 1
#define MAX_STEPS 64          // レイトレーシングのステップ数（品質と負荷のバランス調整）
#define MAX_RAY_DISTANCE 400.0f // フォグ計算を行う最大距離

SamplerState sampler_states[6] : register(s0);
SamplerComparisonState comparison_sampler_state : register(s6);

// t0: Scene Depth
// t1-t4: Cascade Shadow Maps
Texture2D texture_maps[4] : register(t0);

// t5: Cloud Shadow Map (雲の影用)
Texture2D<float4> g_CloudShadowMap : register(t5);

// t10: 3D Noise Texture (フォグのムラ用)
Texture3D noise_3d : register(t10);

// ================================================================================================
// ヘルパー関数
// ================================================================================================

// 深度からワールド座標を復元
float3 GetWorldPosition(float2 texCoord, float depth)
{
    float4 clipSpacePosition = float4(
        texCoord.x * 2.0f - 1.0f,
       -(texCoord.y * 2.0f - 1.0f),
        depth,
        1.0f);
    float4 worldPosition = mul(clipSpacePosition, inverse_view_projection);
    return worldPosition.xyz / worldPosition.w;
}

// Interleaved Gradient Noise (高品質なディザリング用)
float GetInterleavedGradientNoise(float2 pixelPos)
{
    float3 magic = float3(0.06711056f, 0.00583715f, 52.9829189f);
    return frac(magic.z * frac(dot(pixelPos, magic.xy)));
}

// Henyey-Greenstein 位相関数 (光の散乱特性、God Rayの鋭さを制御)
float PhaseHenyeyGreenstein(float cosTheta, float g)
{
    float g2 = g * g;
    float denom = 1.0f + g2 - 2.0f * g * cosTheta;
    return (1.0f - g2) / (4.0f * 3.14159265f * pow(max(0.001f, denom), 1.5f));
}

// フォグの密度ノイズを取得
float SampleFogNoise(float3 position)
{
    float3 wind_dir = normalize(_wind_direction + float3(0.001f, 0.0f, 0.0f));
    float3 scroll = wind_dir * (_wind_speed * time * _time_scale);
    
    // ベースノイズと詳細ノイズをブレンドする場合などはここで調整
    float noise = noise_3d.SampleLevel(sampler_states[LINEAR], position * _noise_scale + scroll, 0).x;
    return saturate(noise);
}

// ------------------------------------------------------------------------------------------------
// シャドウ計算 (カスケード + 雲)
// ------------------------------------------------------------------------------------------------

// 雲の影を取得
float GetCloudShadow(float3 worldPos)
{
    const float CLOUD_LAYER_HEIGHT = 6600.0f; // 生成パスと一致させる
    const float WORLD_RANGE = 20000.0f; // 生成パスと一致させる
    const float CLOUD_SCALE = 1.0f / WORLD_RANGE;
    
    float3 L = normalize(sunDirection);
    if (worldPos.y > CLOUD_LAYER_HEIGHT)
        return 1.0f;

    // 現在のフォグ地点から太陽方向へレイを飛ばし、雲層との交点を求める
    float distToCloud = (CLOUD_LAYER_HEIGHT - worldPos.y) / max(0.01f, L.y);
    float3 hitPos = worldPos + L * distToCloud;

    // --- UV計算の修正 ---
    // 生成時と同じく「カメラ位置中心」の座標系に変換
    float2 relativePos = hitPos.xz - camera_position.xz;
    float2 cloudUV = relativePos * CLOUD_SCALE + 0.5f; // -0.5~0.5 を 0~1 に変換

    // 透過率(1.0=光が通る)をサンプリング
    float transmittance = g_CloudShadowMap.SampleLevel(sampler_states[LINEAR], cloudUV, 0).r;
    
    // コントラスト調整（光の筋を強調したい場合はここを調整）
    // transmittance が 1.0 に近いほど光が強く差し込む
    //float shadow = smoothstep(0.3f, 0.9f, transmittance);
    //float shadow = smoothstep(0.4f, 0.6f, transmittance);
    float shadow = smoothstep(0.45f, 0.55f, transmittance);
    return shadow;
}

// カスケードシャドウと雲シャドウを統合
float GetCombinedShadow(float3 worldPos)
{
    float shadow = 1.0f;
    float3 L = normalize(sunDirection);

    // 1. カスケードシャドウ (地形やオブジェクトの影)
    [unroll]
    for (int i = 0; i < ShadowBufferSize; ++i)
    {
        float4 p = mul(float4(worldPos, 1.0f), cascade_light_view_projection[i]);
        p /= p.w;

        if (p.x > -1.0f && p.x < 1.0f && p.y > -1.0f && p.y < 1.0f && p.z > 0.0f && p.z < 1.0f)
        {
            float2 uv = float2(p.x * 0.5f + 0.5f, -p.y * 0.5f + 0.5f);
            
            // 境界付近のフェード
            float fade = saturate(1.0f - cascade_shadow_attenuation * (float)i);
            
            // PCFサンプリングなどはSamplerComparisonStateに任せる
            float cShadow = texture_maps[1 + i].SampleCmpLevelZero(comparison_sampler_state, uv, p.z - cascade_shadow_bias.x).r;
            
            shadow = lerp(1.0f, cShadow, fade);
            break; // 最も詳細なカスケードが見つかったら終了
        }
    }

    // 2. 雲の影を乗算 (これが光の筋を作る)
    shadow *= GetCloudShadow(worldPos);

    return shadow;
}

// ================================================================================================
// メインシェーダー
// ================================================================================================

float4 main(VS_OUT pin) : SV_TARGET
{
    // 1. シーン情報の取得
    float depth = texture_maps[0].SampleLevel(sampler_states[POINT], pin.texcoord, 0).x;
    float3 worldPos = GetWorldPosition(pin.texcoord, depth);
    float3 rayOrigin = camera_position.xyz;
    float3 rayDirVec = worldPos - rayOrigin;
    float sceneDist = length(rayDirVec);
    float3 rayDir = normalize(rayDirVec);

    // 2. レイマーチング区間の設定
    float rayLen = min(sceneDist, _fog_cutoff_distance);
    rayLen = min(rayLen, MAX_RAY_DISTANCE); // 遠景の無駄な計算を省く

    // 3. ディザリング (バンディング対策)
    float jitter = (_enable_dither) ? GetInterleavedGradientNoise(pin.position.xy) : 0.5f;
    
    float stepSize = rayLen / (float)MAX_STEPS;
    float3 currentPos = rayOrigin + rayDir * (stepSize * jitter);

    // 4. Mie散乱係数の計算 (視線と太陽光の角度)
    float3 L = normalize(sunDirection);
    float cosTheta = dot(rayDir, L);
    float miePhase = PhaseHenyeyGreenstein(cosTheta, _mie_scattering_coef);

    // 5. レイマーチング ループ
    float3 accumColor = 0.0f;
    float transmittance = 1.0f;

    [loop]
    for (int i = 0; i < MAX_STEPS; ++i)
    {
        // --- 密度の計算 ---
        // 高さフォグ
        float h = currentPos.y - _ground_level;
        float heightFactor = exp(-max(0.0f, h) * _fog_height_falloff);
        
        // ノイズ
        float noise = SampleFogNoise(currentPos);
        
        // 最終密度
        float localDensity = _fog_density * heightFactor * noise;

        if (localDensity > 0.00001f)
        {
            // --- ライティング ---
            // 統合シャドウ（雲 + カスケード）を取得
            float lightVis = GetCombinedShadow(currentPos);

            // 太陽光の計算: 強度 * 色 * 影(光の筋) * 位相関数
            // lightVis が 1.0 なら光が通り（筋になる）、0.0 なら影
            float3 sunLight = sunIntensity * _fog_color.rgb * lightVis * miePhase;

            // 環境光 (完全な黒にならないように)
            float3 ambient = _fog_color.rgb * _ambient_boost * 0.1f; 
            
            // Rayleigh散乱項を加える場合はここで加算

            // インスキャッタリング (Scattering)
            float3 scattering = (sunLight + ambient) * localDensity;

            // 消散 (Extinction)
            float extinction = localDensity * 1.0f; // 吸収係数などを掛けて調整可

            // 積分 (解析的積分近似)
            float stepTransmittance = exp(-extinction * stepSize);
            
            // エネルギー保存を考慮した蓄積
            // (Scattering * (1 - exp(-Ext * Step)) / Ext)
            float3 integratedScattering = scattering * (transmittance * (1.0f - stepTransmittance) / max(0.0001f, extinction));
            
            accumColor += integratedScattering;
            transmittance *= stepTransmittance;
        }

        currentPos += rayDir * stepSize;

        // 完全に不透明になったら終了
        if (transmittance < 0.01f) break;
    }

    // マルチスキャッタリングの近似（オプション：全体を少し明るく馴染ませる）
    accumColor += _fog_color.rgb * _multi_scatter_strength * (1.0f - transmittance);

    return float4(accumColor, 1.0f - transmittance); // Alphaはフォグの適用度
}