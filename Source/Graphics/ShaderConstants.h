#pragma once
#include <DirectXMath.h>

// シーン定数
struct SceneConstants
{
    DirectX::XMFLOAT4X4		view_projection;
    DirectX::XMFLOAT4   camera_position;
    DirectX::XMFLOAT4X4 inv_view_projection;
};


struct AtmosphereConstants
{
    DirectX::XMFLOAT3 sunDirection;
    float  sunIntensity;

    DirectX::XMFLOAT3 cameraPosition;
    float  nightIntensity;

    float planetRadius;
    float atmosphereRadius;
    float rayleighScaleHeight;
    float mieScaleHeight;

    DirectX::XMFLOAT3 rayleighScatteringCoefficient;
    float mieScatteringCoefficient;

    float mieEccentricity;
    DirectX::XMFLOAT3 _padding2; // パディング

    // --- 月関連 ---
    DirectX::XMFLOAT3 moonDirection;
    float moonIntensity;
    DirectX::XMFLOAT3 moonColor;
    float moonRadius;
};

// カスケード数
static constexpr int CASCADE_COUNT = 4;
// カスケードシャドウマップ用定数バッファ
struct CascadeConstants
{
    DirectX::XMFLOAT4X4 cascade_light_view_projection[CASCADE_COUNT];
    DirectX::XMFLOAT4   cascade_shadow_bias;
    float               cascade_shadow_attenuation;
    BOOL                display_cascade_area;
    float               cascade_shadow_dummy;
    float               padding;
};
