#pragma once

#include <d3d11.h>
#include "Collision/Collision.h"

//ステージ
class Stage
{
public:
    Stage() {}
   virtual ~Stage() {}

    //更新処理
   virtual void update(float elapsedTime)=0;

    //描画処理
   virtual void render(ID3D11DeviceContext* dc)=0;

   //シャドウ描画処理
   virtual void renderShadow(ID3D11DeviceContext* dc) = 0;

    //レイキャスト
   virtual bool raycast(const DirectX::XMFLOAT3& start, const DirectX::XMFLOAT3& end, HitResult& hit)=0;
   virtual float getUniformScale() const { return 1.0f; }
};
