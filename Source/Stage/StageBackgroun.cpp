#include "StageBackground.h"
#include "Graphics/DeviceManager.h"

StageBackground::StageBackground()
{
   
    gltfModel = std::make_unique<gltf_model>(DeviceManager::instance()->getDevice(), ".\\Resources\\Model\\mountain\\snow2.glb", false);

    
    
    scale = { 0.1,0.1,0.1 };
    position = { 0.0f, 10.0f, 0.0f };
}

StageBackground::~StageBackground()
{
}


void StageBackground::update(float elapsedTime)
{
}

void StageBackground::render(ID3D11DeviceContext* dc)
{
    if (gltfModel)
    {
        using namespace DirectX;
        // 関数を使って行列を作成（この方が安全）
        XMMATRIX mScale = XMMatrixScaling(scale.x, scale.y, scale.z);
        XMMATRIX mTrans = XMMatrixTranslation(position.x, position.y, position.z);
        XMMATRIX mWorld = mScale * mTrans;

        XMFLOAT4X4 world;
        XMStoreFloat4x4(&world, mWorld); // render関数内部で転置処理をしているか確認してください

        std::vector<gltf_model::node> emptyNodes;
        gltfModel->render(dc, world, emptyNodes);
    }
}

void StageBackground::renderShadow(ID3D11DeviceContext* dc)
{
}

bool StageBackground::raycast(const DirectX::XMFLOAT3& start, const DirectX::XMFLOAT3& end, HitResult& hit)
{
    return false;
}

