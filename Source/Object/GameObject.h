#pragma once

#include <DirectXMath.h>
#include <d3d11.h>

class GameObject
{
public:
    GameObject(){}
    virtual ~GameObject() {}

    virtual void update(float elapsedTime)=0;
    virtual void render(ID3D11DeviceContext* dc)=0;

    void setPosition(const DirectX::XMFLOAT3& pos) { position = pos; }
    const DirectX::XMFLOAT3& getPosition() const { return position; }

protected:
    DirectX::XMFLOAT3 position = { 0.0f, 0.0f, 0.0f };
    DirectX::XMFLOAT3 rotation = { 0.0f, 0.0f, 0.0f };
    DirectX::XMFLOAT3 scale = { 1.0f, 1.0f, 1.0f };
};
