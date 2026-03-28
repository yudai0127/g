#pragma once

#include "Graphics/Sprite.h"
#include "Scene.h"
#include <wrl.h>
#include <memory>

class ClearScene : public Scene
{
public:
    ClearScene() {}
    ~ClearScene() override {}
    // 初期化処理
    void initialize() override;
    // 終了処理
    void finalize() override;
    // 更新処理
    void update(float elapsedTime) override;
    // 描画処理
    void render() override;

private:
    // クリア画像
    std::unique_ptr<Sprite> clearImage = nullptr;
};
