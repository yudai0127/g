
#include "collision_mesh.h"

#include <stack>
#include <functional>
#include <unordered_set>

#define TINYGLTF_NO_EXTERNAL_IMAGE
#define TINYGLTF_NO_STB_IMAGE
#define TINYGLTF_NO_STB_IMAGE_WRITE
#include "tiny_gltf.h"

#include <functional>
#include <fbxsdk.h>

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

static bool null_load_image_data(tinygltf::Image*, const int, std::string*, std::string*, int, int, const unsigned char*, int, void*)
{
	return true;
}

collision_mesh::collision_mesh(ID3D11Device* device, const std::string& filename, bool triangulate/*ignored*/)
{
	if (filename.find(".fbx") != std::string::npos)
	{
		// Load from FBX file.
		FbxManager* fbx_manager = FbxManager::Create();
		FbxScene* fbx_scene = FbxScene::Create(fbx_manager, "");
		FbxImporter* fbx_importer = FbxImporter::Create(fbx_manager, "");
		bool import_status = false;
		import_status = fbx_importer->Initialize(filename.c_str());
		assert(import_status && "Failed to call FbxImporter::Initialize");
		import_status = fbx_importer->Import(fbx_scene);
		assert(import_status && "Failed to call FbxImporter::Import");

		FbxGeometryConverter fbx_converter(fbx_manager);
		if (triangulate)
		{
			fbx_converter.Triangulate(fbx_scene, true/*replace*/, false/*legacy*/);
			fbx_converter.RemoveBadPolygonsFromMeshes(fbx_scene);
		}

		std::function<void(FbxNode*)> traverse = [&](FbxNode* fbx_node) {
			if (fbx_node->GetNodeAttribute() && fbx_node->GetNodeAttribute()->GetAttributeType() == FbxNodeAttribute::EType::eMesh)
			{
				decltype(meshes)::reference mesh = meshes.emplace_back();
				mesh.name = fbx_node->GetName();

				// 一時変数を作成してからXMLoadFloat4x4に渡す
				XMFLOAT4X4 transform_matrix = to_xmfloat4x4(fbx_node->EvaluateGlobalTransform());
				XMMATRIX global_transform = XMLoadFloat4x4(&transform_matrix);

				FbxMesh* fbx_mesh = fbx_node->GetMesh();
				const int material_count = fbx_mesh->GetNode()->GetMaterialCount();
				mesh.subsets.resize(material_count > 0 ? material_count : 1);
				for (int material_index = 0; material_index < material_count; ++material_index)
				{
					const FbxSurfaceMaterial* fbx_material = fbx_mesh->GetNode()->GetMaterial(material_index);
					mesh.subsets.at(material_index).material_name = fbx_material->GetName();
				}

				const FbxVector4* control_points = fbx_mesh->GetControlPoints();
				const int polygon_count = fbx_mesh->GetPolygonCount();
				for (int polygon_index = 0; polygon_index < polygon_count; ++polygon_index)
				{
					const int material_index = material_count > 0 ? fbx_mesh->GetElementMaterial()->GetIndexArray().GetAt(polygon_index) : 0;
					decltype(mesh.subsets)::reference subset = mesh.subsets.at(material_index);

					for (int position_in_polygon = 0; position_in_polygon < 3; ++position_in_polygon)
					{
						DirectX::XMFLOAT3 position;
						const int polygon_vertex = fbx_mesh->GetPolygonVertex(polygon_index, position_in_polygon);
						position.x = static_cast<float>(control_points[polygon_vertex][0]);
						position.y = static_cast<float>(control_points[polygon_vertex][1]);
						position.z = static_cast<float>(control_points[polygon_vertex][2]);
						XMStoreFloat3(&position, XMVector3TransformCoord(XMLoadFloat3(&position), global_transform));
						subset.positions.emplace_back(position);
					}

				}
				for (decltype(mesh.subsets)::const_reference subset : mesh.subsets)
				{
					for (decltype(subset.positions)::const_reference position : subset.positions)
					{
						mesh.bounding_box[0].x = std::min<float>(mesh.bounding_box[0].x, position.x);
						mesh.bounding_box[0].y = std::min<float>(mesh.bounding_box[0].y, position.y);
						mesh.bounding_box[0].z = std::min<float>(mesh.bounding_box[0].z, position.z);
						mesh.bounding_box[1].x = std::max<float>(mesh.bounding_box[1].x, position.x);
						mesh.bounding_box[1].y = std::max<float>(mesh.bounding_box[1].y, position.y);
						mesh.bounding_box[1].z = std::max<float>(mesh.bounding_box[1].z, position.z);
					}
				}
			}
			for (int child_index = 0; child_index < fbx_node->GetChildCount(); ++child_index)
			{
				traverse(fbx_node->GetChild(child_index));
			}
			};
		traverse(fbx_scene->GetRootNode());

		fbx_manager->Destroy();
	}
	else
	{
		// Load from glTF file.
		tinygltf::TinyGLTF tiny_gltf;
		tiny_gltf.SetImageLoader(null_load_image_data, nullptr);

		tinygltf::Model gltf_model;
		std::string error, warning;
		bool succeeded{ false };

		if (filename.find(".glb") != std::string::npos)
		{
			succeeded = tiny_gltf.LoadBinaryFromFile(&gltf_model, &error, &warning, filename.c_str());
		}
		else if (filename.find(".gltf") != std::string::npos)
		{
			succeeded = tiny_gltf.LoadASCIIFromFile(&gltf_model, &error, &warning, filename.c_str());
		}
		assert(succeeded && "Failed to load glTF file");

		std::stack<DirectX::XMFLOAT4X4> parent_global_transforms;
		std::function<void(int)> traverse = [&](int node_index)
			{
				decltype(gltf_model.nodes)::value_type gltf_node = gltf_model.nodes.at(node_index);

				DirectX::XMFLOAT4X4 global_transform = { 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1 };
				if (!gltf_node.matrix.empty())
				{
					DirectX::XMFLOAT4X4 transform = { 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1 };
					for (size_t row = 0; row < 4; row++)
					{
						for (size_t column = 0; column < 4; column++)
						{
							transform(row, column) = static_cast<float>(gltf_node.matrix.at(4 * row + column));
						}
					}
					DirectX::XMStoreFloat4x4(&global_transform, DirectX::XMLoadFloat4x4(&transform) * DirectX::XMLoadFloat4x4(&parent_global_transforms.top()));
				}
				else
				{
					DirectX::XMMATRIX S = gltf_node.scale.size() > 0 ? DirectX::XMMatrixScaling(static_cast<float>(gltf_node.scale.at(0)), static_cast<float>(gltf_node.scale.at(1)), static_cast<float>(gltf_node.scale.at(2))) : DirectX::XMMatrixIdentity();
					DirectX::XMMATRIX R = gltf_node.rotation.size() > 0 ? DirectX::XMMatrixRotationQuaternion(DirectX::XMVectorSet(static_cast<float>(gltf_node.rotation.at(0)), static_cast<float>(gltf_node.rotation.at(1)), static_cast<float>(gltf_node.rotation.at(2)), static_cast<float>(gltf_node.rotation.at(3)))) : DirectX::XMMatrixIdentity();
					DirectX::XMMATRIX T = gltf_node.translation.size() > 0 ? DirectX::XMMatrixTranslation(static_cast<float>(gltf_node.translation.at(0)), static_cast<float>(gltf_node.translation.at(1)), static_cast<float>(gltf_node.translation.at(2))) : DirectX::XMMatrixIdentity();
					DirectX::XMStoreFloat4x4(&global_transform, S * R * T * DirectX::XMLoadFloat4x4(&parent_global_transforms.top()));
				}

				if (gltf_node.mesh > -1)
				{
					std::vector<tinygltf::Mesh>::const_reference gltf_mesh = gltf_model.meshes.at(gltf_node.mesh);
					decltype(meshes)::reference mesh = meshes.emplace_back();
					mesh.name = gltf_mesh.name;
					for (std::vector<tinygltf::Primitive>::const_reference gltf_primitive : gltf_mesh.primitives)
					{
						std::vector<tinygltf::Material>::const_reference gltf_material = gltf_model.materials.at(gltf_primitive.material);
						decltype(mesh.subsets)::reference subset = mesh.subsets.emplace_back();
						subset.material_name = gltf_material.name;

						const tinygltf::Accessor& index_accessor = gltf_model.accessors.at(gltf_primitive.indices);
						const tinygltf::BufferView& index_buffer_view = gltf_model.bufferViews.at(index_accessor.bufferView);
						assert(index_accessor.type == TINYGLTF_TYPE_SCALAR);
						assert(index_accessor.componentType == TINYGLTF_COMPONENT_TYPE_UNSIGNED_INT);
						unsigned int* indices = reinterpret_cast<unsigned int*>(gltf_model.buffers.at(index_buffer_view.buffer).data.data() + index_buffer_view.byteOffset + index_accessor.byteOffset);

						const tinygltf::Accessor& position_accessor = gltf_model.accessors.at(gltf_primitive.attributes.at("POSITION"));
						const tinygltf::BufferView& position_buffer_view = gltf_model.bufferViews.at(position_accessor.bufferView);
						DirectX::XMFLOAT3* positions = reinterpret_cast<DirectX::XMFLOAT3*>(gltf_model.buffers.at(position_buffer_view.buffer).data.data() + position_buffer_view.byteOffset + position_accessor.byteOffset);

						for (size_t index_index = 0; index_index < index_accessor.count; ++index_index)
						{
							unsigned int index = indices[index_index];
							DirectX::XMFLOAT3 position = positions[index];
							DirectX::XMStoreFloat3(&position, XMVector3TransformCoord(XMLoadFloat3(&position), DirectX::XMLoadFloat4x4(&global_transform)));
							subset.positions.emplace_back(position);
						}
					}
				}
				for (decltype(gltf_node.children)::value_type child_index : gltf_node.children)
				{
					parent_global_transforms.push(global_transform);
					traverse(child_index);
					parent_global_transforms.pop();
				}
			};
		decltype(gltf_model.scenes)::const_reference gltf_scene = gltf_model.scenes.at(0);
		for (decltype(gltf_scene.nodes)::value_type root_node : gltf_scene.nodes)
		{
			parent_global_transforms.push({ 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1 });
			traverse(root_node);
			parent_global_transforms.pop();
		}
	}

	// Rebuild bounding box
	for (decltype(meshes)::reference mesh : meshes)
	{
		for (decltype(mesh.subsets)::reference subset : mesh.subsets)
		{
			for (decltype(subset.positions)::reference position : subset.positions)
			{
				mesh.bounding_box[0].x = std::min<float>(mesh.bounding_box[0].x, position.x);
				mesh.bounding_box[0].y = std::min<float>(mesh.bounding_box[0].y, position.y);
				mesh.bounding_box[0].z = std::min<float>(mesh.bounding_box[0].z, position.z);
				mesh.bounding_box[1].x = std::max<float>(mesh.bounding_box[1].x, position.x);
				mesh.bounding_box[1].y = std::max<float>(mesh.bounding_box[1].y, position.y);
				mesh.bounding_box[1].z = std::max<float>(mesh.bounding_box[1].z, position.z);
			}
		}
	}

	// 空間分割の自動構築
	buildSpatialPartition(4.0f);
}

void collision_mesh::buildSpatialPartition(float cellSize)
{
	this->cellSize = cellSize;
	triangles.clear();
	spatialCells.clear();

	// ワールド全体のAABBを初期化
	worldMin = { FLT_MAX, FLT_MAX, FLT_MAX };
	worldMax = { -FLT_MAX, -FLT_MAX, -FLT_MAX };

	// 全ての三角形データを作成し、ワールドAABBを更新
	for (const auto& mesh : meshes)
	{
		for (const auto& subset : mesh.subsets)
		{
			for (size_t i = 0; i < subset.positions.size(); i += 3)
			{
				if (i + 2 < subset.positions.size())
				{
					Triangle triangle;
					triangle.positions[0] = subset.positions[i];
					triangle.positions[1] = subset.positions[i + 1];
					triangle.positions[2] = subset.positions[i + 2];
					triangle.mesh_name = mesh.name;
					triangle.material_name = subset.material_name;

					// 法線計算
					XMVECTOR v0 = XMLoadFloat3(&triangle.positions[0]);
					XMVECTOR v1 = XMLoadFloat3(&triangle.positions[1]);
					XMVECTOR v2 = XMLoadFloat3(&triangle.positions[2]);
					XMVECTOR edge1 = XMVectorSubtract(v1, v0);
					XMVECTOR edge2 = XMVectorSubtract(v2, v0);
					XMVECTOR normal = XMVector3Normalize(XMVector3Cross(edge1, edge2));
					XMStoreFloat3(&triangle.normal, normal);

					triangles.push_back(triangle);

					// ワールドAABBの更新
					for (int j = 0; j < 3; ++j)
					{
						const XMFLOAT3& pos = triangle.positions[j];
						worldMin.x = (std::min)(worldMin.x, pos.x);
						worldMin.y = (std::min)(worldMin.y, pos.y);
						worldMin.z = (std::min)(worldMin.z, pos.z);
						worldMax.x = (std::max)(worldMax.x, pos.x);
						worldMax.y = (std::max)(worldMax.y, pos.y);
						worldMax.z = (std::max)(worldMax.z, pos.z);
					}
				}
			}
		}
	}

	if (triangles.empty()) return;

	// グリッドサイズを計算
	gridSizeX = static_cast<int>(std::ceil((worldMax.x - worldMin.x) / cellSize)) + 1;
	gridSizeY = static_cast<int>(std::ceil((worldMax.y - worldMin.y) / cellSize)) + 1;
	gridSizeZ = static_cast<int>(std::ceil((worldMax.z - worldMin.z) / cellSize)) + 1;

	// セルを初期化
	spatialCells.resize(gridSizeX * gridSizeY * gridSizeZ);
	for (int x = 0; x < gridSizeX; ++x)
	{
		for (int y = 0; y < gridSizeY; ++y)
		{
			for (int z = 0; z < gridSizeZ; ++z)
			{
				int index = getCellIndex(x, y, z);
				SpatialCell& cell = spatialCells[index];

				cell.min_bounds.x = worldMin.x + x * cellSize;
				cell.min_bounds.y = worldMin.y + y * cellSize;
				cell.min_bounds.z = worldMin.z + z * cellSize;

				cell.max_bounds.x = cell.min_bounds.x + cellSize;
				cell.max_bounds.y = cell.min_bounds.y + cellSize;
				cell.max_bounds.z = cell.min_bounds.z + cellSize;
			}
		}
	}

	// 三角形をセルに振り分け
	for (int triangleIndex = 0; triangleIndex < triangles.size(); ++triangleIndex)
	{
		const Triangle& triangle = triangles[triangleIndex];

		// 三角形のAABBを計算
		XMFLOAT3 triMin = { FLT_MAX, FLT_MAX, FLT_MAX };
		XMFLOAT3 triMax = { -FLT_MAX, -FLT_MAX, -FLT_MAX };

		for (int i = 0; i < 3; ++i)
		{
			triMin.x = (std::min)(triMin.x, triangle.positions[i].x);
			triMin.y = (std::min)(triMin.y, triangle.positions[i].y);
			triMin.z = (std::min)(triMin.z, triangle.positions[i].z);
			triMax.x = (std::max)(triMax.x, triangle.positions[i].x);
			triMax.y = (std::max)(triMax.y, triangle.positions[i].y);
			triMax.z = (std::max)(triMax.z, triangle.positions[i].z);
		}

		// 三角形が重なるセルを特定
		int minX, minY, minZ, maxX, maxY, maxZ;
		getCellCoordinates(triMin, minX, minY, minZ);
		getCellCoordinates(triMax, maxX, maxY, maxZ);

		// 範囲をクランプ
		minX = (std::max)(0, minX);
		minY = (std::max)(0, minY);
		minZ = (std::max)(0, minZ);
		maxX = (std::min)(gridSizeX - 1, maxX);
		maxY = (std::min)(gridSizeY - 1, maxY);
		maxZ = (std::min)(gridSizeZ - 1, maxZ);

		// 該当するセルに三角形インデックスを追加
		for (int x = minX; x <= maxX; ++x)
		{
			for (int y = minY; y <= maxY; ++y)
			{
				for (int z = minZ; z <= maxZ; ++z)
				{
					int cellIndex = getCellIndex(x, y, z);
					spatialCells[cellIndex].triangle_indices.push_back(triangleIndex);
				}
			}
		}
	}

	spatialPartitionBuilt = true;
}

inline bool intersect_ray_aabb(const float p[3], const float d[3], const float p0[3], const float p1[3])
{
	float t_min = 0;
	float t_max = +FLT_MAX;

	for (size_t a = 0; a < 3; ++a)
	{
		float inv_d = 1.0f / d[a];
		float t0 = (p0[a] - p[a]) * inv_d;
		float t1 = (p1[a] - p[a]) * inv_d;
		if (inv_d < 0.0f)
		{
			std::swap<float>(t0, t1);
		}
		t_min = std::max<float>(t0, t_min);
		t_max = std::min<float>(t1, t_max);

		if (t_max <= t_min)
		{
			return false;
		}
	}
	return true;
}

// The coordinate system of all function arguments is world space.
bool collision_mesh::raycast(_In_ XMFLOAT3 ray_position, _In_ XMFLOAT3 ray_direction, _In_ const XMFLOAT4X4& transform, _Out_ XMFLOAT3& intersection_position, _Out_ DirectX::XMFLOAT3& intersection_normal,
	_Out_ std::string& intersection_mesh, _Out_ std::string& intersection_material, _In_ float ray_length_limit, _In_ bool skip_if) const
{
	// 空間分割が利用可能で有効な場合はそちらを使用
	if (useSpatialPartition && spatialPartitionBuilt)
	{
		return spatialRaycast(ray_position, ray_direction, transform, intersection_position, intersection_normal, intersection_mesh, intersection_material, ray_length_limit, skip_if);
	}

	// 従来のブルートフォースレイキャスト
	XMMATRIX T = XMLoadFloat4x4(&transform);
	XMMATRIX _T = XMMatrixInverse(NULL, T);

	// Convert to model space.
	XMStoreFloat3(&ray_position, XMVector3TransformCoord(XMLoadFloat3(&ray_position), _T));
	XMStoreFloat3(&ray_direction, XMVector3TransformNormal(XMLoadFloat3(&ray_direction), _T));

	const XMVECTOR P = XMLoadFloat3(&ray_position);
	const XMVECTOR D = XMVector3Normalize(XMLoadFloat3(&ray_direction));

	int intersection_count = 0;
	float closest_distance = FLT_MAX;

	for (decltype(meshes)::const_reference mesh : meshes)
	{
#if 0
		const float* aabb_min = reinterpret_cast<const float*>(&mesh.bounding_box[0]);
		const float* aabb_max = reinterpret_cast<const float*>(&mesh.bounding_box[1]);
		if (!intersect_ray_aabb(reinterpret_cast<const float*>(&ray_position), reinterpret_cast<const float*>(&ray_direction), aabb_min, aabb_max))
		{
			continue;
		}
#endif
		for (decltype(mesh.subsets)::const_reference subset : mesh.subsets)
		{
			const XMFLOAT3* positions = subset.positions.data();
			const size_t triangle_count = subset.positions.size() / 3;
			for (size_t triangle_index = 0; triangle_index < triangle_count; triangle_index++)
			{
				const XMVECTOR A = XMLoadFloat3(&positions[triangle_index * 3 + 0]);
				const XMVECTOR B = XMLoadFloat3(&positions[triangle_index * 3 + 1]);
				const XMVECTOR C = XMLoadFloat3(&positions[triangle_index * 3 + 2]);

				const XMVECTOR N = XMVector3Normalize(XMVector3Cross(XMVectorSubtract(B, A), XMVectorSubtract(C, A)));
				const float d = XMVectorGetByIndex(XMVector3Dot(N, A), 0);
				const float denominator{ XMVectorGetByIndex(XMVector3Dot(N, D), 0) };
				if (denominator < 0) // Note that if N.D = 0 , then D is parallel to the plane and the ray does not intersect the plane.
				{
					const float numerator = d - XMVectorGetByIndex(XMVector3Dot(N, P), 0);
					const float t = numerator / denominator;

					if (t > 0 && t < ray_length_limit) // Forward and Length limit of Ray
					{
						XMVECTOR Q = XMVectorAdd(P, XMVectorScale(D, t));

						const XMVECTOR QA = XMVectorSubtract(A, Q);
						const XMVECTOR QB = XMVectorSubtract(B, Q);
						const XMVECTOR QC = XMVectorSubtract(C, Q);

						XMVECTOR U = XMVector3Cross(QB, QC);
						XMVECTOR V = XMVector3Cross(QC, QA);
						if (XMVectorGetByIndex(XMVector3Dot(U, V), 0) < 0)
						{
							continue;
						}

						XMVECTOR W = XMVector3Cross(QA, QB);
						if (XMVectorGetByIndex(XMVector3Dot(U, W), 0) < 0)
						{
							continue;
						}
						if (XMVectorGetByIndex(XMVector3Dot(V, W), 0) < 0)
						{
							continue;
						}
						intersection_count++;

						if (t < closest_distance)
						{
							closest_distance = t;

							XMStoreFloat3(&intersection_position, XMVector3TransformCoord(Q, T));
							XMStoreFloat3(&intersection_normal, XMVector3Normalize(XMVector3TransformNormal(N, T)));
							intersection_mesh = mesh.name;
							intersection_material = subset.material_name;

							if (skip_if)
							{
								return true;
							}
						}
					}
				}
			}
		}
	}
	return intersection_count > 0;
}

bool collision_mesh::spatialRaycast(_In_ XMFLOAT3 ray_position, _In_ XMFLOAT3 ray_direction, _In_ const XMFLOAT4X4& transform, _Out_ XMFLOAT3& intersection_position, _Out_ DirectX::XMFLOAT3& intersection_normal,
	_Out_ std::string& intersection_mesh, _Out_ std::string& intersection_material, _In_ float ray_length_limit, _In_ bool skip_if) const
{
	if (!spatialPartitionBuilt || triangles.empty())
	{
		return false;
	}

	XMMATRIX T = XMLoadFloat4x4(&transform);
	XMMATRIX _T = XMMatrixInverse(NULL, T);

	// モデル空間に変換
	XMFLOAT3 local_ray_position, local_ray_direction;
	XMStoreFloat3(&local_ray_position, XMVector3TransformCoord(XMLoadFloat3(&ray_position), _T));
	XMStoreFloat3(&local_ray_direction, XMVector3TransformNormal(XMLoadFloat3(&ray_direction), _T));

	// レイの終点を計算
	XMVECTOR rayVec = XMVectorScale(XMLoadFloat3(&local_ray_direction), ray_length_limit);
	XMFLOAT3 local_ray_end;
	XMStoreFloat3(&local_ray_end, XMVectorAdd(XMLoadFloat3(&local_ray_position), rayVec));

	// レイが通過するセルを取得
	std::vector<int> intersectingCells = getIntersectingCells(local_ray_position, local_ray_end);

	int intersection_count = 0;
	float closest_distance = FLT_MAX;
	std::unordered_set<int> testedTriangles; // 重複テスト防止

	// 各セル内の三角形に対してレイキャスト
	for (int cellIndex : intersectingCells)
	{
		if (cellIndex < 0 || cellIndex >= spatialCells.size()) continue;

		const SpatialCell& cell = spatialCells[cellIndex];

		for (int triangleIndex : cell.triangle_indices)
		{
			// 重複テスト防止
			if (testedTriangles.find(triangleIndex) != testedTriangles.end())
				continue;
			testedTriangles.insert(triangleIndex);

			const Triangle& triangle = triangles[triangleIndex];

			float t;
			XMFLOAT3 intersectionPoint;
			if (rayIntersectsTriangle(local_ray_position, local_ray_direction, triangle, t, intersectionPoint))
			{
				if (t > 0 && t < ray_length_limit && t < closest_distance)
				{
					closest_distance = t;
					intersection_count++;

					// ワールド空間に変換
					XMStoreFloat3(&intersection_position, XMVector3TransformCoord(XMLoadFloat3(&intersectionPoint), T));
					XMStoreFloat3(&intersection_normal, XMVector3Normalize(XMVector3TransformNormal(XMLoadFloat3(&triangle.normal), T)));
					intersection_mesh = triangle.mesh_name;
					intersection_material = triangle.material_name;

					if (skip_if)
					{
						return true;
					}
				}
			}
		}
	}

	return intersection_count > 0;
}

// ヘルパー関数の実装
int collision_mesh::getCellIndex(int x, int y, int z) const
{
	return x + y * gridSizeX + z * gridSizeX * gridSizeY;
}

void collision_mesh::getCellCoordinates(const DirectX::XMFLOAT3& position, int& x, int& y, int& z) const
{
	x = static_cast<int>((position.x - worldMin.x) / cellSize);
	y = static_cast<int>((position.y - worldMin.y) / cellSize);
	z = static_cast<int>((position.z - worldMin.z) / cellSize);
}

bool collision_mesh::rayIntersectsTriangle(const DirectX::XMFLOAT3& rayOrigin, const DirectX::XMFLOAT3& rayDirection,
	const Triangle& triangle, float& t, DirectX::XMFLOAT3& intersectionPoint) const
{
	const XMVECTOR O = XMLoadFloat3(&rayOrigin);
	const XMVECTOR D = XMVector3Normalize(XMLoadFloat3(&rayDirection));
	const XMVECTOR A = XMLoadFloat3(&triangle.positions[0]);
	const XMVECTOR B = XMLoadFloat3(&triangle.positions[1]);
	const XMVECTOR C = XMLoadFloat3(&triangle.positions[2]);
	const XMVECTOR N = XMLoadFloat3(&triangle.normal);

	const float d = XMVectorGetByIndex(XMVector3Dot(N, A), 0);
	const float denominator = XMVectorGetByIndex(XMVector3Dot(N, D), 0);

	if (denominator >= 0) return false; // 裏面または平行

	const float numerator = d - XMVectorGetByIndex(XMVector3Dot(N, O), 0);
	t = numerator / denominator;

	if (t <= 0) return false; // レイの後方

	const XMVECTOR Q = XMVectorAdd(O, XMVectorScale(D, t));

	// 点が三角形内にあるかチェック
	const XMVECTOR QA = XMVectorSubtract(A, Q);
	const XMVECTOR QB = XMVectorSubtract(B, Q);
	const XMVECTOR QC = XMVectorSubtract(C, Q);

	const XMVECTOR U = XMVector3Cross(QB, QC);
	const XMVECTOR V = XMVector3Cross(QC, QA);
	const XMVECTOR W = XMVector3Cross(QA, QB);

	if (XMVectorGetByIndex(XMVector3Dot(U, V), 0) < 0) return false;
	if (XMVectorGetByIndex(XMVector3Dot(U, W), 0) < 0) return false;
	if (XMVectorGetByIndex(XMVector3Dot(V, W), 0) < 0) return false;

	XMStoreFloat3(&intersectionPoint, Q);
	return true;
}

std::vector<int> collision_mesh::getIntersectingCells(const DirectX::XMFLOAT3& rayStart, const DirectX::XMFLOAT3& rayEnd) const
{
	std::vector<int> cells;

	// 3D DDAアルゴリズムを使用してレイが通過するセルを特定
	int startX, startY, startZ, endX, endY, endZ;
	getCellCoordinates(rayStart, startX, startY, startZ);
	getCellCoordinates(rayEnd, endX, endY, endZ);

	// 範囲をクランプ
	startX = (std::max)(0, (std::min)(gridSizeX - 1, startX));
	startY = (std::max)(0, (std::min)(gridSizeY - 1, startY));
	startZ = (std::max)(0, (std::min)(gridSizeZ - 1, startZ));
	endX = (std::max)(0, (std::min)(gridSizeX - 1, endX));
	endY = (std::max)(0, (std::min)(gridSizeY - 1, endY));
	endZ = (std::max)(0, (std::min)(gridSizeZ - 1, endZ));

	// 簡単な実装：開始点と終了点の間のすべてのセルを含める
	int minX = (std::min)(startX, endX);
	int maxX = (std::max)(startX, endX);
	int minY = (std::min)(startY, endY);
	int maxY = (std::max)(startY, endY);
	int minZ = (std::min)(startZ, endZ);
	int maxZ = (std::max)(startZ, endZ);

	for (int x = minX; x <= maxX; ++x)
	{
		for (int y = minY; y <= maxY; ++y)
		{
			for (int z = minZ; z <= maxZ; ++z)
			{
				int cellIndex = getCellIndex(x, y, z);
				if (cellIndex >= 0 && cellIndex < spatialCells.size())
				{
					cells.push_back(cellIndex);
				}
			}
		}
	}

	return cells;
}
