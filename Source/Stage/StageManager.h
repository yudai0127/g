#pragma once

#include "Stage.h"
#include <vector>

class StageManager
{
public:
    StageManager() {}
    ~StageManager() {}

    //インスタンスの取得
    static StageManager* instance()
    {
        static StageManager inst;
        return &inst;
    }
    //更新処理
    void update(float elapsedTime);

    //描画処理
    void render(ID3D11DeviceContext* dc);

    void renderShadow(ID3D11DeviceContext* dc);

    // ステージの登録
    void regist(Stage* stage) { stages.emplace_back(stage); }

    // 壁のリストを取得
    const std::vector<DirectX::BoundingBox>& getWalls() const { return walls; }

   

    //ステージ全削除
    void clear();

    //レキャスト
    bool raycast(const DirectX::XMFLOAT3& start, const DirectX::XMFLOAT3& end, HitResult& hit);

    // StageManager.h に追加
public:
    const std::vector<Stage*>& getStages() const { return stages; }

private:
    std::vector<Stage*> stages;
    std::vector<DirectX::BoundingBox> walls;
};