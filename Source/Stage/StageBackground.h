#pragma once

#include "Stage.h"
#include "Graphics/gltf_model.h"

// 背景専用ステージ（雪山など）
class StageBackground : public Stage
{
public:
    StageBackground();
    ~StageBackground() override;

    void update(float elapsedTime) override;
    void render(ID3D11DeviceContext* dc) override;
    void renderShadow(ID3D11DeviceContext* dc) override;

    // 背景なので当たり判定はしない
    bool raycast(const DirectX::XMFLOAT3& start, const DirectX::XMFLOAT3& end, HitResult& hit) override;

    DirectX::XMFLOAT3 scale;
    DirectX::XMFLOAT3 position;
private:
    std::unique_ptr<gltf_model> gltfModel = nullptr;

   
};
