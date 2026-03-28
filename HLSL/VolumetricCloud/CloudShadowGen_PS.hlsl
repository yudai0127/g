#include "VolumetricCloud.hlsli" 

float4 main(VS_OUT pin) : SV_TARGET
{
    const float WORLD_RANGE = 20000.0f;
    
    float2 worldXZ = (pin.texcoord - 0.5f) * WORLD_RANGE + camera_position.xz;

    float earthRadiusWithCloud = cloud_altitudes_min_max.y;
    float distSq = dot(worldXZ, worldXZ);
    float radiusSq = earthRadiusWithCloud * earthRadiusWithCloud;
    if (distSq > radiusSq)
    {
        return float4(1, 0, 0, 1);
    }

    float sphereTopY = sqrt(radiusSq - distSq);

    // 太陽方向へレイを飛ばし、角度に応じてステップ長を補正
    float3 lightDir = normalize(sunDirection.xyz);
    float dirYAbs = max(0.05f, abs(lightDir.y)); // 地平線付近の暴れを抑制
    float3 rayPos = float3(worldXZ.x, sphereTopY, worldXZ.y);
    float3 rayDir = lightDir; // 太陽光と同じ方向

    float totalDensity = 0.0f;
    const int STEPS = 16;
    float verticalThickness = (cloud_altitudes_min_max.y - cloud_altitudes_min_max.x);
    float stepSize = (verticalThickness / float(STEPS)) / dirYAbs;

    const float MIP_LEVEL = 3.0f;

    for (int i = 0; i < STEPS; ++i)
    {
        if (length(rayPos) < cloud_altitudes_min_max.x)
        {
            break;
        }

        float3 weather = sample_weather_data(rayPos.xz);
        float density = sample_cloud_density(rayPos, weather, MIP_LEVEL, true);

        if (density > 0.0f)
        {
            totalDensity += density * stepSize;
        }
        rayPos += rayDir * stepSize;
    }

    float transmittance = exp(-totalDensity * density_scale * 2.0f);
    
    return float4(transmittance, 0, 0, 1);
}