#pragma once
#include <d3d11.h>
#include <DirectXMath.h>
#include <wrl.h>
#include "ShaderConstants.h"

class CascadeShadowMap
{
public:
    

    // シャドウマップのサイズ
    static constexpr UINT SHADOWMAP_SIZE = 2048;

    // 分割エリアテーブル
    static constexpr float SPLIT_AREA_TABLE[CASCADE_COUNT + 1] = {
        0.1f,   // Near
        25.0f,
        100.0f,
        250.0f,
        500.0f  // Far
    };

    

public:
    CascadeShadowMap(ID3D11Device* device);
    virtual ~CascadeShadowMap();

    // 初期化
    bool Initialize(ID3D11Device* device);

    // カスケードシャドウマップの計算と設定
    void CalculateCascades(
        ID3D11DeviceContext* context,
        const DirectX::XMFLOAT4X4& cameraView,
        const DirectX::XMFLOAT4X4& cameraProjection,
        const DirectX::XMFLOAT4& lightDirection,
        float fovY,
        float aspectRatio,
        const DirectX::XMFLOAT3& cameraPosition
    );

    // シャドウマップレンダリング開始
    void BeginShadowRender(ID3D11DeviceContext* context, int cascadeIndex);

    // シャドウマップレンダリング終了
    void EndShadowRender(ID3D11DeviceContext* context);

    // シェーダーリソースの設定
    void SetShaderResources(ID3D11DeviceContext* context, UINT startSlot = 10);

    // 定数バッファの設定
    void SetConstantBuffer(ID3D11DeviceContext* context, UINT slot = 3);

    // サンプラーステートの設定
    void SetSamplerState(ID3D11DeviceContext* context, UINT slot = 10);

    // シャドウマップのクリア
    void ClearShadowMaps(ID3D11DeviceContext* context);

    // アクセサ
    ID3D11ShaderResourceView* GetShadowMapSRV(int index) const;
    const CascadeConstants& GetConstants() const { return cascadeConstants; }
    CascadeConstants& GetConstants() { return cascadeConstants; }


    void  UnbindShaderResources(ID3D11DeviceContext* context, UINT startSlot);

private:
    // リソース作成
    bool CreateShadowMapResources(ID3D11Device* device);
    
    bool CreateSamplerState(ID3D11Device* device);

    // カスケード分割エリアの計算
    void CalculateSplitAreas(float nearPlane, float farPlane, float* splitAreas);

    // フラスタムの8頂点を計算
    void CalculateFrustumVertices(
        const DirectX::XMFLOAT3& cameraPos,
        const DirectX::XMFLOAT3& cameraFront,
        const DirectX::XMFLOAT3& cameraUp,
        const DirectX::XMFLOAT3& cameraRight,
        float nearDepth,
        float farDepth,
        float fovY,
        float aspectRatio,
        DirectX::XMVECTOR* vertices
    );

    // ライトビュープロジェクション行列の計算
    DirectX::XMMATRIX CalculateLightViewProjection(
        const DirectX::XMVECTOR* frustumVertices,
        const DirectX::XMMATRIX& lightView
    );

private:
    // シャドウマップリソース
    Microsoft::WRL::ComPtr<ID3D11DepthStencilView> shadowMapDSVs[CASCADE_COUNT];
    Microsoft::WRL::ComPtr<ID3D11ShaderResourceView> shadowMapSRVs[CASCADE_COUNT];

    // 定数バッファ
    Microsoft::WRL::ComPtr<ID3D11Buffer> constantBuffer;
    CascadeConstants cascadeConstants;

    // サンプラーステート
    Microsoft::WRL::ComPtr<ID3D11SamplerState> shadowSamplerState;

   
    public:
        // ライトの距離を設定可能にする
        void SetLightDistance(float distance) { lightDistance = distance; }
        float GetLightDistance() const { return lightDistance; }

private:
    float lightDistance = 250.0f; // デフォルト値
};
