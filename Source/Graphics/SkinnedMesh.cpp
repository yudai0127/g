#include "SkinnedMesh.h"
#include "misc.h"

#include <memory>
#include <sstream>
#include <functional>
#include <filesystem>
#include <iostream>
#include <fstream>

#include "Shader.h"
#include "Texture.h"
#include "Graphics/Debug/ImGuiRenderer.h"

using namespace DirectX;

inline XMFLOAT4X4 to_xmfloat4x4(const FbxAMatrix& fbxamatrix)
{
    XMFLOAT4X4 xmfloat4x4;
    for (int row = 0; row < 4; row++)
    {
        for (int column = 0; column < 4; column++)
        {
            xmfloat4x4.m[row][column] = static_cast<float>(fbxamatrix[row][column]);
        }
    }
    return xmfloat4x4;
}

inline XMFLOAT3 to_xmfloat3(const FbxDouble3& fbxdouble3)
{
    XMFLOAT3 xmfloat3;
    xmfloat3.x = static_cast<float>(fbxdouble3[0]);
    xmfloat3.y = static_cast<float>(fbxdouble3[1]);
    xmfloat3.z = static_cast<float>(fbxdouble3[2]);
    return xmfloat3;
}

inline XMFLOAT4 to_xmfloat4(const FbxDouble4& fbxdouble4)
{
    XMFLOAT4 xmfloat4;
    xmfloat4.x = static_cast<float>(fbxdouble4[0]);
    xmfloat4.y = static_cast<float>(fbxdouble4[1]);
    xmfloat4.z = static_cast<float>(fbxdouble4[2]);
    xmfloat4.w = static_cast<float>(fbxdouble4[3]);
    return xmfloat4;
}

FbxNode* find_by_unique_id(FbxScene* fbx_scene, uint64_t unique_id)
{
    FbxNode* found_node = nullptr;
    std::function<void(FbxNode*)> traverse{ [&](FbxNode* fbx_node) {
        if (unique_id == fbx_node->GetUniqueID())
        {
            found_node = fbx_node;
            return;
        }
        for (int child_index = 0; child_index < fbx_node->GetChildCount(); ++child_index)
        {
            traverse(fbx_node->GetChild(child_index));
        }
    } };
    traverse(fbx_scene->GetRootNode());

    return found_node;
}

// 頂点データが影響を受けるボーンの番号と影響度
struct bone_influence
{
    uint32_t bone_index;
    float bone_weight;
};
using bone_influences_per_control_point = std::vector<bone_influence>;

void fetch_bone_influences(const FbxMesh* fbx_mesh,
    std::vector<bone_influences_per_control_point>& bone_influences)
{
    const int control_points_count{ fbx_mesh->GetControlPointsCount() };
    bone_influences.resize(control_points_count);

    const int skin_count{ fbx_mesh->GetDeformerCount(FbxDeformer::eSkin) };
    for (int skin_index = 0; skin_index < skin_count; ++skin_index)
    {
        // スキン情報を抽出
        const FbxSkin* fbx_skin
        { static_cast<FbxSkin*>(fbx_mesh->GetDeformer(skin_index, FbxDeformer::eSkin)) };

        // クラスター情報（ボーン情報）を抽出
        const int cluster_count{ fbx_skin->GetClusterCount() };
        for (int cluster_index = 0; cluster_index < cluster_count; ++cluster_index)
        {
            const FbxCluster* fbx_cluster{ fbx_skin->GetCluster(cluster_index) };

            // ボーンが影響を与えるコントロールポイントのインデックスの数
            const int control_point_indices_count{ fbx_cluster->GetControlPointIndicesCount() };
            for (int control_point_indices_index = 0; control_point_indices_index < control_point_indices_count; ++control_point_indices_index)
            {
                // ボーンが影響を与えているコントロールポイントのインデックス番号を抽出
                int control_point_index{ fbx_cluster->GetControlPointIndices()[control_point_indices_index] };
                // ボーンがそのコントロールポイントに影響を与える影響度
                double control_point_weight
                { fbx_cluster->GetControlPointWeights()[control_point_indices_index] };

                bone_influence& bone_influence{ bone_influences.at(control_point_index).emplace_back() };
                bone_influence.bone_index = static_cast<uint32_t>(cluster_index);
                bone_influence.bone_weight = static_cast<float>(control_point_weight);
            }

        }

    }
}

SkinnedMesh::SkinnedMesh(ID3D11Device* device, const char* fbx_filename, bool triangulate, float sampling_rate)
{
    std::filesystem::path cereal_filename(fbx_filename);
    cereal_filename.replace_extension("cereal");
    if (std::filesystem::exists(cereal_filename.c_str()))
    {
        std::ifstream ifs(cereal_filename.c_str(), std::ios::binary);
        cereal::BinaryInputArchive deserialization(ifs);
        deserialization(scene_view, meshes, materials, animation_clips);
    }
    else
    {
        fetch_scene(fbx_filename, triangulate, sampling_rate);
       
        std::ofstream ofs(cereal_filename.c_str(), std::ios::binary);
        cereal::BinaryOutputArchive serialization(ofs);
        serialization(scene_view, meshes, materials, animation_clips);
    }
    createComObjects(device, fbx_filename);
}



SkinnedMesh::SkinnedMesh(ID3D11Device* device, const char* fbx_filename, std::vector<std::string>& animation_filenames, bool triangulate, float sampling_rate)
{
    std::filesystem::path cereal_filename(fbx_filename);
    cereal_filename.replace_extension("cereal");
    if (std::filesystem::exists(cereal_filename.c_str()))
    {
        std::ifstream ifs(cereal_filename.c_str(), std::ios::binary);
        cereal::BinaryInputArchive deserialization(ifs);
        deserialization(scene_view, meshes, materials, animation_clips);
    }
    else
    {
        fetch_scene(fbx_filename, triangulate, sampling_rate);

        for (const std::string animation_filename : animation_filenames)
        {
            append_animations(animation_filename.c_str(), sampling_rate);
        }

        std::ofstream ofs(cereal_filename.c_str(), std::ios::binary);
        cereal::BinaryOutputArchive serialization(ofs);
        serialization(scene_view, meshes, materials, animation_clips);
    }
    
    createComObjects(device, fbx_filename);
}

// オブジェクト生成
void SkinnedMesh::createComObjects(ID3D11Device* device, const char* fbx_filename)
{
	for (mesh& mesh : meshes)
	{
		HRESULT hr{ S_OK };
		D3D11_BUFFER_DESC buffer_desc{};
		D3D11_SUBRESOURCE_DATA subresource_data{};
		buffer_desc.ByteWidth = static_cast<UINT>(sizeof(vertex) * mesh.vertices.size());
		buffer_desc.Usage = D3D11_USAGE_DEFAULT;
		buffer_desc.BindFlags = D3D11_BIND_VERTEX_BUFFER;
		buffer_desc.CPUAccessFlags = 0;
		buffer_desc.MiscFlags = 0;
		buffer_desc.StructureByteStride = 0;
		subresource_data.pSysMem = mesh.vertices.data();
		subresource_data.SysMemPitch = 0;
		subresource_data.SysMemSlicePitch = 0;
		hr = device->CreateBuffer(&buffer_desc, &subresource_data,
			mesh.vertex_buffer.ReleaseAndGetAddressOf());
		_ASSERT_EXPR(SUCCEEDED(hr), hrTrace(hr));

		buffer_desc.ByteWidth = static_cast<UINT>(sizeof(uint32_t) * mesh.indices.size());
		buffer_desc.Usage = D3D11_USAGE_DEFAULT;
		buffer_desc.BindFlags = D3D11_BIND_INDEX_BUFFER;
		subresource_data.pSysMem = mesh.indices.data();
		hr = device->CreateBuffer(&buffer_desc, &subresource_data,
			mesh.index_buffer.ReleaseAndGetAddressOf());
		_ASSERT_EXPR(SUCCEEDED(hr), hrTrace(hr));

#if 0
		mesh.vertices.clear();
		mesh.indices.clear();
#endif
	}

	HRESULT hr = S_OK;
	D3D11_INPUT_ELEMENT_DESC input_element_desc[]
	{
		{"POSITION", 0, DXGI_FORMAT_R32G32B32_FLOAT, 0, D3D11_APPEND_ALIGNED_ELEMENT},
		{"NORMAL", 0, DXGI_FORMAT_R32G32B32_FLOAT, 0, D3D11_APPEND_ALIGNED_ELEMENT},
		{"TANGENT", 0, DXGI_FORMAT_R32G32B32A32_FLOAT, 0, D3D11_APPEND_ALIGNED_ELEMENT},
		{"TEXCOORD", 0, DXGI_FORMAT_R32G32_FLOAT, 0, D3D11_APPEND_ALIGNED_ELEMENT},
		{"WEIGHTS", 0, DXGI_FORMAT_R32G32B32A32_FLOAT, 0, D3D11_APPEND_ALIGNED_ELEMENT},
		{"BONES", 0, DXGI_FORMAT_R32G32B32A32_UINT, 0, D3D11_APPEND_ALIGNED_ELEMENT}
	};

	ShaderManager::instance()->createVsFromCso(device, ".\\Shader\\SkinnedMeshVS.cso", vertex_shader.ReleaseAndGetAddressOf(), input_layout.ReleaseAndGetAddressOf(), input_element_desc, ARRAYSIZE(input_element_desc));
	ShaderManager::instance()->createPsFromCso(device, ".\\Shader\\SkinnedMeshPS.cso", pixel_shader.ReleaseAndGetAddressOf());

    // CASCADED_SHADOW_MAPS
    ShaderManager::instance()->createVsFromCso(device, ".\\Shader\\skinned_mesh_csm_vs.cso", vertex_shader_csm.ReleaseAndGetAddressOf(), NULL, NULL, 0);
    ShaderManager::instance()->createGsFromCso(device, ".\\Shader\\skinned_mesh_csm_gs.cso", geometry_shader_csm.ReleaseAndGetAddressOf());

	D3D11_BUFFER_DESC buffer_desc{};
	buffer_desc.ByteWidth = sizeof(constants);
	buffer_desc.Usage = D3D11_USAGE_DEFAULT;
	buffer_desc.BindFlags = D3D11_BIND_CONSTANT_BUFFER;
	hr = device->CreateBuffer(&buffer_desc, nullptr, constant_buffer.ReleaseAndGetAddressOf());
	_ASSERT_EXPR(SUCCEEDED(hr), hrTrace(hr));

    // マテリアル用StructuredBufferの作成
    if (!materials.empty())
    {
        std::vector<material_constants> material_data;
        material_data.reserve(materials.size());

        // 各マテリアルについてデータを設定
        for (const auto& material_pair : materials)
        {
            material_constants mat_const{};

            // 基本情報を設定
            mat_const.emissive_factor = DirectX::XMFLOAT3(0, 0, 0);
            mat_const.alpha_mode = 0; // OPAQUE
            mat_const.alpha_cutoff = 0.5f;
            mat_const.double_sided = 1; // true

            // PBR設定
            mat_const.pbr_metallic_roughness.basecolor_factor = DirectX::XMFLOAT4(1, 1, 1, 1);
            mat_const.pbr_metallic_roughness.basecolor_texture.index = 0; // ベースカラーテクスチャ
            mat_const.pbr_metallic_roughness.basecolor_texture.texcoord = 0;

            // 自己発光設定
            mat_const.emissive_texture.index = 1; // 発光テクスチャ
            mat_const.emissive_texture.texcoord = 0;

            // 法線マップ設定
            mat_const.normal_texture.index = 2; // 法線マップ
            mat_const.normal_texture.texcoord = 0;
            mat_const.normal_texture.scale = 1.0f;

            // メタリック・ラフネス
            mat_const.pbr_metallic_roughness.metallic_factor = material_pair.second.metalness;
            mat_const.pbr_metallic_roughness.roughness_factor = material_pair.second.roughness;
            mat_const.pbr_metallic_roughness.metallic_roughness_texture.index = 3; // メタルラフネステクスチャ
            mat_const.pbr_metallic_roughness.metallic_roughness_texture.texcoord = 0;

          
            // オクルージョン設定
            mat_const.occlusion_texture.index = 4; // オクルージョン
            mat_const.occlusion_texture.texcoord = 0;
            mat_const.occlusion_texture.strength = 1.0f;

            



            material_data.push_back(mat_const);
        }

        D3D11_BUFFER_DESC desc{};
        desc.ByteWidth = static_cast<UINT>(sizeof(material_constants) * material_data.size());
        desc.Usage = D3D11_USAGE_DEFAULT;
        desc.BindFlags = D3D11_BIND_SHADER_RESOURCE;
        desc.MiscFlags = D3D11_RESOURCE_MISC_BUFFER_STRUCTURED;
        desc.StructureByteStride = sizeof(material_constants);

        D3D11_SUBRESOURCE_DATA init_data{};
        init_data.pSysMem = material_data.data();

        hr = device->CreateBuffer(&desc, &init_data, material_structured_buffer.ReleaseAndGetAddressOf());
        _ASSERT_EXPR(SUCCEEDED(hr), hrTrace(hr));

        D3D11_SHADER_RESOURCE_VIEW_DESC srv_desc{};
        srv_desc.Format = DXGI_FORMAT_UNKNOWN;
        srv_desc.ViewDimension = D3D11_SRV_DIMENSION_BUFFER;
        srv_desc.Buffer.FirstElement = 0;
        srv_desc.Buffer.NumElements = static_cast<UINT>(material_data.size());

        hr = device->CreateShaderResourceView(material_structured_buffer.Get(), &srv_desc, material_srv.ReleaseAndGetAddressOf());
        _ASSERT_EXPR(SUCCEEDED(hr), hrTrace(hr));
    }

	for (std::unordered_map<uint64_t, material>::iterator iterator = materials.begin(); iterator != materials.end(); ++iterator)
	{
		for (size_t texture_index = 0; texture_index < 5; ++texture_index)
		{
			if (iterator->second.texture_filenames[texture_index].size() > 0)
			{
				std::filesystem::path path(fbx_filename);
				path.replace_filename(iterator->second.texture_filenames[texture_index]);
				D3D11_TEXTURE2D_DESC texture2d_desc;
				TextureManager::instance()->loadTextureFromFile(device, path.c_str(), iterator->second.shader_resource_views[texture_index].GetAddressOf(), &texture2d_desc);
               
            }
			else
			{
				TextureManager::instance()->makeDummyTexture(device, iterator->second.shader_resource_views[texture_index].GetAddressOf(), 0xFFFFFFFF, 16);
			}
		}
	}
}



void SkinnedMesh::render(ID3D11DeviceContext* immediate_context,
    const XMFLOAT4X4& world, const XMFLOAT4& material_color,
    const animation::keyframe* keyframe)
{

    for (const mesh& mesh : meshes)
    {
        uint32_t stride{ sizeof(vertex) };
        uint32_t offset{ 0 };
        immediate_context->IASetVertexBuffers(0, 1, mesh.vertex_buffer.GetAddressOf(), &stride, &offset);
        immediate_context->IASetIndexBuffer(mesh.index_buffer.Get(), DXGI_FORMAT_R32_UINT, 0);
        immediate_context->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
        immediate_context->IASetInputLayout(input_layout.Get());

        immediate_context->VSSetShader(vertex_shader.Get(), nullptr, 0);
        immediate_context->PSSetShader(pixel_shader.Get(), nullptr, 0);

        constants data;
        if (keyframe && keyframe->nodes.size() > 0)
        {
            const animation::keyframe::node& mesh_node{ keyframe->nodes.at(mesh.node_index) };
            XMStoreFloat4x4(&data.world, XMLoadFloat4x4(&mesh_node.global_transform) * XMLoadFloat4x4(&world));

            const size_t bone_count{ mesh.bind_pose.bones.size() };
            _ASSERT_EXPR(bone_count < MAX_BONES, L"The value of the 'bone_count' has exceeded MAX_BONES.");

            for (int bone_index = 0; bone_index < bone_count; ++bone_index)
            {
                const skeleton::bone& bone{ mesh.bind_pose.bones.at(bone_index) };
                const animation::keyframe::node& bone_node{ keyframe->nodes.at(bone.node_index) };
                XMStoreFloat4x4(&data.bone_transforms[bone_index],
                    XMLoadFloat4x4(&bone.offset_transform) *
                    XMLoadFloat4x4(&bone_node.global_transform) *
                    XMMatrixInverse(nullptr, XMLoadFloat4x4(&mesh.default_global_transform))
                );
            }
        }
        else
        {
            XMStoreFloat4x4(&data.world,
                XMLoadFloat4x4(&mesh.default_global_transform) * XMLoadFloat4x4(&world));
            for (size_t bone_index = 0; bone_index < MAX_BONES; ++bone_index)
            {
                data.bone_transforms[bone_index] = { 1,0,0,0,0,1,0,0,0,0,1,0,0,0,0,1 };
            }
        }

        for (const mesh::subset& subset : mesh.subsets)
        {
            const material& material{ materials.at(subset.material_unique_id) };

            XMStoreFloat4(&data.material_color, XMLoadFloat4(&material_color) * XMLoadFloat4(&material.Kd));
            data.ka = material.Ka;
            data.kd = material.Kd;
            data.ks = material.Ks;
            // PBRパラメータの設定
            data.metalness = material.metalness;
            data.roughness = material.roughness;

            /*data.clearcoat_strength = material.clearcoat_strength;
            data.clearcoat_roughness = material.clearcoat_roughness;*/

            data.material = static_cast<int>(subset.material_unique_id); // ここでセット


            immediate_context->UpdateSubresource(constant_buffer.Get(), 0, 0, &data, 0, 0);
            immediate_context->VSSetConstantBuffers(0, 1, constant_buffer.GetAddressOf());
            immediate_context->PSSetConstantBuffers(0, 1, constant_buffer.GetAddressOf());

            
            // material_textures配列をt2に設定
            ID3D11ShaderResourceView* material_textures[5] = { nullptr };
            material_textures[0] = material.shader_resource_views[0].Get(); // ベースカラーテクスチャ
            material_textures[1] = material.shader_resource_views[1].Get(); // エミッシブ
            material_textures[2] = material.shader_resource_views[2].Get(); // ノーマルマップ
            material_textures[3] = material.shader_resource_views[3].Get(); // メタリックラフネス
            material_textures[4] = material.shader_resource_views[4].Get(); // オクルージョン

            //immediate_context->PSSetShaderResources(0, 1, material.shader_resource_views[0].GetAddressOf());
            immediate_context->PSSetShaderResources(2, 5, material_textures);


            // materialsをt11に設定（StructuredBuffer<material_constants>）
            if (material_srv) {
                immediate_context->PSSetShaderResources(11, 1, material_srv.GetAddressOf());
            }

            immediate_context->DrawIndexed(subset.index_count, subset.start_index_location, 0);
        }
    }
}





/// <summary>
/// FbxManager を起動して、fetch_animations を呼び出し、
/// animation_clips に抽出したアニメーションデータを取り付ける関数。
/// </summary>
/// <param name="animation_filename">アニメーションデータが含まれるFBXファイルの名前。</param>
/// <param name="sampling_rate">アニメーションデータのサンプリングレート。
/// 0の場合、デフォルトのフレームレートでサンプリングされる。</param>
/// <returns>アニメーションの追加が成功したかどうかを示すブール値。</returns>
bool SkinnedMesh::append_animations(const char* animation_filename, float sampling_rate)
{
    // FbxManager のインスタンスを作成
    FbxManager* fbx_manager{ FbxManager::Create() };
    // FbxScene のインスタンスを作成
    FbxScene* fbx_scene{ FbxScene::Create(fbx_manager, "") };

    // FbxImporter のインスタンスを作成
    FbxImporter* fbx_importer{ FbxImporter::Create(fbx_manager, "") };
    bool import_status{ false };
    // アニメーションファイルを初期化
    import_status = fbx_importer->Initialize(animation_filename);
    _ASSERT_EXPR_A(import_status, fbx_importer->GetStatus().GetErrorString());
    // アニメーションファイルをインポート
    import_status = fbx_importer->Import(fbx_scene);
    _ASSERT_EXPR_A(import_status, fbx_importer->GetStatus().GetErrorString());

    // アニメーションデータを抽出して animation_clips に追加
    fetch_animations(fbx_scene, animation_clips, sampling_rate);

    // FbxManager を破棄
    fbx_manager->Destroy();

    return true;
}


void SkinnedMesh::blend_animations(
    const animation::keyframe* keyframes[2],
    float factor,
    animation::keyframe& keyframe)
{
    size_t node_count{ keyframes[0]->nodes.size() };
    keyframe.nodes.resize(node_count);
    for (size_t node_index = 0; node_index < node_count; ++node_index)
    {
        XMVECTOR S[2]{
            XMLoadFloat3(&keyframes[0]->nodes.at(node_index).scaling),
            XMLoadFloat3(&keyframes[1]->nodes.at(node_index).scaling)
        };
        XMStoreFloat3(&keyframe.nodes.at(node_index).scaling, XMVectorLerp(S[0], S[1], factor));

        XMVECTOR R[2]{
            XMLoadFloat4(&keyframes[0]->nodes.at(node_index).rotation),
            XMLoadFloat4(&keyframes[1]->nodes.at(node_index).rotation)
        };
        XMStoreFloat4(&keyframe.nodes.at(node_index).rotation, XMQuaternionSlerp(R[0], R[1], factor));

        XMVECTOR T[2]{
            XMLoadFloat3(&keyframes[0]->nodes.at(node_index).translation),
            XMLoadFloat3(&keyframes[1]->nodes.at(node_index).translation)
        };
        XMStoreFloat3(&keyframe.nodes.at(node_index).translation, XMVectorLerp(T[0], T[1], factor));
    }
}

/// <summary>
/// 指定された名前のボーンを検索する関数。
/// </summary>
/// <param name="name">検索するボーンの名前。</param>
/// <returns>見つかった場合はボーンへのポインタ、見つからなかった場合は nullptr。</returns>
skeleton::bone* SkinnedMesh::FindNode(const char* name)
{
    // 全てのメッシュを総当たりで調べる
    for (mesh& mesh : meshes)
    {
        // 各メッシュの全てのボーンを総当たりで名前を比較する
        for (skeleton::bone& bone : mesh.bind_pose.bones)
        {
            // ボーンの名前が一致した場合、そのボーンへのポインタを返す
            if (strcmp(bone.name.c_str(), name) == 0)
            {
                return &bone;
            }
        }
    }

    // 見つからなかった場合は nullptr を返す
    return nullptr;
}

void SkinnedMesh::cast_shadows(ID3D11DeviceContext* immediate_context, const DirectX::XMFLOAT4X4& world, const animation::keyframe* keyframe)
{
    immediate_context->VSSetShader(vertex_shader_csm.Get(), NULL, 0);
    immediate_context->GSSetShader(geometry_shader_csm.Get(), NULL, 0);
    immediate_context->PSSetShader(NULL, NULL, 0);

    for (mesh& mesh : meshes)
    {
        uint32_t stride{ sizeof(vertex) };
        uint32_t offset{ 0 };
        immediate_context->IASetVertexBuffers(0, 1, mesh.vertex_buffer.GetAddressOf(), &stride, &offset);
        immediate_context->IASetIndexBuffer(mesh.index_buffer.Get(), DXGI_FORMAT_R32_UINT, 0);
        immediate_context->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
        immediate_context->IASetInputLayout(input_layout.Get());

        constants data;

        // UNIT.29
        if (keyframe && keyframe->nodes.size() > 0)
        {
            const animation::keyframe::node& mesh_node{ keyframe->nodes.at(mesh.node_index) };
            XMStoreFloat4x4(&data.world, XMLoadFloat4x4(&mesh_node.global_transform) * XMLoadFloat4x4(&world));

            const size_t bone_count{ mesh.bind_pose.bones.size() };
            _ASSERT_EXPR(bone_count < MAX_BONES, L"The value of the 'bone_count' has exceeded MAX_BONES.");

            for (size_t bone_index = 0; bone_index < bone_count; ++bone_index)
            {
                const skeleton::bone& bone{ mesh.bind_pose.bones.at(bone_index) };
                const animation::keyframe::node& bone_node{ keyframe->nodes.at(bone.node_index) };
                XMStoreFloat4x4(&data.bone_transforms[bone_index],
                    XMLoadFloat4x4(&bone.offset_transform) *
                    XMLoadFloat4x4(&bone_node.global_transform) *
                    XMMatrixInverse(nullptr, XMLoadFloat4x4(&mesh.default_global_transform))
                );
            }
        }
        else
        {
            XMStoreFloat4x4(&data.world, XMLoadFloat4x4(&mesh.default_global_transform) * XMLoadFloat4x4(&world));

            // Bind dummy bone transforms
            for (size_t bone_index = 0; bone_index < MAX_BONES; ++bone_index)
            {
                data.bone_transforms[bone_index] = { 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1 };
            }
        }

        data.material_color = { 1, 1, 1, 1 };
        immediate_context->UpdateSubresource(constant_buffer.Get(), 0, 0, &data, 0, 0);
        immediate_context->VSSetConstantBuffers(0, 1, constant_buffer.GetAddressOf());

        for (const mesh::subset& subset : mesh.subsets)
        {
            immediate_context->DrawIndexedInstanced(subset.index_count, 4, subset.start_index_location, 0, 0);
        }
    }

    immediate_context->VSSetShader(NULL, NULL, 0);
    immediate_context->GSSetShader(NULL, NULL, 0);
    immediate_context->PSSetShader(NULL, NULL, 0);
}


/// <summary>
/// FbxNode のタイプがメッシュのものからメッシュ情報を抽出
/// </summary>
/// <param name="fbx_scene"></param>
/// <param name="meshes"></param>
void SkinnedMesh::fetch_meshes(FbxScene* fbx_scene, std::vector<mesh>& meshes)
{
    // シーンの中にあるノードの
    for (const scene::node& node : scene_view.nodes)
    {
        // メッシュ属性を持っているノードから
        if (node.attribute != FbxNodeAttribute::EType::eMesh)
        {
            continue;
        }

        // FbxScene から FbxNode を取得
        FbxNode* fbx_node{ fbx_scene->FindNodeByName(node.name.c_str()) };
        FbxMesh* fbx_mesh{ fbx_node->GetMesh() };

        mesh& mesh{ meshes.emplace_back() };
        mesh.unique_id = fbx_mesh->GetNode()->GetUniqueID();
        mesh.name = fbx_mesh->GetNode()->GetName();
        mesh.node_index = scene_view.indexof(mesh.unique_id);
        mesh.default_global_transform = to_xmfloat4x4(fbx_mesh->GetNode()->EvaluateGlobalTransform());

        std::vector<bone_influences_per_control_point> bone_influences;
        fetch_bone_influences(fbx_mesh, bone_influences);

        fetch_skeleton(fbx_mesh, mesh.bind_pose);

        // ここからサブセットの設定（つまり開始インデックスのみ計算）
        std::vector<mesh::subset>& subsets{ mesh.subsets };
        // マテリアルの数がサブセットの数になる
        const int material_count{ fbx_mesh->GetNode()->GetMaterialCount() };
        subsets.resize(material_count > 0 ? material_count : 1);
        // マテリアルの情報をサブセットに設定
        for (int material_index = 0; material_index < material_count; ++material_index)
        {
            const FbxSurfaceMaterial* fbx_material{ fbx_mesh->GetNode()->GetMaterial(material_index) };
            subsets.at(material_index).material_name = fbx_material->GetName();
            subsets.at(material_index).material_unique_id = fbx_material->GetUniqueID();
        }
        
        if (material_count > 0)
        {
            // そのマテリアルで利用されるポリゴン（インデックス）の数をカウント
            const int polygon_count{ fbx_mesh->GetPolygonCount() };
            for (int polygon_index = 0; polygon_index < polygon_count; ++polygon_index)
            {
                const int material_index
                { fbx_mesh->GetElementMaterial()->GetIndexArray().GetAt(polygon_index) };
                subsets.at(material_index).index_count += 3;
            }

            // ここでインデックスの開始番号が最終的に計算される
            uint32_t offset{ 0 };
            for (mesh::subset& subset : subsets)
            {
                subset.start_index_location = offset;
                offset += subset.index_count;
                subset.index_count = 0;
            }
        }

        const int polygon_count{ fbx_mesh->GetPolygonCount() };
        mesh.vertices.resize(polygon_count * 3LL);
        mesh.indices.resize(polygon_count * 3LL);

        FbxStringList uv_names;
        fbx_mesh->GetUVSetNames(uv_names);
        const FbxVector4* control_points{ fbx_mesh->GetControlPoints() };
        for (int polygon_index = 0; polygon_index < polygon_count; ++polygon_index)
        {
            const int material_index{ material_count > 0 ?
                fbx_mesh->GetElementMaterial()->GetIndexArray().GetAt(polygon_index) : 0 };

            mesh::subset& subset{ subsets.at(material_index) };
            const uint32_t offset{ subset.start_index_location + subset.index_count };

            for (int position_in_polygon = 0; position_in_polygon < 3; ++position_in_polygon)
            {
                const int vertex_index{ polygon_index * 3 + position_in_polygon };

                // 頂点の座標を抽出
                vertex vertex;
                const int polygon_vertex{ fbx_mesh->GetPolygonVertex(polygon_index, position_in_polygon) };
                vertex.position.x = static_cast<float>(control_points[polygon_vertex][0]);
                vertex.position.y = static_cast<float>(control_points[polygon_vertex][1]);
                vertex.position.z = static_cast<float>(control_points[polygon_vertex][2]);

                // 頂点ごとのボーンの番号とボーンの影響度を設定
                const bone_influences_per_control_point& influences_per_control_point{ bone_influences.at(polygon_vertex) };
                for (size_t influence_index = 0; influence_index < influences_per_control_point.size(); ++influence_index)
                {
                    if (influence_index < MAX_BONE_INFLUENCES)
                    {
                        vertex.bone_weights[influence_index] =
                            influences_per_control_point.at(influence_index).bone_weight;
                        vertex.bone_indices[influence_index] =
                            influences_per_control_point.at(influence_index).bone_index;
                    }
                    else
                    {
                        //  vertex.bone_weights[4]のなかで一番小さい値とinfluence_indexを比べてinfluence_indexの方が大きかったら入れ替える
                        float min_weight = vertex.bone_weights[0];
                        int min_index = 0;

                        // 最小の重みを持つボーンのインデックスを見つける
                        for (int i = 1; i < MAX_BONE_INFLUENCES; ++i)
                        {
                            if (vertex.bone_weights[i] < min_weight)
                            {
                                min_weight = vertex.bone_weights[i];
                                min_index = i;
                            }
                        }

                        // 現在のボーンの影響度が既存の最小値よりも大きければ置き換える
                        float current_weight = influences_per_control_point.at(influence_index).bone_weight;
                        if (current_weight > min_weight)
                        {
                            vertex.bone_weights[min_index] = current_weight;
                            vertex.bone_indices[min_index] = influences_per_control_point.at(influence_index).bone_index;
                        }
                    }
                }
                // vertex.bone_weights[4]の合計値は1.00にする
                float total_weight = 0.0f;
                for (int i = 0; i < MAX_BONE_INFLUENCES; ++i)
                {
                    total_weight += vertex.bone_weights[i];
                }

                // 合計が0でない場合のみ正規化する
                if (total_weight > 0.0f)
                {
                    for (int i = 0; i < MAX_BONE_INFLUENCES; ++i)
                    {
                        vertex.bone_weights[i] /= total_weight;
                    }
                }

                // 法線を抽出
                if (fbx_mesh->GetElementNormalCount() > 0)
                {
                    FbxVector4 normal;
                    fbx_mesh->GetPolygonVertexNormal(polygon_index, position_in_polygon, normal);
                    vertex.normal.x = static_cast<float>(normal[0]);
                    vertex.normal.y = static_cast<float>(normal[1]);
                    vertex.normal.z = static_cast<float>(normal[2]);
                }

                // テクスチャ座標を抽出
                if (fbx_mesh->GetElementUVCount() > 0)
                {
                    FbxVector2 uv;
                    bool unmapped_uv;
                    fbx_mesh->GetPolygonVertexUV(polygon_index, position_in_polygon,
                        uv_names[0], uv, unmapped_uv);
                    vertex.texcoord.x = static_cast<float>(uv[0]);
                    vertex.texcoord.y = 1.0f - static_cast<float>(uv[1]);
                }

                if (fbx_mesh->GenerateTangentsData(0, false))
                {
                    const FbxGeometryElementTangent* tangent = fbx_mesh->GetElementTangent(0);
                    vertex.tangent.x = static_cast<float>(tangent->GetDirectArray().GetAt(vertex_index)[0]);
                    vertex.tangent.y = static_cast<float>(tangent->GetDirectArray().GetAt(vertex_index)[1]);
                    vertex.tangent.z = static_cast<float>(tangent->GetDirectArray().GetAt(vertex_index)[2]);
                    vertex.tangent.w = static_cast<float>(tangent->GetDirectArray().GetAt(vertex_index)[3]);
                }

                mesh.vertices.at(vertex_index) = std::move(vertex);
                mesh.indices.at(static_cast<size_t>(offset) + position_in_polygon) = vertex_index;
                subset.index_count++;
            }
        }

        for (const vertex& v : mesh.vertices)
        {
            mesh.bounding_box[0].x = std::min<float>(mesh.bounding_box[0].x, v.position.x);
            mesh.bounding_box[0].y = std::min<float>(mesh.bounding_box[0].y, v.position.y);
            mesh.bounding_box[0].z = std::min<float>(mesh.bounding_box[0].z, v.position.z);
            mesh.bounding_box[1].x = std::max<float>(mesh.bounding_box[1].x, v.position.x);
            mesh.bounding_box[1].y = std::max<float>(mesh.bounding_box[1].y, v.position.y);
            mesh.bounding_box[1].z = std::max<float>(mesh.bounding_box[1].z, v.position.z);
        }
    }
}

void SkinnedMesh::fetch_materials(FbxScene* fbx_scene, std::unordered_map<uint64_t, material>& materials)
{
    const size_t node_count{ scene_view.nodes.size() };
    for (size_t node_index = 0; node_index < node_count; ++node_index)
    {
        const scene::node& node{ scene_view.nodes.at(node_index) };
        const FbxNode* fbx_node{ fbx_scene->FindNodeByName(node.name.c_str()) };

        const int material_count{ fbx_node->GetMaterialCount() };
        for (int material_index = 0; material_index < material_count; ++material_index)
        {
            const FbxSurfaceMaterial* fbx_material{ fbx_node->GetMaterial(material_index) };

            material material;
            material.name = fbx_material->GetName();
            material.unique_id = fbx_material->GetUniqueID();

            FbxProperty fbx_property;

            /// <summary>
             //ディフューズ情報の抽出
             //</summary>
            fbx_property = fbx_material->FindProperty(FbxSurfaceMaterial::sDiffuse);
            if (fbx_property.IsValid())
            {
                const FbxDouble3 color{ fbx_property.Get<FbxDouble3>() };
                material.Kd.x = static_cast<float>(color[0]);
                material.Kd.y = static_cast<float>(color[1]);
                material.Kd.z = static_cast<float>(color[2]);
                material.Kd.w = 1.0f;

                const FbxFileTexture* fbx_texture{ fbx_property.GetSrcObject<FbxFileTexture>() };
                material.texture_filenames[0] =
                    fbx_texture ? fbx_texture->GetRelativeFileName() : "";
            }

            //<summary>
            //アンビエント情報の抽出
            ///</summary>
            fbx_property = fbx_material->FindProperty(FbxSurfaceMaterial::sAmbient);
            if (fbx_property.IsValid())
            {
                const FbxDouble3 color{ fbx_property.Get<FbxDouble3>() };
                material.Ka.x = static_cast<float>(color[0]);
                material.Ka.y = static_cast<float>(color[1]);
                material.Ka.z = static_cast<float>(color[2]);
                material.Ka.w = 1.0f;
            }

            //<summary>
            //スペキュラー情報の抽出
            //</summary>
            fbx_property = fbx_material->FindProperty(FbxSurfaceMaterial::sSpecular);
            if (fbx_property.IsValid())
            {
                const FbxDouble3 color{ fbx_property.Get<FbxDouble3>() };
                material.Ks.x = static_cast<float>(color[0]);
                material.Ks.y = static_cast<float>(color[1]);
                material.Ks.z = static_cast<float>(color[2]);
                material.Ks.w = 1.0f;
            }
            //エミッシブ
            fbx_property = fbx_material->FindProperty(FbxSurfaceMaterial::sEmissive);
            if (fbx_property.IsValid())
            {
                const FbxFileTexture* file_texture{ fbx_property.GetSrcObject<FbxFileTexture>() };
                material.texture_filenames[1] = file_texture ? file_texture->GetRelativeFileName() : "";
            }

            // 法線マップのファイル名
            fbx_property = fbx_material->FindProperty(FbxSurfaceMaterial::sNormalMap);
            if (fbx_property.IsValid())
            {
                const FbxFileTexture* file_texture{ fbx_property.GetSrcObject<FbxFileTexture>() };
                material.texture_filenames[2] = file_texture ? file_texture->GetRelativeFileName() : "";
            }
           
            fbx_property = fbx_material->FindProperty("Metallic");
            if (fbx_property.IsValid())
            {
                const FbxFileTexture* file_texture{ fbx_property.GetSrcObject<FbxFileTexture>() };
                material.texture_filenames[3] = file_texture ? file_texture->GetRelativeFileName() : "";
            }

            fbx_property = fbx_material->FindProperty("AO"); 
            if (fbx_property.IsValid())
            {
                const FbxFileTexture* file_texture{ fbx_property.GetSrcObject<FbxFileTexture>() };
                material.texture_filenames[4] = file_texture ? file_texture->GetRelativeFileName() : "";
            }

            materials.emplace(material.unique_id, std::move(material));

            
        }
    }
    materials.emplace();
}

void SkinnedMesh::fetch_skeleton(FbxMesh* fbx_mesh, skeleton& bind_pose)
{
    const int deformer_count = fbx_mesh->GetDeformerCount(FbxDeformer::eSkin);

    for (int deformer_index = 0; deformer_index < deformer_count; ++deformer_index)
    {
        // 全スキンの
        FbxSkin* skin = static_cast<FbxSkin*>(fbx_mesh->GetDeformer(deformer_index, FbxDeformer::eSkin));
        // 全ボーンの
        const int cluster_count = skin->GetClusterCount();

        bind_pose.bones.resize(cluster_count);
        for (int cluster_index = 0; cluster_index < cluster_count; ++cluster_index)
        {
            FbxCluster* cluster = skin->GetCluster(cluster_index);

            skeleton::bone& bone{ bind_pose.bones.at(cluster_index) };
            bone.name = cluster->GetLink()->GetName();
            bone.unique_id = cluster->GetLink()->GetUniqueID();
            bone.parent_index = bind_pose.indexof(cluster->GetLink()->GetParent()->GetUniqueID());
            bone.node_index = scene_view.indexof(bone.unique_id);

            // 「reference_global_init_position」は、モデル(メッシュ)のローカル空間からシーンのグローバル空間に変換するために使用されます。
            FbxAMatrix reference_global_init_position;
            cluster->GetTransformMatrix(reference_global_init_position);

            // 「cluster_global_init_position」は、ボーンのローカル空間からシーンのグローバル空間に変換するために使用されます。
            FbxAMatrix cluster_global_init_position;
            cluster->GetTransformLinkMatrix(cluster_global_init_position);

            // 行列は、Column Major スキームを使用して定義されます。 FbxAMatrix が変換 (移動、回転、スケール) を表す場合、行列の最後の行は変換の移動部分を表します。
            // メッシュ空間からボーン空間に位置を変換する「bone.offset_transform」マトリックスを作成します。
            // この行列はオフセット行列と呼ばれます。
            bone.offset_transform = to_xmfloat4x4(cluster_global_init_position.Inverse() * reference_global_init_position);
        }
    }
}

void SkinnedMesh::fetch_animations(FbxScene* fbx_scene, std::vector<animation>& animation_clips, float sampling_rate)
{
    FbxArray<FbxString*> animation_stack_names;
    fbx_scene->FillAnimStackNameArray(animation_stack_names);
    const int animation_stack_count{ animation_stack_names.GetCount() };
    for (int animation_stack_index = 0; animation_stack_index < animation_stack_count; ++animation_stack_index)
    {
        animation& animation_clip{ animation_clips.emplace_back() };
        animation_clip.name = animation_stack_names[animation_stack_index]->Buffer();

        std::cout << animation_clip.name << "\n";

        FbxAnimStack* animation_stack{ fbx_scene->FindMember<FbxAnimStack>(animation_clip.name.c_str()) };
        fbx_scene->SetCurrentAnimationStack(animation_stack);

        const FbxTime::EMode time_mode{ fbx_scene->GetGlobalSettings().GetTimeMode() };
        FbxTime one_second;
        one_second.SetTime(0, 0, 1, 0, 0, time_mode);

        // サンプリングレートの取得（0...FBXに設定されているそれぞれのモデルの標準が設定）
        animation_clip.sampling_rate = sampling_rate > 0 ?
            sampling_rate : static_cast<float>(one_second.GetFrameRate(time_mode));

        const FbxTime sampling_interval{
            static_cast<FbxLongLong>(one_second.Get() / animation_clip.sampling_rate)
        };

        const FbxTakeInfo* take_info{ fbx_scene->GetTakeInfo(animation_clip.name.c_str()) };
        const FbxTime start_time{ take_info->mLocalTimeSpan.GetStart() };
        const FbxTime stop_time{ take_info->mLocalTimeSpan.GetStop() };

        for (FbxTime time = start_time; time < stop_time; time += sampling_interval)
        {
            animation::keyframe& keyframe{ animation_clip.sequence.emplace_back() };

            // 現在シーンに設定されているアニメーションの
            // １つのフレームの全てのボーンの行列を取り出していく
            const size_t node_count{ scene_view.nodes.size() };
            keyframe.nodes.resize(node_count);
            for (size_t node_index = 0; node_index < node_count; ++node_index)
            {
                FbxNode* fbx_node{ fbx_scene->FindNodeByName(scene_view.nodes.at(node_index).name.c_str()) };
                if (fbx_node)
                {
                    animation::keyframe::node& node{ keyframe.nodes.at(node_index) };
                    node.global_transform = to_xmfloat4x4(fbx_node->EvaluateGlobalTransform(time));

                    const FbxAMatrix& local_transform{ fbx_node->EvaluateLocalTransform(time) };
                    node.scaling = to_xmfloat3(local_transform.GetS());
                    node.rotation = to_xmfloat4(local_transform.GetQ());
                    node.translation = to_xmfloat3(local_transform.GetT());
                }
            }
        }
    }

    for (int animation_stack_index = 0; animation_stack_index < animation_stack_count; ++animation_stack_index)
    {
        delete animation_stack_names[animation_stack_index];
    }
}

void SkinnedMesh::fetch_scene(const char* fbx_filename, bool triangulate, float sampling_rate)
{
    // fbx マネージャーを生成
    FbxManager* fbx_manager{ FbxManager::Create() };
    // fbx シーンを生成
    FbxScene* fbx_scene{ FbxScene::Create(fbx_manager, "") };
    // fbx インポーターの生成
    FbxImporter* fbx_importer{ FbxImporter::Create(fbx_manager, "") };
    bool import_status{ false };
    // fbx ファイルを fbx インポーターに読み込む
    import_status = fbx_importer->Initialize(fbx_filename);
    _ASSERT_EXPR_A(import_status, fbx_importer->GetStatus().GetErrorString());

    import_status = fbx_importer->Import(fbx_scene);
    _ASSERT_EXPR_A(import_status, fbx_importer->GetStatus().GetErrorString());

    FbxGeometryConverter fbx_converter(fbx_manager);
    if (triangulate)
    {
        // モデル内に多角形で作られているポリゴンをすべて三角形にする
        fbx_converter.Triangulate(fbx_scene, true/*replace*/, false/*legacy*/);
        fbx_converter.RemoveBadPolygonsFromMeshes(fbx_scene);
    }

    // Serialize an entire scene graph into sequence container
    std::function<void(FbxNode*)> traverse{ [&](FbxNode* fbx_node) {
#if 0
        if (fbx_node->GetNodeAttribute())
        {
            switch (fbx_node->GetNodeAttribute()->GetAttributeType())
            {
            case FbxNodeAttribute::EType::eNull:
            case FbxNodeAttribute::EType::eMesh:
            case FbxNodeAttribute::EType::eSkeleton:
            case FbxNodeAttribute::EType::eUnknown:
            case FbxNodeAttribute::EType::eMarker:
            case FbxNodeAttribute::EType::eCamera:
            case FbxNodeAttribute::EType::eLight:
                scene::node& node{ scene_view.nodes.emplace_back() };
                node.attribute = fbx_node->GetNodeAttribute()->GetAttributeType();
                node.name = fbx_node->GetName();
                node.unique_id = fbx_node->GetUniqueID();
                node.parent_index = scene_view.indexof(fbx_node->GetParent() ? fbx_node->GetParent()->GetUniqueID() : 0);
                break;
            }
        }
#else
        scene::node& node{ scene_view.nodes.emplace_back() };
        node.attribute = fbx_node->GetNodeAttribute() ? fbx_node->GetNodeAttribute()->GetAttributeType() : FbxNodeAttribute::EType::eUnknown;
        node.name = fbx_node->GetName();
        node.unique_id = fbx_node->GetUniqueID();
        node.parent_index = scene_view.indexof(fbx_node->GetParent() ? fbx_node->GetParent()->GetUniqueID() : 0);
#endif
        for (int child_index = 0; child_index < fbx_node->GetChildCount(); ++child_index)
        {
            traverse(fbx_node->GetChild(child_index));
        }
    } };
    traverse(fbx_scene->GetRootNode());

    // UNIT.18
    fetch_meshes(fbx_scene, meshes);

    // UNIT.19
    fetch_materials(fbx_scene, materials);

    // UNIT.25
#if 0
    float sampling_rate{ 0 };
#endif
    fetch_animations(fbx_scene, animation_clips, sampling_rate);

    // UNIT.17
    fbx_manager->Destroy();
}



void SkinnedMesh::update_animations(animation::keyframe& keyframe)
{
    size_t node_count{ keyframe.nodes.size() };
    for (size_t node_index = 0; node_index < node_count; ++node_index)
    {
        animation::keyframe::node& node{ keyframe.nodes.at(node_index) };
        XMMATRIX S{ XMMatrixScaling(node.scaling.x,node.scaling.y,node.scaling.z) };
        XMMATRIX R{ XMMatrixRotationQuaternion(XMLoadFloat4(&node.rotation)) };
        XMMATRIX T{ XMMatrixTranslation(node.translation.x, node.translation.y, node.translation.z) };

        int64_t parent_index{ scene_view.nodes.at(node_index).parent_index };
        XMMATRIX P{ parent_index < 0 ? XMMatrixIdentity() :
            XMLoadFloat4x4(&keyframe.nodes.at(parent_index).global_transform) };

        XMStoreFloat4x4(&node.global_transform, S * R * T * P);
    }
}

void SkinnedMesh::update_animation(float elapsed_time, animation::keyframe&keyframe)
{
    // アニメーションが再生中でない場合は何もしない
    if (!IsPlayAnimation()) return;

    // アニメーションブレンドの割合を計算
    float blendRate = 1.0f;
    if (animationBlendSeconds > 0.0f)
    {
        // 経過時間を加算
        animationBlendTime += elapsed_time;
        // ブレンド率を計算
        blendRate = animationBlendTime / animationBlendSeconds;
    }

    // ブレンド率が1未満の場合、アニメーションをブレンド
    if (blendRate < 1.0f)
    {
        animation::keyframe outkeyframe;
        const animation::keyframe* keyframes[2]{
            &keyframe,
            &animation_clips.at(animation_index).sequence.at(0),
        };
        // アニメーションをブレンド
        blend_animations(keyframes, blendRate, outkeyframe);
        // ブレンドされたアニメーションを更新
        update_animations(outkeyframe);
    }
    else
    {
        int clip_index{ animation_index };
        animation& animation{ animation_clips.at(clip_index) };

        // アニメーションが終了していない場合、フレームインデックスを計算
        if (animationEndFlag == false)
            frame_index = static_cast<int>(animation_tick * animation.sampling_rate);

        // フレームインデックスがアニメーションシーケンスのサイズを超えた場合
        if (frame_index > animation.sequence.size() - 1)
        {
            // フレームインデックスとアニメーションティックをリセット
            frame_index = 0;
            animation_tick = 0;
            // ループ再生でない場合、アニメーション終了フラグを設定
            if (animationLoopFlag == false)
                animationEndFlag = true;
        }
        else
        {
            // アニメーションが終了していない場合、経過時間を加算
            if (animationEndFlag == false)
                animation_tick += elapsed_time;
        }
        // 現在のフレームのキーフレームを取得
        keyframe = animation.sequence.at(frame_index);

        // アニメーションを更新
        update_animations(keyframe);
    }

    // 最終フレーム処理
    if (animationEndFlag)
    {
        animationEndFlag = false;
        animation_index = -1;
        return;
    }

    // 時間経過
   //animation_tick += elapsed_time;

   // 再生時間が終端時間を超えたら
   //if (animation_tick >= animation_clips.at(animation_index).secondsLength)
   //{
   //    if (animationLoopFlag)
   //    {
   //        // ループ再生の場合、再生時間をリセット
   //        animation_tick -= animation_clips.at(animation_index).secondsLength;
   //    }
   //    else
   //    {
   //        // ループ再生でない場合、再生を終了
   //        animation_tick = animation_clips.at(animation_index).secondsLength;
   //        animationEndFlag = true;
   //    }
   //}
}





void SkinnedMesh::PlayAnimation(int index, bool loop, float blendSeconds)
{
   
    animation_index = index;
    frame_index = 0;
    animation_tick = 0.0f;
    animationLoopFlag = loop;
    animationEndFlag = false;
    animationBlendTime = 0.0f;
    animationBlendSeconds = blendSeconds;
}


bool SkinnedMesh::IsPlayAnimation() const
{
    if (animation_index < 0) return false;
    if (animation_index >= animation_clips.size()) return false;
    return true;
}


void SkinnedMesh::UpdateTransform(const DirectX::XMFLOAT4X4& transform, const animation::keyframe* keyframe)
{
    DirectX::XMMATRIX Transform = DirectX::XMLoadFloat4x4(&transform);

    // 一時的な変数を使用して各ノードのワールド変換行列を保持
    std::vector<DirectX::XMFLOAT4X4> worldTransforms(scene_view.nodes.size());

    for (size_t node_index = 0; node_index < scene_view.nodes.size(); ++node_index)
    {
        scene::node& node = scene_view.nodes[node_index];

        DirectX::XMMATRIX S, R, T;

        if (keyframe && node_index < keyframe->nodes.size())
        {
            const animation::keyframe::node& keyframe_node = keyframe->nodes[node_index];
            S = DirectX::XMMatrixScaling(keyframe_node.scaling.x, keyframe_node.scaling.y, keyframe_node.scaling.z);
            R = DirectX::XMMatrixRotationQuaternion(DirectX::XMLoadFloat4(&keyframe_node.rotation));
            T = DirectX::XMMatrixTranslation(keyframe_node.translation.x, keyframe_node.translation.y, keyframe_node.translation.z);
        }
        else
        {
            // デフォルトの変換行列を使用する場合
            S = DirectX::XMMatrixIdentity();
            R = DirectX::XMMatrixIdentity();
            T = DirectX::XMMatrixIdentity();
        }

        DirectX::XMMATRIX LocalTransform = S * R * T;

        DirectX::XMMATRIX ParentTransform;
        if (node.parent_index >= 0)
        {
            ParentTransform = DirectX::XMLoadFloat4x4(&worldTransforms[node.parent_index]);
        }
        else
        {
            ParentTransform = Transform;
        }
        DirectX::XMMATRIX WorldTransform = LocalTransform * ParentTransform;

        // 変換結果を一時的に保存するための変数
        DirectX::XMStoreFloat4x4(&worldTransforms[node_index], WorldTransform);
    }
}





















