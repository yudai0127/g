#include "gltf_model.hlsli"


VS_OUT main(VS_IN vin)
{
    float sigma = vin.tangent.w;

	// UNIT.37
    if (skin > -1)
    {
        row_major float4x4 skin_matrix =
            vin.weights[0].x * joint_matrices[vin.joints[0].x] +
            vin.weights[0].y * joint_matrices[vin.joints[0].y] +
            vin.weights[0].z * joint_matrices[vin.joints[0].z] +
            vin.weights[0].w * joint_matrices[vin.joints[0].w] +
            vin.weights[1].x * joint_matrices[vin.joints[1].x] +
            vin.weights[1].y * joint_matrices[vin.joints[1].y] +
            vin.weights[1].z * joint_matrices[vin.joints[1].z] +
            vin.weights[1].w * joint_matrices[vin.joints[1].w];
            
        vin.position = mul(float4(vin.position.xyz, 1), skin_matrix);
        vin.normal = normalize(mul(float4(vin.normal.xyz, 0), skin_matrix));
        vin.tangent = normalize(mul(float4(vin.tangent.xyz, 0), skin_matrix));
    }
    
    

    VS_OUT vout;

    vin.position.w = 1;
    vout.position = mul(vin.position, mul(world, view_projection));
    

    //vout.w_position = mul(vin.position, world);
    vout.w_position = mul(float4(vin.position.xyz, 1.0f), world);


    vin.normal.w = 0;
    vout.w_normal = normalize(mul(vin.normal, world));

	//float sigma = vin.tangent.w;
    vin.tangent.w = 0;
    vout.w_tangent = normalize(mul(vin.tangent, world));
    vout.w_tangent.w = sigma;

    vout.texcoord = vin.texcoord;
    
    
     [unroll]
    for (int i = 0; i < ShadowBufferSize; i++)
    {
        float4 wvpPos = mul(vout.w_position, cascade_light_view_projection[i]);
        
        vout.cascade_shadow_texcoord[i] = wvpPos;
    }
    
    return vout;
}