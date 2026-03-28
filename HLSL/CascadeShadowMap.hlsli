#ifndef CASCADE_SHADOW_MAP_FUNCTIONS_HLSLI
#define CASCADE_SHADOW_MAP_FUNCTIONS_HLSLI

//カスケードシャドウマップ用定数バッファ
static const int ShadowBufferSize = 4;
cbuffer CASCADE_SHADOWMAP_CONSTANT_BUFFER : register(b5)
{
    row_major float4x4 cascade_light_view_projection[ShadowBufferSize];
    float4 cascade_shadow_bias;
    float cascade_shadow_attenuation;
    bool display_cascade_area;
    float cascade_shadow_dummy;
    float padding;
};
#endif // CASCADE_SHADOW_MAP_FUNCTIONS_HLSLI