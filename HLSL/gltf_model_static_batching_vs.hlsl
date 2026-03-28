#include "gltf_model.hlsli"

VS_OUT main(BATCH_VS_IN vin)
{
    VS_OUT vout;

    vin.position.w = 1;
    vout.position = mul(vin.position, mul(world, view_projection));
    vout.w_position = mul(vin.position, world);

    vin.normal.w = 0;
    vout.w_normal = normalize(mul(vin.normal, world));

    float sigma = vin.tangent.w;
    vin.tangent.w = 0;
    vout.w_tangent = normalize(mul(vin.tangent, world));
    vout.w_tangent.w = sigma;

    vout.texcoord = vin.texcoord;

    
    
    // カスケードシャドウマップ用のテクスチャ座標を計算
    [unroll]
    for (int i = 0; i < ShadowBufferSize; i++)
    {
        float4 light_space_pos = mul(vout.w_position, cascade_light_view_projection[i]);
        light_space_pos /= light_space_pos.w;
        
        // NDC座標からUV座標に変換
        light_space_pos.y = -light_space_pos.y;
        light_space_pos.xy = 0.5f * light_space_pos.xy + 0.5f;
        vout.cascade_shadow_texcoord[i] = light_space_pos;
    }

    return vout;
}