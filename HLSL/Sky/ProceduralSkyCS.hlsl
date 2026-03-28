#include "Skymap.hlsli" 

static const float PI = 3.14159265;
static const int NUM_SAMPLES = 16;
static const int NUM_LIGHT_SAMPLES = 64;

RWTexture2DArray<float4> g_SkyCubemap : register(u0);

[numthreads(8, 8, 1)]
void main(uint3 dispatchID : SV_DispatchThreadID)
{
    // --- 1. 視線方向の計算 ---
    uint width, height, numFaces;
    g_SkyCubemap.GetDimensions(width, height, numFaces);
    
    float2 uv = (float2(dispatchID.xy) + 0.5f) / float2(width, height);
    float2 ndc = uv * 2.0f - 1.0f;
    ndc.y = -ndc.y;
    
    float3 worldPosKm;
    switch (dispatchID.z)
    {
        case 0:
            worldPosKm = normalize(float3(1.0, ndc.y, -ndc.x));
            break;
        case 1:
            worldPosKm = normalize(float3(-1.0, ndc.y, ndc.x));
            break;
        case 2:
            worldPosKm = normalize(float3(ndc.x, 1.0, -ndc.y));
            break;
        case 3:
            worldPosKm = normalize(float3(ndc.x, -1.0, ndc.y));
            break;
        case 4:
            worldPosKm = normalize(float3(ndc.x, ndc.y, 1.0));
            break;
        case 5:
            worldPosKm = normalize(float3(-ndc.x, ndc.y, -1.0));
            break;
        default:
            worldPosKm = normalize(float3(1.0, 0.0, 0.0));
            break;
    }

   
    // カメラ位置（原点中心）と視線方向のドット積を一度だけ計算
    float3 oc = cameraPosition;
    float b = dot(oc, worldPosKm);
    float posSq = dot(oc, oc); 

    // --- 3. 大気圏との判定 ---
    float c_atm = posSq - (atmosphereRadius * atmosphereRadius);
    float det_atm = b * b - c_atm;
    
    // c_atm < 0 ならばカメラは大気圏内。
    bool cameraInAtmosphere = (c_atm < 0.0);

    if (det_atm < 0.0)
    {
        g_SkyCubemap[dispatchID] = float4(0, 0, 0, 1.0);
        return;
    }
    float sqrt_det_atm = sqrt(det_atm);
    float2 intersection = float2(-b - sqrt_det_atm, -b + sqrt_det_atm);

    // --- 4. 地面との判定 ---
    float c_grd = posSq - (planetRadius * planetRadius);
    float det_grd = b * b - c_grd;
    
    float2 groundIntersection = float2(-1.0, -1.0);
    float tGround = -1.0;
    bool rayHitsGround = false;
    //if (det_grd >= 0.0)
    //{
    //    float sqrt_det_grd = sqrt(det_grd);
    //    groundIntersection = float2(-b - sqrt_det_grd, -b + sqrt_det_grd);
    //    // 地面の解が正であればヒット（視線の先にある）
    //    rayHitsGround = (groundIntersection.x > 0.0);
    //}
    if (det_grd >= 0.0)
    {
        float sqrt_det_grd = sqrt(det_grd);
        float t0 = -b - sqrt_det_grd;
        float t1 = -b + sqrt_det_grd;

    // 前方にある解を選ぶ（内側にいると t0<0, t1>0 がよく起きる）
        if (t0 > 0.0)
            tGround = t0;
        else if (t1 > 0.0)
            tGround = t1;

        rayHitsGround = (tGround > 0.0);
    }
    // --- 5. 積分区間 (tStart, tEnd) の決定 ---
    float tStart, tEnd;
    if (cameraInAtmosphere)
    {
        tStart = 0.0;
        tEnd = rayHitsGround ? tGround : intersection.y;
    }
    else
    {
        // 大気外の場合は、大気に入り込む点(x)から開始
        tStart = intersection.x;
        tEnd = rayHitsGround ? tGround : intersection.y;
    }

    if (tEnd <= 0.0)
    {
        g_SkyCubemap[dispatchID] = float4(0, 0, 0, 1.0);
        return;
    }

    // --- 6. 散乱計算ループ ---
    float rayLength = tEnd - tStart;
    float3 accumulatedRayleigh = 0;
    float3 accumulatedMie = 0;
    float3 viewOpticalDepth = 0;
    float prevT = tStart;

    for (int i = 0; i < NUM_SAMPLES; ++i)
    {
        float t_norm = (float(i) + 1.0) / (float) NUM_SAMPLES;
        float t_non_linear = pow(t_norm, 2.0);
        float currentT = tStart + rayLength * t_non_linear;
        float variableStepSize = currentT - prevT;
        float sampleT = prevT + variableStepSize * 0.5;
        float3 currentPos = cameraPosition + worldPosKm * sampleT;
        
        // サンプル点の惑星表面からの高さ
        float currentPosLen = length(currentPos);
        float height = currentPosLen - planetRadius;

        if (height <= 0.0)
        {
            prevT = currentT;
            continue;
        }
            
        float densityRayleigh = exp(-height / rayleighScaleHeight);
        float densityMie = exp(-height / mieScaleHeight);

        viewOpticalDepth += densityRayleigh * variableStepSize * rayleighScatteringCoefficient;
        viewOpticalDepth += densityMie * variableStepSize * mieScatteringCoefficient;

        // --- 太陽方向の遮蔽・交差判定  ---
        float3 oc_light = currentPos;
        float b_light = dot(oc_light, sunDirection);
        float posSq_light = currentPosLen * currentPosLen; 

        // 太陽方向の大気脱出点
        float c_atm_light = posSq_light - (atmosphereRadius * atmosphereRadius);
        float det_atm_light = b_light * b_light - c_atm_light;
        float lightTmax = (det_atm_light >= 0.0) ? (-b_light + sqrt(det_atm_light)) : 0.0;

        // 太陽方向の地面遮蔽判定
        float c_grd_light = posSq_light - (planetRadius * planetRadius);
        float det_grd_light = b_light * b_light - c_grd_light;
        bool lightOccludedByPlanet = false;
        if (det_grd_light >= 0.0)
        {
            float t_grd = -b_light - sqrt(det_grd_light);
            // 地面へのヒットが前方にあり、大気脱出より手前なら光が遮られている
            if (t_grd > 0.0 && (lightTmax <= 0.0 || t_grd < lightTmax))
            {
                lightOccludedByPlanet = true;
            }
        }

        float3 lightOpticalDepth = 0;
        if (lightTmax > 0.0)
        {
            float lightStepSize = lightTmax / (float) NUM_LIGHT_SAMPLES;
            for (int j = 0; j < NUM_LIGHT_SAMPLES; ++j)
            {
                float3 lightPos = currentPos + sunDirection * lightStepSize * (float(j) + 0.5);
                float lightHeight = length(lightPos) - planetRadius;
                if (lightHeight > 0)
                {
                    lightOpticalDepth += exp(-lightHeight / rayleighScaleHeight) * lightStepSize * rayleighScatteringCoefficient;
                    lightOpticalDepth += exp(-lightHeight / mieScaleHeight) * lightStepSize * mieScatteringCoefficient;
                }
            }
        }
        
        float3 transmittance = lightOccludedByPlanet ? float3(0, 0, 0) : exp(-lightOpticalDepth);
        float mu = dot(worldPosKm, sunDirection);
        float rayleighPhase = (3.0 / (16.0 * PI)) * (1.0 + mu * mu);
        float miePhase = (1.0 / (4.0 * PI)) * (1.0 - mieEccentricity * mieEccentricity)
                       / pow(1.0 + mieEccentricity * mieEccentricity - 2.0 * mieEccentricity * mu, 1.5);
        float3 attenuation = exp(-viewOpticalDepth);
        
        accumulatedRayleigh += densityRayleigh * variableStepSize * rayleighPhase * transmittance * attenuation;
        accumulatedMie += densityMie * variableStepSize * miePhase * transmittance * attenuation;
        
        prevT = currentT;
    }

    // --- 7. 最終色の合成 ---
    float3 finalColor = sunIntensity * (accumulatedRayleigh * rayleighScatteringCoefficient
                                      + accumulatedMie * mieScatteringCoefficient);
    if (rayHitsGround)
    {
        float3 groundPos = cameraPosition + worldPosKm * tEnd;
        float3 groundNormal = normalize(groundPos);
        float3 groundAlbedo = float3(0.15, 0.20, 0.12);
        float NdotL = saturate(dot(groundNormal, sunDirection));
        float3 groundRadiance = (groundAlbedo / PI) * (sunIntensity * NdotL);
        float3 T_view = exp(-viewOpticalDepth);
        finalColor += groundRadiance * T_view;
    }

    finalColor += nightIntensity;
    finalColor = finalColor / (finalColor + 1.0); // 簡易トーンマップ
    finalColor = pow(finalColor, 1.0 / 2.2); // ガンマ補正

    g_SkyCubemap[dispatchID] = float4(finalColor, 1.0);
}