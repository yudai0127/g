#include "Collision.h"



/// <summary>
/// 球と球の交差判定
/// </summary>
/// <param name="positionA">球A</param>
/// <param name="radiusA">半径A</param>
/// <param name="positionB">球B</param>
/// <param name="radiusB">半径B</param>
/// <param name="outVec">衝突方向のベクトル（出力用）</param>
/// <returns>true...衝突した</returns>
bool Collision::intersectSphererAndSphere(const DirectX::XMFLOAT3& positionA, float radiusA, const DirectX::XMFLOAT3& positionB, float radiusB, DirectX::XMFLOAT3& outVec)
{
    DirectX::XMVECTOR posA = DirectX::XMLoadFloat3(&positionA);
    DirectX::XMVECTOR posB = DirectX::XMLoadFloat3(&positionB);

    // ２点間の位置ベクトル引く
    DirectX::XMVECTOR vec = DirectX::XMVectorSubtract(posB, posA);

    //単一の長さを計算
    DirectX::XMVECTOR length = DirectX::XMVector3Length(vec);

    //float型に変換
    float len;
    DirectX::XMStoreFloat(&len, length);

    //距離判定
    float range = radiusA + radiusB;
    if (len > range)
    {
        return false;
    }

    //衝突していたら衝突方向のベクトルを設定
    vec = DirectX::XMVector3Normalize(vec);
    DirectX::XMStoreFloat3(&outVec, vec);


    return true;
}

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
bool Collision::intersectCylinderAndCylinder(const DirectX::XMFLOAT3& positionA, float radiusA, float heightA, const DirectX::XMFLOAT3& positionB, float radiusB, float heightB, DirectX::XMFLOAT3& outVec)
{
    // A の足もとが B の頭より上なら衝突していない
    if (positionA.y > positionB.y + heightB)
    {
        return false;
    }

    // A の頭が B の足もとより下なら衝突していない
    if (positionA.y + heightA < positionB.y)
    {
        return false;
    }

    // XZ 平面での範囲チェック
    float vx = positionB.x - positionA.x;
    float vz = positionB.z - positionA.z;
    float range = radiusA + radiusB;
    float distXZ = sqrtf(vx * vx + vz * vz);
    if (distXZ > range)
    {
        return false;
    }

    // 衝突方向のベクトル
    outVec.x = vx / distXZ;
    outVec.y = 0.0f;
    outVec.z = vz / distXZ;

    return true;
}

bool Collision::intersectSphereAndCylinder(const DirectX::XMFLOAT3& positionA, 
    float radiusA, 
    const DirectX::XMFLOAT3& positionB, 
    float radiusB, 
    float heightB, 
    DirectX::XMFLOAT3& outVec)
{

    // A（球）の足もとが B（円柱）の頭より上なら衝突していない
    if (positionA.y - radiusA > positionB.y + heightB)
    {
        return false;
    }

    // A（球）の頭が B（円柱）の足もとより下なら衝突していない
    if (positionA.y + radiusA < positionB.y)
    {
        return false;
    }

    // XZ 平面での範囲チェック
    float vx = positionB.x - positionA.x;
    float vz = positionB.z - positionA.z;
    float range = radiusA + radiusB;
    float distXZ = sqrtf(vx * vx + vz * vz);
    if (distXZ > range)
    {
        return false;
    }

    // 衝突方向のベクトル
    outVec.x = vx / distXZ;
    outVec.y = 0.0f;
    outVec.z = vz / distXZ;
    
    return true;
}




bool Collision::intersectRayAndModel(
    const DirectX::XMFLOAT3& start,
    const DirectX::XMFLOAT3& end,
    const SkinnedMesh* model,
    HitResult& result)

{
    // ワールド空間上でのレイの始点
    DirectX::XMVECTOR worldRayStartVec = DirectX::XMLoadFloat3(&start);
    // ワールド空間上でのレイの終点
    DirectX::XMVECTOR worldRayEndVec = DirectX::XMLoadFloat3(&end);
    // ワールド空間上でのレイの始点から終点までのベクトル
    DirectX::XMVECTOR worldRayVec = DirectX::XMVectorSubtract(worldRayEndVec, worldRayStartVec);
    // ワールド空間上でのレイの長さ
    DirectX::XMVECTOR worldRayLength = DirectX::XMVector3Length(worldRayVec);
    DirectX::XMStoreFloat(&result.distance, worldRayLength);

    // true...衝突した
    bool hit = false;
    for (const SkinnedMesh::mesh& mesh : model->meshes)
    {
        // レイをワールド空間からローカル空間へ変換
        DirectX::XMMATRIX worldTransformMat = DirectX::XMLoadFloat4x4(&mesh.default_global_transform);
        DirectX::XMMATRIX inverseWorldTransformMat = DirectX::XMMatrixInverse(nullptr, worldTransformMat);

        // ローカル空間上でのレイの始点
        DirectX::XMVECTOR localRayStartVec = DirectX::XMVector3TransformCoord(worldRayStartVec, inverseWorldTransformMat);
        // ローカル空間上でのレイの終点
        DirectX::XMVECTOR localRayEndVec = DirectX::XMVector3TransformCoord(worldRayEndVec, inverseWorldTransformMat);
        // ローカル空間上でのレイの始点から終点までのベクトル
        DirectX::XMVECTOR localRayVec = DirectX::XMVectorSubtract(localRayEndVec, localRayStartVec);
        // ローカル空間上でのレイの方向ベクトル
        DirectX::XMVECTOR localRayDirectVec = DirectX::XMVector3Normalize(localRayVec);
        // ローカル空間上でのレイの長さ
        DirectX::XMVECTOR localRayLengthVec = DirectX::XMVector3Length(localRayVec);
        float localRayLength;
        DirectX::XMStoreFloat(&localRayLength, localRayLengthVec);

        //　頂点データを取得
        const std::vector<SkinnedMesh::vertex>& vertices = mesh.vertices;
        const std::vector<UINT>& indices = mesh.indices;

        // 候補となる情報
        int materialIndex = -1;
        DirectX::XMVECTOR hitPosition;
        DirectX::XMVECTOR hitNormal;

        for (const SkinnedMesh::mesh::subset& subset : mesh.subsets)
        {
            for (UINT i = 0; i < subset.index_count; i += 3)
            {
                UINT index = subset.start_index_location + i;

                // 三角形の頂点の抽出
                const SkinnedMesh::vertex& a = vertices.at(indices.at(index));
                const SkinnedMesh::vertex& b = vertices.at(indices.at(index + 1));
                const SkinnedMesh::vertex& c = vertices.at(indices.at(index + 2));

                DirectX::XMVECTOR aVec = DirectX::XMLoadFloat3(&a.position);
                DirectX::XMVECTOR bVec = DirectX::XMLoadFloat3(&b.position);
                DirectX::XMVECTOR cVec = DirectX::XMLoadFloat3(&c.position);

                DirectX::XMVECTOR abVec = DirectX::XMVectorSubtract(bVec, aVec);
                DirectX::XMVECTOR bcVec = DirectX::XMVectorSubtract(cVec, bVec);
                DirectX::XMVECTOR caVec = DirectX::XMVectorSubtract(aVec, cVec);

                // 三角形の法線を計算
                DirectX::XMVECTOR normalVec = DirectX::XMVector3Cross(abVec, bcVec);

                // レイの方向と面の方向をチェック（平面の表裏判定）
                DirectX::XMVECTOR dotVec = DirectX::XMVector3Dot(localRayDirectVec, normalVec);
                float dot;
                DirectX::XMStoreFloat(&dot, dotVec);
                if (dot >= 0)
                    continue;

                // レイの始点から交点までの長さを計算
                DirectX::XMVECTOR tmp = DirectX::XMVectorSubtract(aVec, localRayStartVec);
                float length = DirectX::XMVectorGetX(DirectX::XMVector3Dot(tmp, normalVec)) / dot;

                // 長さが 0 以下なら以降の処理は飛ばす
                if (length < 0.0f)
                    continue;

                // 交点までの距離が今までに計算した最近距離より大きい時はスキップ
                if (length > localRayLength)
                    continue;

                // レイと平面の交点を計算
                DirectX::XMVECTOR hitPosVec = DirectX::XMVectorAdd(localRayStartVec, DirectX::XMVectorScale(localRayDirectVec, length));

                // 交点が三角形の内側にあるかどうか判定

                   // 交点から点 A までのベクトル
                DirectX::XMVECTOR paVec = DirectX::XMVectorSubtract(aVec, hitPosVec);
                // 交点から点 A までのベクトルと点A点Bのベクトルの外積
                DirectX::XMVECTOR crossVec1 = DirectX::XMVector3Cross(paVec, abVec);
                // 外積と法線の向きをチェック
                DirectX::XMVECTOR dotVec1 = DirectX::XMVector3Dot(crossVec1, normalVec);
                float dot1;
                DirectX::XMStoreFloat(&dot1, dotVec1);
                if (dot1 < 0.0f)
                    continue;

                // 交点から点 B までのベクトル
                DirectX::XMVECTOR pbVec = DirectX::XMVectorSubtract(bVec, hitPosVec);
                // 交点から点 B までのベクトルと点B点Cのベクトルの外積
                DirectX::XMVECTOR crossVec2 = DirectX::XMVector3Cross(pbVec, bcVec);
                // 外積と法線の向きをチェック
                DirectX::XMVECTOR dotVec2 = DirectX::XMVector3Dot(crossVec2, normalVec);
                float dot2;
                DirectX::XMStoreFloat(&dot2, dotVec2);
                if (dot2 < 0.0f)
                    continue;

                // 交点から点 C までのベクトル
                DirectX::XMVECTOR pcVec = DirectX::XMVectorSubtract(cVec, hitPosVec);
                // 交点から点 C までのベクトルと点C点Aのベクトルの外積
                DirectX::XMVECTOR crossVec3 = DirectX::XMVector3Cross(pcVec, caVec);
                // 外積と法線の向きをチェック
                DirectX::XMVECTOR dotVec3 = DirectX::XMVector3Dot(crossVec3, normalVec);
                float dot3;
                DirectX::XMStoreFloat(&dot3, dotVec3);
                if (dot3 < 0.0f)
                    continue;

                // 最近距離を更新
                localRayLength = length;

                // マテリアル番号を更新
                materialIndex = subset.material_unique_id;

                // 交点と法線を更新
                hitPosition = hitPosVec;
                hitNormal = normalVec;
            }

        }
        if (materialIndex >= 0)
        {
            // 交点座標をローカル空間からワールド空間へ変換
            DirectX::XMVECTOR worldPositionVec = DirectX::XMVector3TransformCoord(hitPosition, worldTransformMat);
            // ワールド空間上でのレイの始点から交点までのベクトル
            DirectX::XMVECTOR worldVec = DirectX::XMVectorSubtract(worldPositionVec, worldRayStartVec);
            // ワールド空間上でのレイの視点から交点までの長さ
            DirectX::XMVECTOR worldLengthVec = DirectX::XMVector3Length(worldVec);
            float distance;
            DirectX::XMStoreFloat(&distance, worldLengthVec);

            // ヒット結果情報保存
            if (result.distance > distance)
            {
                // ヒット時の面の法線をローカル空間からワールド空間へ変換
                DirectX::XMVECTOR worldNormal = DirectX::XMVector3TransformNormal(hitNormal, worldTransformMat);

                result.distance = distance;
                result.materialIndex = materialIndex;
                DirectX::XMStoreFloat3(&result.position, worldPositionVec);
                DirectX::XMStoreFloat3(&result.normal, DirectX::XMVector3Normalize(worldNormal));
                hit = true;
            }
        }

    }
    return hit;
}

void Collision::buildSpaceDivisionCollisionMesh(
    const SkinnedMesh* model,
    CollisionMesh& collisionMesh,
    float cellSize)
{
    // 既存の空間分割データをクリア
    collisionMesh.triangles.clear();
    collisionMesh.areas.clear();

    // モデル全体のAABBを計算するための変数
    DirectX::XMVECTOR volumeMin = DirectX::XMVectorReplicate(FLT_MAX);
    DirectX::XMVECTOR volumeMax = DirectX::XMVectorReplicate(-FLT_MAX);

    // 三角形データの作成
    for (const SkinnedMesh::mesh& mesh : model->meshes)
    {
        DirectX::XMMATRIX worldTransform = DirectX::XMLoadFloat4x4(&mesh.default_global_transform);

        for (size_t i = 0; i < mesh.indices.size(); i += 3)
        {
            // 三つの頂点データを取得
            uint32_t a = mesh.indices.at(i + 0);
            uint32_t b = mesh.indices.at(i + 1);
            uint32_t c = mesh.indices.at(i + 2);

            if (a >= mesh.vertices.size() || b >= mesh.vertices.size() || c >= mesh.vertices.size())
                continue;

            DirectX::XMVECTOR A = DirectX::XMLoadFloat3(&mesh.vertices.at(a).position);
            DirectX::XMVECTOR B = DirectX::XMLoadFloat3(&mesh.vertices.at(b).position);
            DirectX::XMVECTOR C = DirectX::XMLoadFloat3(&mesh.vertices.at(c).position);
            A = DirectX::XMVector3Transform(A, worldTransform);
            B = DirectX::XMVector3Transform(B, worldTransform);
            C = DirectX::XMVector3Transform(C, worldTransform);

            // 法線ベクトルを計算
            DirectX::XMVECTOR N = DirectX::XMVector3Cross(
                DirectX::XMVectorSubtract(B, A),
                DirectX::XMVectorSubtract(C, A)
            );

            // 面の法線が計算できない場合はスキップ
            if (DirectX::XMVector3Equal(N, DirectX::XMVectorZero()))
                continue;

            N = DirectX::XMVector3Normalize(N);

            // 三角形データを格納
            CollisionMesh::Triangle& triangle = collisionMesh.triangles.emplace_back();
            DirectX::XMStoreFloat3(&triangle.positions[0], A);
            DirectX::XMStoreFloat3(&triangle.positions[1], B);
            DirectX::XMStoreFloat3(&triangle.positions[2], C);
            DirectX::XMStoreFloat3(&triangle.normal, N);

            // モデル全体のAABBを計算
            volumeMin = DirectX::XMVectorMin(volumeMin, A);
            volumeMin = DirectX::XMVectorMin(volumeMin, B);
            volumeMin = DirectX::XMVectorMin(volumeMin, C);
            volumeMax = DirectX::XMVectorMax(volumeMax, A);
            volumeMax = DirectX::XMVectorMax(volumeMax, B);
            volumeMax = DirectX::XMVectorMax(volumeMax, C);
        }
    }

    // モデル全体のAABB
    DirectX::XMFLOAT3 volumeMinFloat, volumeMaxFloat;
    DirectX::XMStoreFloat3(&volumeMinFloat, volumeMin);
    DirectX::XMStoreFloat3(&volumeMaxFloat, volumeMax);

    // モデル全体のAABBからXZ平面に指定のサイズで分割されたコリジョンエリアを作成
    for (float x = volumeMinFloat.x; x < volumeMaxFloat.x; x += cellSize)
    {
        for (float z = volumeMinFloat.z; z < volumeMaxFloat.z; z += cellSize)
        {
            // AABBを計算
            CollisionMesh::Area& area = collisionMesh.areas.emplace_back();

            // XZ平面上の各グリッドのための境界ボックスを作成
            // セルの中心点を求める
            float centerX = x + (cellSize * 0.5f);
            float centerZ = z + (cellSize * 0.5f);

            // Y方向はモデル全体の境界を使用
            float centerY = (volumeMinFloat.y + volumeMaxFloat.y) * 0.5f;

            // バウンディングボックスの中心を設定
            area.boundingBox.Center = DirectX::XMFLOAT3(centerX, centerY, centerZ);

            // バウンディングボックスの各軸の半分サイズを設定
            area.boundingBox.Extents = DirectX::XMFLOAT3(
                cellSize * 0.5f,                                // X方向は分割サイズの半分
                (volumeMaxFloat.y - volumeMinFloat.y) * 0.5f,   // Y方向はモデルの高さ全体
                cellSize * 0.5f                                // Z方向は分割サイズの半分
            );

            // AABBに含まれる三角形を抽出
            for (int i = 0; i < collisionMesh.triangles.size(); i++)
            {
                const CollisionMesh::Triangle& triangle = collisionMesh.triangles[i];

                // 三角形の3つの頂点それぞれについて調べる
                DirectX::XMVECTOR V0 = DirectX::XMLoadFloat3(&triangle.positions[0]);
                DirectX::XMVECTOR V1 = DirectX::XMLoadFloat3(&triangle.positions[1]);
                DirectX::XMVECTOR V2 = DirectX::XMLoadFloat3(&triangle.positions[2]);

                // AABBと三角形の衝突判定を行う
                if (area.boundingBox.Intersects(V0, V1, V2))
                {
                    // 衝突する場合は、三角形インデックスをエリアに登録
                    area.triangleIndices.push_back(i);
                }
            }
        }
    }
}



bool Collision::intersectRayAndCollisionMesh(
    const DirectX::XMFLOAT3& start,
    const DirectX::XMFLOAT3& end,
    const CollisionMesh& collisionMesh,
    DirectX::XMFLOAT3& hitPosition,
    DirectX::XMFLOAT3& hitNormal,
    const DirectX::XMFLOAT4X4& worldTransform,
    bool useSpaceDivision)
{
    // コリジョンメッシュにデータがなければfalseを返す
    if (collisionMesh.triangles.empty())
        return false;

    bool hit = false;
    DirectX::XMVECTOR Start = DirectX::XMLoadFloat3(&start);
    DirectX::XMVECTOR End = DirectX::XMLoadFloat3(&end);
    DirectX::XMVECTOR Vec = DirectX::XMVectorSubtract(End, Start);

    // レイの長さを計算
    DirectX::XMVECTOR Length = DirectX::XMVector3Length(Vec);
    float distance = DirectX::XMVectorGetX(Length);

    // レイの長さがごく小さい場合は早期リターン
    if (distance < 0.0001f)
        return false;

    // 方向ベクトルを正規化（アサーション回避のため重要）
    DirectX::XMVECTOR Direction = DirectX::XMVectorDivide(Vec, Length);

    // ワールド変換行列
    DirectX::XMMATRIX worldMatrix = DirectX::XMLoadFloat4x4(&worldTransform);

    // 空間分割を使用せず、すべての三角形に対してレイキャスト
    if (!useSpaceDivision || collisionMesh.areas.empty())
    {
        for (const CollisionMesh::Triangle& triangle : collisionMesh.triangles)
        {
            // 三角形の各頂点をワールド変換
            DirectX::XMVECTOR A = DirectX::XMLoadFloat3(&triangle.positions[0]);
            DirectX::XMVECTOR B = DirectX::XMLoadFloat3(&triangle.positions[1]);
            DirectX::XMVECTOR C = DirectX::XMLoadFloat3(&triangle.positions[2]);
            A = DirectX::XMVector3Transform(A, worldMatrix);
            B = DirectX::XMVector3Transform(B, worldMatrix);
            C = DirectX::XMVector3Transform(C, worldMatrix);

            // 法線もワールド変換
            DirectX::XMVECTOR N = DirectX::XMLoadFloat3(&triangle.normal);
            N = DirectX::XMVector3TransformNormal(N, worldMatrix);
            N = DirectX::XMVector3Normalize(N);

            float dist = distance;
            if (DirectX::TriangleTests::Intersects(Start, Direction, A, B, C, dist))
            {
                if (dist < distance)
                {
                    distance = dist;
                    DirectX::XMStoreFloat3(&hitNormal, N);
                    hit = true;
                }
            }
        }
    }
    // 空間分割データを利用してレイキャストを高速化
    else
    {
        // レイに衝突する可能性のあるエリアを探す
        std::vector<int> potentialAreaIndices;
        for (int i = 0; i < collisionMesh.areas.size(); i++)
        {
            const CollisionMesh::Area& area = collisionMesh.areas[i];

            // エリアのバウンディングボックスをワールド変換
            DirectX::BoundingBox transformedBox;
            area.boundingBox.Transform(transformedBox, worldMatrix);

            float areaHitDistance = 0.0f;

            // バウンディングボックスとレイの衝突判定
            if (transformedBox.Intersects(Start, Direction, areaHitDistance) &&
                areaHitDistance <= distance)
            {
                potentialAreaIndices.push_back(i);
            }
        }

        // 衝突する可能性のあるエリア内の三角形についてテスト
        for (int areaIndex : potentialAreaIndices)
        {
            const CollisionMesh::Area& area = collisionMesh.areas[areaIndex];

            // そのエリアに含まれる三角形をテスト
            for (int triangleIndex : area.triangleIndices)
            {
                const CollisionMesh::Triangle& triangle = collisionMesh.triangles[triangleIndex];

                // 三角形の各頂点をワールド変換
                DirectX::XMVECTOR A = DirectX::XMLoadFloat3(&triangle.positions[0]);
                DirectX::XMVECTOR B = DirectX::XMLoadFloat3(&triangle.positions[1]);
                DirectX::XMVECTOR C = DirectX::XMLoadFloat3(&triangle.positions[2]);
                A = DirectX::XMVector3Transform(A, worldMatrix);
                B = DirectX::XMVector3Transform(B, worldMatrix);
                C = DirectX::XMVector3Transform(C, worldMatrix);

                // 法線もワールド変換
                DirectX::XMVECTOR N = DirectX::XMLoadFloat3(&triangle.normal);
                N = DirectX::XMVector3TransformNormal(N, worldMatrix);
                N = DirectX::XMVector3Normalize(N);

                float dist = distance;
                if (DirectX::TriangleTests::Intersects(Start, Direction, A, B, C, dist))
                {
                    if (dist < distance)
                    {
                        distance = dist;
                        DirectX::XMStoreFloat3(&hitNormal, N);
                        hit = true;
                    }
                }
            }
        }
    }

    // 衝突点を計算
    if (hit)
    {
        DirectX::XMVECTOR HitPosition = DirectX::XMVectorAdd(Start, DirectX::XMVectorScale(Direction, distance));
        DirectX::XMStoreFloat3(&hitPosition, HitPosition);
    }

    return hit;
}

bool Collision::intersectRayAndCollisionMesh(
    const DirectX::XMFLOAT3& start,
    const DirectX::XMFLOAT3& end,
    const CollisionMesh& collisionMesh,
    HitResult& result,
    const DirectX::XMFLOAT4X4& worldTransform,
    bool useSpaceDivision)
{
    // コリジョンメッシュにデータがなければfalseを返す
    if (collisionMesh.triangles.empty())
        return false;

    bool hit = false;
    DirectX::XMVECTOR Start = DirectX::XMLoadFloat3(&start);
    DirectX::XMVECTOR End = DirectX::XMLoadFloat3(&end);
    DirectX::XMVECTOR Vec = DirectX::XMVectorSubtract(End, Start);

    // レイの長さを計算
    DirectX::XMVECTOR Length = DirectX::XMVector3Length(Vec);
    float distance = DirectX::XMVectorGetX(Length);

    // レイの長さがごく小さい場合は早期リターン
    if (distance < 0.0001f)
    {
        result.distance = 0.0f;
        return false;
    }

    // 方向ベクトルを正規化（アサーション回避のため重要）
    DirectX::XMVECTOR Direction = DirectX::XMVectorDivide(Vec, Length);

    result.distance = distance;

    // ワールド変換行列
    DirectX::XMMATRIX worldMatrix = DirectX::XMLoadFloat4x4(&worldTransform);

    // 空間分割を使用せず、すべての三角形に対してレイキャスト
    if (!useSpaceDivision || collisionMesh.areas.empty())
    {
        for (const CollisionMesh::Triangle& triangle : collisionMesh.triangles)
        {
            // 三角形の各頂点をワールド変換
            DirectX::XMVECTOR A = DirectX::XMLoadFloat3(&triangle.positions[0]);
            DirectX::XMVECTOR B = DirectX::XMLoadFloat3(&triangle.positions[1]);
            DirectX::XMVECTOR C = DirectX::XMLoadFloat3(&triangle.positions[2]);
            A = DirectX::XMVector3Transform(A, worldMatrix);
            B = DirectX::XMVector3Transform(B, worldMatrix);
            C = DirectX::XMVector3Transform(C, worldMatrix);

            // 法線もワールド変換
            DirectX::XMVECTOR N = DirectX::XMLoadFloat3(&triangle.normal);
            N = DirectX::XMVector3TransformNormal(N, worldMatrix);
            N = DirectX::XMVector3Normalize(N);

            float dist = distance;
            if (DirectX::TriangleTests::Intersects(Start, Direction, A, B, C, dist))
            {
                if (dist < result.distance)
                {
                    result.distance = dist;
                    DirectX::XMStoreFloat3(&result.normal, N);
                    DirectX::XMVECTOR HitPos = DirectX::XMVectorAdd(Start, DirectX::XMVectorScale(Direction, dist));
                    DirectX::XMStoreFloat3(&result.position, HitPos);
                    hit = true;
                }
            }
        }
    }
    // 空間分割データを利用してレイキャストを高速化
    else
    {
        // レイに衝突する可能性のあるエリアを探す
        std::vector<int> potentialAreaIndices;
        for (int i = 0; i < collisionMesh.areas.size(); i++)
        {
            const CollisionMesh::Area& area = collisionMesh.areas[i];

            // エリアのバウンディングボックスをワールド変換
            DirectX::BoundingBox transformedBox;
            area.boundingBox.Transform(transformedBox, worldMatrix);

            float areaHitDistance = 0.0f;

            // バウンディングボックスとレイの衝突判定
            if (transformedBox.Intersects(Start, Direction, areaHitDistance) &&
                areaHitDistance <= result.distance)
            {
                potentialAreaIndices.push_back(i);
            }
        }

        // 衝突する可能性のあるエリア内の三角形についてテスト
        for (int areaIndex : potentialAreaIndices)
        {
            const CollisionMesh::Area& area = collisionMesh.areas[areaIndex];

            // そのエリアに含まれる三角形をテスト
            for (int triangleIndex : area.triangleIndices)
            {
                const CollisionMesh::Triangle& triangle = collisionMesh.triangles[triangleIndex];

                // 三角形の各頂点をワールド変換
                DirectX::XMVECTOR A = DirectX::XMLoadFloat3(&triangle.positions[0]);
                DirectX::XMVECTOR B = DirectX::XMLoadFloat3(&triangle.positions[1]);
                DirectX::XMVECTOR C = DirectX::XMLoadFloat3(&triangle.positions[2]);
                A = DirectX::XMVector3Transform(A, worldMatrix);
                B = DirectX::XMVector3Transform(B, worldMatrix);
                C = DirectX::XMVector3Transform(C, worldMatrix);

                // 法線もワールド変換
                DirectX::XMVECTOR N = DirectX::XMLoadFloat3(&triangle.normal);
                N = DirectX::XMVector3TransformNormal(N, worldMatrix);
                N = DirectX::XMVector3Normalize(N);

                float dist = distance;
                if (DirectX::TriangleTests::Intersects(Start, Direction, A, B, C, dist))
                {
                    if (dist < result.distance)
                    {
                        result.distance = dist;
                        DirectX::XMStoreFloat3(&result.normal, N);
                        DirectX::XMVECTOR HitPos = DirectX::XMVectorAdd(Start, DirectX::XMVectorScale(Direction, dist));
                        DirectX::XMStoreFloat3(&result.position, HitPos);
                        hit = true;
                    }
                }
            }
        }
    }

    return hit;
}

/// <summary>
/// レイと glTF モデルの交差判定
/// </summary>
bool Collision::intersectRayAndGltfModel(
    const DirectX::XMFLOAT3& start,
    const DirectX::XMFLOAT3& end,
    const gltf_model* model,
    HitResult& result,
    const DirectX::XMFLOAT4X4& worldTransform)
{
    // ワールド空間上でのレイの始点
    DirectX::XMVECTOR worldRayStartVec = DirectX::XMLoadFloat3(&start);
    // ワールド空間上でのレイの終点
    DirectX::XMVECTOR worldRayEndVec = DirectX::XMLoadFloat3(&end);
    // ワールド空間上でのレイの始点から終点までのベクトル
    DirectX::XMVECTOR worldRayVec = DirectX::XMVectorSubtract(worldRayEndVec, worldRayStartVec);
    // ワールド空間上でのレイの長さ
    DirectX::XMVECTOR worldRayLength = DirectX::XMVector3Length(worldRayVec);
    DirectX::XMStoreFloat(&result.distance, worldRayLength);

    bool hit = false;

    // メッシュの処理
    for (const gltf_model::mesh& mesh : model->meshes)
    {
        for (const gltf_model::mesh::primitive& primitive : mesh.primitives)
        {
            // レイをワールド空間からローカル空間へ変換
            DirectX::XMMATRIX worldTransformMat = DirectX::XMLoadFloat4x4(&worldTransform);
            DirectX::XMMATRIX inverseWorldTransformMat = DirectX::XMMatrixInverse(nullptr, worldTransformMat);

            // ローカル空間上でのレイの始点
            DirectX::XMVECTOR localRayStartVec = DirectX::XMVector3TransformCoord(worldRayStartVec, inverseWorldTransformMat);
            // ローカル空間上でのレイの終点
            DirectX::XMVECTOR localRayEndVec = DirectX::XMVector3TransformCoord(worldRayEndVec, inverseWorldTransformMat);
            // ローカル空間上でのレイの始点から終点までのベクトル
            DirectX::XMVECTOR localRayVec = DirectX::XMVectorSubtract(localRayEndVec, localRayStartVec);
            // ローカル空間上でのレイの方向ベクトル
            DirectX::XMVECTOR localRayDirectVec = DirectX::XMVector3Normalize(localRayVec);
            // ローカル空間上でのレイの長さ
            DirectX::XMVECTOR localRayLengthVec = DirectX::XMVector3Length(localRayVec);
            float localRayLength;
            DirectX::XMStoreFloat(&localRayLength, localRayLengthVec);

            // 頂点データを取得
            const std::vector<gltf_model::mesh::vertex>& vertices = primitive.cached_vertices;
            const std::vector<unsigned char>& indices = primitive.cached_indices;

            // インデックスのフォーマットを確認
            size_t indexStride = 0;
            if (primitive.index_buffer_view.format == DXGI_FORMAT_R16_UINT)
            {
                indexStride = 2;
            }
            else if (primitive.index_buffer_view.format == DXGI_FORMAT_R32_UINT)
            {
                indexStride = 4;
            }
            else
            {
                continue; // サポートされていないフォーマット
            }

            // 候補となる情報
            int materialIndex = primitive.material;
            DirectX::XMVECTOR hitPosition;
            DirectX::XMVECTOR hitNormal;

            // 三角形の処理
            for (size_t i = 0; i < indices.size(); i += indexStride * 3)
            {
                // インデックスを取得
                uint32_t index0, index1, index2;
                if (indexStride == 2)
                {
                    const uint16_t* indexPtr = reinterpret_cast<const uint16_t*>(indices.data() + i);
                    index0 = indexPtr[0];
                    index1 = indexPtr[1];
                    index2 = indexPtr[2];
                }
                else
                {
                    const uint32_t* indexPtr = reinterpret_cast<const uint32_t*>(indices.data() + i);
                    index0 = indexPtr[0];
                    index1 = indexPtr[1];
                    index2 = indexPtr[2];
                }

                // 範囲チェック
                if (index0 >= vertices.size() || index1 >= vertices.size() || index2 >= vertices.size())
                    continue;

                // 三角形の頂点の抽出
                const gltf_model::mesh::vertex& a = vertices[index0];
                const gltf_model::mesh::vertex& b = vertices[index1];
                const gltf_model::mesh::vertex& c = vertices[index2];

                DirectX::XMVECTOR aVec = DirectX::XMLoadFloat3(&a.position);
                DirectX::XMVECTOR bVec = DirectX::XMLoadFloat3(&b.position);
                DirectX::XMVECTOR cVec = DirectX::XMLoadFloat3(&c.position);

                DirectX::XMVECTOR abVec = DirectX::XMVectorSubtract(bVec, aVec);
                DirectX::XMVECTOR bcVec = DirectX::XMVectorSubtract(cVec, bVec);
                DirectX::XMVECTOR caVec = DirectX::XMVectorSubtract(aVec, cVec);

                // 三角形の法線を計算
                DirectX::XMVECTOR normalVec = DirectX::XMVector3Cross(abVec, bcVec);

                // レイの方向と面の方向をチェック（平面の表裏判定）
                DirectX::XMVECTOR dotVec = DirectX::XMVector3Dot(localRayDirectVec, normalVec);
                float dot;
                DirectX::XMStoreFloat(&dot, dotVec);
                if (dot >= 0)
                    continue;

                // レイの始点から交点までの長さを計算
                DirectX::XMVECTOR tmp = DirectX::XMVectorSubtract(aVec, localRayStartVec);
                float length = DirectX::XMVectorGetX(DirectX::XMVector3Dot(tmp, normalVec)) / dot;

                // 長さが 0 以下なら以降の処理は飛ばす
                if (length < 0.0f)
                    continue;

                // 交点までの距離が今までに計算した最近距離より大きい時はスキップ
                if (length > localRayLength)
                    continue;

                // レイと平面の交点を計算
                DirectX::XMVECTOR hitPosVec = DirectX::XMVectorAdd(localRayStartVec, DirectX::XMVectorScale(localRayDirectVec, length));

                // 交点が三角形の内側にあるかどうか判定

                // 交点から点 A までのベクトル
                DirectX::XMVECTOR paVec = DirectX::XMVectorSubtract(aVec, hitPosVec);
                // 交点から点 A までのベクトルと点A点Bのベクトルの外積
                DirectX::XMVECTOR crossVec1 = DirectX::XMVector3Cross(paVec, abVec);
                // 外積と法線の向きをチェック
                DirectX::XMVECTOR dotVec1 = DirectX::XMVector3Dot(crossVec1, normalVec);
                float dot1;
                DirectX::XMStoreFloat(&dot1, dotVec1);
                if (dot1 < 0.0f)
                    continue;

                // 交点から点 B までのベクトル
                DirectX::XMVECTOR pbVec = DirectX::XMVectorSubtract(bVec, hitPosVec);
                // 交点から点 B までのベクトルと点B点Cのベクトルの外積
                DirectX::XMVECTOR crossVec2 = DirectX::XMVector3Cross(pbVec, bcVec);
                // 外積と法線の向きをチェック
                DirectX::XMVECTOR dotVec2 = DirectX::XMVector3Dot(crossVec2, normalVec);
                float dot2;
                DirectX::XMStoreFloat(&dot2, dotVec2);
                if (dot2 < 0.0f)
                    continue;

                // 交点から点 C までのベクトル
                DirectX::XMVECTOR pcVec = DirectX::XMVectorSubtract(cVec, hitPosVec);
                // 交点から点 C までのベクトルと点C点Aのベクトルの外積
                DirectX::XMVECTOR crossVec3 = DirectX::XMVector3Cross(pcVec, caVec);
                // 外積と法線の向きをチェック
                DirectX::XMVECTOR dotVec3 = DirectX::XMVector3Dot(crossVec3, normalVec);
                float dot3;
                DirectX::XMStoreFloat(&dot3, dotVec3);
                if (dot3 < 0.0f)
                    continue;

                // 最近距離を更新
                localRayLength = length;

                // 交点と法線を更新
                hitPosition = hitPosVec;
                hitNormal = normalVec;

                // 交点座標をローカル空間からワールド空間へ変換
                DirectX::XMVECTOR worldPositionVec = DirectX::XMVector3TransformCoord(hitPosition, worldTransformMat);
                // ワールド空間上でのレイの始点から交点までのベクトル
                DirectX::XMVECTOR worldVec = DirectX::XMVectorSubtract(worldPositionVec, worldRayStartVec);
                // ワールド空間上でのレイの視点から交点までの長さ
                DirectX::XMVECTOR worldLengthVec = DirectX::XMVector3Length(worldVec);
                float distance;
                DirectX::XMStoreFloat(&distance, worldLengthVec);

                // ヒット結果情報保存
                if (result.distance > distance)
                {
                    // ヒット時の面の法線をローカル空間からワールド空間へ変換
                    DirectX::XMVECTOR worldNormal = DirectX::XMVector3TransformNormal(hitNormal, worldTransformMat);

                    result.distance = distance;
                    result.materialIndex = materialIndex;
                    DirectX::XMStoreFloat3(&result.position, worldPositionVec);
                    DirectX::XMStoreFloat3(&result.normal, DirectX::XMVector3Normalize(worldNormal));
                    hit = true;
                }
            }
        }
    }

    return hit;
}

/// <summary>
/// glTF モデルから空間分割コリジョンメッシュを構築
/// </summary>
void Collision::buildSpaceDivisionCollisionMeshFromGltf(
    const gltf_model* model,
    CollisionMesh& collisionMesh,
    float cellSize)
{
    // 既存の空間分割データをクリア
    collisionMesh.triangles.clear();
    collisionMesh.areas.clear();

    // モデル全体のAABBを計算するための変数
    DirectX::XMVECTOR volumeMin = DirectX::XMVectorReplicate(FLT_MAX);
    DirectX::XMVECTOR volumeMax = DirectX::XMVectorReplicate(-FLT_MAX);

    // 三角形データの作成
    for (const gltf_model::mesh& mesh : model->meshes)
    {
        for (const gltf_model::mesh::primitive& primitive : mesh.primitives)
        {
            const std::vector<gltf_model::mesh::vertex>& vertices = primitive.cached_vertices;
            const std::vector<unsigned char>& indices = primitive.cached_indices;

            // インデックスのフォーマットを確認
            size_t indexStride = 0;
            if (primitive.index_buffer_view.format == DXGI_FORMAT_R16_UINT)
            {
                indexStride = 2;
            }
            else if (primitive.index_buffer_view.format == DXGI_FORMAT_R32_UINT)
            {
                indexStride = 4;
            }
            else
            {
                continue; // サポートされていないフォーマット
            }

            // 三角形を処理
            for (size_t i = 0; i < indices.size(); i += indexStride * 3)
            {
                // インデックスを取得
                uint32_t index0, index1, index2;
                if (indexStride == 2)
                {
                    const uint16_t* indexPtr = reinterpret_cast<const uint16_t*>(indices.data() + i);
                    index0 = indexPtr[0];
                    index1 = indexPtr[1];
                    index2 = indexPtr[2];
                }
                else
                {
                    const uint32_t* indexPtr = reinterpret_cast<const uint32_t*>(indices.data() + i);
                    index0 = indexPtr[0];
                    index1 = indexPtr[1];
                    index2 = indexPtr[2];
                }

                // 範囲チェック
                if (index0 >= vertices.size() || index1 >= vertices.size() || index2 >= vertices.size())
                    continue;

                DirectX::XMVECTOR A = DirectX::XMLoadFloat3(&vertices[index0].position);
                DirectX::XMVECTOR B = DirectX::XMLoadFloat3(&vertices[index1].position);
                DirectX::XMVECTOR C = DirectX::XMLoadFloat3(&vertices[index2].position);

                // 法線ベクトルを計算
                DirectX::XMVECTOR N = DirectX::XMVector3Cross(
                    DirectX::XMVectorSubtract(B, A),
                    DirectX::XMVectorSubtract(C, A)
                );

                // 面の法線が計算できない場合はスキップ
                if (DirectX::XMVector3Equal(N, DirectX::XMVectorZero()))
                    continue;

                N = DirectX::XMVector3Normalize(N);

                // 三角形データを格納
                CollisionMesh::Triangle& triangle = collisionMesh.triangles.emplace_back();
                DirectX::XMStoreFloat3(&triangle.positions[0], A);
                DirectX::XMStoreFloat3(&triangle.positions[1], B);
                DirectX::XMStoreFloat3(&triangle.positions[2], C);
                DirectX::XMStoreFloat3(&triangle.normal, N);

                // モデル全体のAABBを計算
                volumeMin = DirectX::XMVectorMin(volumeMin, A);
                volumeMin = DirectX::XMVectorMin(volumeMin, B);
                volumeMin = DirectX::XMVectorMin(volumeMin, C);
                volumeMax = DirectX::XMVectorMax(volumeMax, A);
                volumeMax = DirectX::XMVectorMax(volumeMax, B);
                volumeMax = DirectX::XMVectorMax(volumeMax, C);
            }
        }
    }

    // モデル全体のAABB
    DirectX::XMFLOAT3 volumeMinFloat, volumeMaxFloat;
    DirectX::XMStoreFloat3(&volumeMinFloat, volumeMin);
    DirectX::XMStoreFloat3(&volumeMaxFloat, volumeMax);

    // モデル全体のAABBからXZ平面に指定のサイズで分割されたコリジョンエリアを作成
    for (float x = volumeMinFloat.x; x < volumeMaxFloat.x; x += cellSize)
    {
        for (float z = volumeMinFloat.z; z < volumeMaxFloat.z; z += cellSize)
        {
            // AABBを計算
            CollisionMesh::Area& area = collisionMesh.areas.emplace_back();

            // XZ平面上の各グリッドのための境界ボックスを作成
            // セルの中心点を求める
            float centerX = x + (cellSize * 0.5f);
            float centerZ = z + (cellSize * 0.5f);

            // Y方向はモデル全体の境界を使用
            float centerY = (volumeMinFloat.y + volumeMaxFloat.y) * 0.5f;

            // バウンディングボックスの中心を設定
            area.boundingBox.Center = DirectX::XMFLOAT3(centerX, centerY, centerZ);

            // バウンディングボックスの各軸の半分サイズを設定
            area.boundingBox.Extents = DirectX::XMFLOAT3(
                cellSize * 0.5f,                                // X方向は分割サイズの半分
                (volumeMaxFloat.y - volumeMinFloat.y) * 0.5f,   // Y方向はモデルの高さ全体
                cellSize * 0.5f                                // Z方向は分割サイズの半分
            );

            // AABBに含まれる三角形を抽出
            for (int i = 0; i < collisionMesh.triangles.size(); i++)
            {
                const CollisionMesh::Triangle& triangle = collisionMesh.triangles[i];

                // 三角形の3つの頂点それぞれについて調べる
                DirectX::XMVECTOR V0 = DirectX::XMLoadFloat3(&triangle.positions[0]);
                DirectX::XMVECTOR V1 = DirectX::XMLoadFloat3(&triangle.positions[1]);
                DirectX::XMVECTOR V2 = DirectX::XMLoadFloat3(&triangle.positions[2]);

                // AABBと三角形の衝突判定を行う
                if (area.boundingBox.Intersects(V0, V1, V2))
                {
                    // 衝突する場合は、三角形インデックスをエリアに登録
                    area.triangleIndices.push_back(i);
                }
            }
        }
    }
}

