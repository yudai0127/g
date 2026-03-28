#pragma once
#include <DirectXMath.h>
#include <DirectXCollision.h>
#include <vector>
#include "Graphics/SkinnedMesh.h"
#include "Graphics/gltf_model.h"



struct HitResult
{
    DirectX::XMFLOAT3 position = { 0,0,0 }; // レイとポリゴンの交点
    DirectX::XMFLOAT3 normal = { 0,0,0 };//衝突したポリゴンの法線ベクトル
    float distance = 0.0f;// レイの始点から交点までの距離
    int materialIndex = -1;// 衝突したポリゴンのマテリアル番号
    DirectX::XMFLOAT3 rotation = { 0,0,0 };//回転量
};

struct CollisionMesh
{
    struct Triangle
    {
        DirectX::XMFLOAT3 positions[3];
        DirectX::XMFLOAT3 normal;
    };
    struct Area
    {
        DirectX::BoundingBox boundingBox;
        std::vector<int> triangleIndices;
    };

    std::vector<Triangle> triangles;
    std::vector<Area> areas;
};

class Collision
{
public:


    /// <summary>
    /// 球と球の交差判定
    /// </summary>
    /// <param name="positionA">球A</param>
    /// <param name="radiusA">半径A</param>
    /// <param name="positionB">球B</param>
    /// <param name="radiusB">半径B</param>
    /// <param name="outVec">衝突方向のベクトル（出力用）</param>
    /// <returns>true...衝突した</returns>
    static bool intersectSphererAndSphere(
        const DirectX::XMFLOAT3& positionA,
        float radiusA,
        const DirectX::XMFLOAT3& positionB,
        float radiusB,
        DirectX::XMFLOAT3& outVec);

    /// <summary>
/// 円柱と円柱の交差判定
/// </summary>
/// <param name="positionA">位置A</param>
/// <param name="radiusA">半径A</param>
/// <param name="heightA">高さA</param>
/// <param name="positionB">位置B</param>
/// <param name="radiusB">半径B</param>
/// <param name="heightB">高さB</param>
/// <param name="outVec">衝突方向のベクトル（出力用）</param>
/// <returns>true...衝突した</returns>
    static bool intersectCylinderAndCylinder(
        const DirectX::XMFLOAT3& positionA,
        float radiusA,
        float heightA,
        const DirectX::XMFLOAT3& positionB,
        float radiusB,
        float heightB,
        DirectX::XMFLOAT3& outVec);

/// <summary>
/// 球と円柱の交差反映
/// </summary>
/// <param name="positionA">球の位置</param>
/// <param name="radiusA">球の半径</param>
/// <param name="positionB">円柱の位置</param>
/// <param name="radiusB">円柱の半径</param>
/// <param name="heightB">円柱の高さ</param>
/// <param name="outVec">衝突方向のベクトル（出力用）</param>
/// <returns>true...衝突した</returns>
    static bool intersectSphereAndCylinder(
        const DirectX::XMFLOAT3& positionA,
        float radiusA,
        const DirectX::XMFLOAT3& positionB,
        float radiusB,
        float heightB,
        DirectX::XMFLOAT3& outVec);

    /// <summary>
    /// レイとモデルの交差判定
    /// </summary>
    /// <param name="start">レイの始点</param>
    /// <param name="end">レイの終点</param>
    /// <param name="model">モデル</param>
    /// <param name="result">ヒット結果</param>
    /// <returns>true...衝突した</returns>
    static bool intersectRayAndModel(
        const DirectX::XMFLOAT3& start,
        const DirectX::XMFLOAT3& end,
        const SkinnedMesh* model,
        HitResult& result);

    /// <summary>
   /// メッシュデータから空間分割コリジョンメッシュを構築
   /// </summary>
   /// <param name="model">スキンドメッシュモデル</param>
   /// <param name="collisionMesh">作成するコリジョンメッシュ</param>
   /// <param name="cellSize">XZ平面上のセルサイズ</param>
    static void buildSpaceDivisionCollisionMesh(
        const SkinnedMesh* model,
        CollisionMesh& collisionMesh,
        float cellSize = 4.0f);

    

    /// <summary>
    /// 空間分割を利用したレイキャスト
    /// </summary>
    /// <param name="start">レイの始点</param>
    /// <param name="end">レイの終点</param>
    /// <param name="collisionMesh">コリジョンメッシュ</param>
    /// <param name="hitPosition">衝突位置（出力）</param>
    /// <param name="hitNormal">衝突法線（出力）</param>
    /// <param name="worldTransform">ワールド変換行列</param>
    /// <param name="useSpaceDivision">空間分割を使用するか</param>
    /// <returns>true...衝突した</returns>
    static bool intersectRayAndCollisionMesh(
        const DirectX::XMFLOAT3& start,
        const DirectX::XMFLOAT3& end,
        const CollisionMesh& collisionMesh,
        DirectX::XMFLOAT3& hitPosition,
        DirectX::XMFLOAT3& hitNormal,
        const DirectX::XMFLOAT4X4& worldTransform = { 1,0,0,0, 0,1,0,0, 0,0,1,0, 0,0,0,1 },
        bool useSpaceDivision = true);

    /// <summary>
    /// 空間分割を利用したレイキャスト（ヒット結果詳細版）
    /// </summary>
    /// <param name="start">レイの始点</param>
    /// <param name="end">レイの終点</param>
    /// <param name="collisionMesh">コリジョンメッシュ</param>
    /// <param name="result">ヒット結果</param>
    /// <param name="worldTransform">ワールド変換行列</param>
    /// <param name="useSpaceDivision">空間分割を使用するか</param>
    /// <returns>true...衝突した</returns>
    static bool intersectRayAndCollisionMesh(
        const DirectX::XMFLOAT3& start,
        const DirectX::XMFLOAT3& end,
        const CollisionMesh& collisionMesh,
        HitResult& result,
        const DirectX::XMFLOAT4X4& worldTransform = { 1,0,0,0, 0,1,0,0, 0,0,1,0, 0,0,0,1 },
        bool useSpaceDivision = true);

    /// <summary>
        /// レイと glTF モデルの交差判定
        /// </summary>
        /// <param name="start">レイの始点</param>
        /// <param name="end">レイの終点</param>
        /// <param name="model">glTF モデル</param>
        /// <param name="result">ヒット結果</param>
        /// <param name="worldTransform">ワールド変換行列</param>
        /// <returns>true...衝突した</returns>
    static bool intersectRayAndGltfModel(
        const DirectX::XMFLOAT3& start,
        const DirectX::XMFLOAT3& end,
        const gltf_model* model,
        HitResult& result,
        const DirectX::XMFLOAT4X4& worldTransform = { 1,0,0,0, 0,1,0,0, 0,0,1,0, 0,0,0,1 });

    /// <summary>
    /// glTF モデルから空間分割コリジョンメッシュを構築
    /// </summary>
    /// <param name="model">glTF モデル</param>
    /// <param name="collisionMesh">作成するコリジョンメッシュ</param>
    /// <param name="cellSize">XZ平面上のセルサイズ</param>
    static void buildSpaceDivisionCollisionMeshFromGltf(
        const gltf_model* model,
        CollisionMesh& collisionMesh,
        float cellSize = 4.0f);
};





