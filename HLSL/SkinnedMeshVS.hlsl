// SkinnedMeshVS.hlsl - 物理ベースレンダリングとスキニングの統合版

#include "SkinnedMesh.hlsli"

VS_OUT main(VS_IN vin)
{
    vin.normal.w = 0;
    vin.tangent.w = 0; // タンジェントのwコンポーネントをクリア

    float4 blended_position = { 0, 0, 0, 1 };
    float4 blended_normal = { 0, 0, 0, 0 };
    float4 blended_tangent = { 0, 0, 0, 0 }; // タンジェント用のブレンド値
    
    float4 normalized_weights = normalize(vin.bone_weights);
    for (int bone_index = 0; bone_index < 4; ++bone_index)
    {
        blended_position += vin.bone_weights[bone_index]
            * mul(vin.position, bone_transforms[vin.bone_indices[bone_index]]);
        blended_normal += vin.bone_weights[bone_index]
            * mul(vin.normal, bone_transforms[vin.bone_indices[bone_index]]);
        blended_tangent += vin.bone_weights[bone_index] // タンジェントにもスキニングを適用
            * mul(vin.tangent, bone_transforms[vin.bone_indices[bone_index]]);
    }
    vin.position = float4(blended_position.xyz, 1.0f);
    vin.normal = float4(blended_normal.xyz, 0.0f);
    vin.tangent = float4(blended_tangent.xyz, 0.0f); // スキニングしたタンジェントを設定

    VS_OUT vout;
    vout.position = mul(vin.position, mul(world, view_projection));
    vout.world_position = mul(vin.position, world); // ワールド空間での位置
    vin.normal.w = 0;
    vout.world_normal = normalize(mul(vin.normal, world));
    vout.world_tangent = normalize(mul(vin.tangent, world)); // ワールド空間でのタンジェント
    vout.texcoord = vin.texcoord;
    vout.color.rgb = material_color.rgb;
    vout.color.a = material_color.a;
    
    return vout;
}
