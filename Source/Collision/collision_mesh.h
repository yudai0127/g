
#pragma once
#include <d3d11.h>
#include <directxmath.h>

#include <vector>
#include <string>

class collision_mesh
{
public:
	struct mesh
	{
		std::string name;
		struct subset
		{
			std::string material_name;
			std::vector<DirectX::XMFLOAT3> positions;
		};
		std::vector<subset> subsets;
		DirectX::XMFLOAT3 bounding_box[2]
		{
			{ +D3D11_FLOAT32_MAX, +D3D11_FLOAT32_MAX, +D3D11_FLOAT32_MAX },
			{ -D3D11_FLOAT32_MAX, -D3D11_FLOAT32_MAX, -D3D11_FLOAT32_MAX }
		};
	};
	std::vector<mesh> meshes;

	// 空間分割用の構造体
	struct Triangle
	{
		DirectX::XMFLOAT3 positions[3];
		DirectX::XMFLOAT3 normal;
		std::string mesh_name;
		std::string material_name;
	};

	struct SpatialCell
	{
		DirectX::XMFLOAT3 min_bounds;
		DirectX::XMFLOAT3 max_bounds;
		std::vector<int> triangle_indices; // triangles配列へのインデックス
	};

	collision_mesh(ID3D11Device* device, const std::string& filename, bool triangulate = false);

	// The coordinate system of all function arguments is world space.
	bool raycast(_In_ DirectX::XMFLOAT3 ray_position, _In_ DirectX::XMFLOAT3 ray_direction, _In_ const DirectX::XMFLOAT4X4& transform, _Out_ DirectX::XMFLOAT3& intersection_position, _Out_ DirectX::XMFLOAT3& intersection_normal,
		_Out_ std::string& intersection_mesh, _Out_ std::string& intersection_material, _In_ float ray_length_limit = 1.0e+7f, _In_ bool skip_if = false/*Once the first intersection is found, the process is interrupted.*/) const;

	// 空間分割を使用したレイキャスト
	bool spatialRaycast(_In_ DirectX::XMFLOAT3 ray_position, _In_ DirectX::XMFLOAT3 ray_direction, _In_ const DirectX::XMFLOAT4X4& transform, _Out_ DirectX::XMFLOAT3& intersection_position, _Out_ DirectX::XMFLOAT3& intersection_normal,
		_Out_ std::string& intersection_mesh, _Out_ std::string& intersection_material, _In_ float ray_length_limit = 1.0e+7f, _In_ bool skip_if = false) const;

	// 空間分割を構築
	void buildSpatialPartition(float cellSize = 4.0f);

	// 空間分割の使用を設定
	void setUseSpatialPartition(bool use) { useSpatialPartition = use; }
	bool getUseSpatialPartition() const { return useSpatialPartition; }

private:
	// 空間分割用データ
	std::vector<Triangle> triangles;
	std::vector<SpatialCell> spatialCells;
	DirectX::XMFLOAT3 worldMin = { FLT_MAX, FLT_MAX, FLT_MAX };
	DirectX::XMFLOAT3 worldMax = { -FLT_MAX, -FLT_MAX, -FLT_MAX };
	float cellSize = 4.0f;
	int gridSizeX = 0, gridSizeY = 0, gridSizeZ = 0;
	bool useSpatialPartition = false;
	bool spatialPartitionBuilt = false;

	// ヘルパー関数
	int getCellIndex(int x, int y, int z) const;
	void getCellCoordinates(const DirectX::XMFLOAT3& position, int& x, int& y, int& z) const;
	bool rayIntersectsTriangle(const DirectX::XMFLOAT3& rayOrigin, const DirectX::XMFLOAT3& rayDirection,
		const Triangle& triangle, float& t, DirectX::XMFLOAT3& intersectionPoint) const;
	std::vector<int> getIntersectingCells(const DirectX::XMFLOAT3& rayStart, const DirectX::XMFLOAT3& rayEnd) const;
};
