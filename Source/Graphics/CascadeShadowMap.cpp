#include "CascadeShadowMap.h"
#include "../misc.h"
#include "Buffer.h"
#include <algorithm>

 
CascadeShadowMap::CascadeShadowMap(ID3D11Device* device)
{
    Initialize(device);
}


CascadeShadowMap::~CascadeShadowMap()
{
}

 
bool CascadeShadowMap::Initialize(ID3D11Device* device)
{
    HRESULT hr = S_OK;

    // シャドウマップリソースの作成（4つのカスケード分の深度テクスチャとビューを作成）
    if (!CreateShadowMapResources(device))
    {
        return false;
    }

    // 定数バッファの作成（シェーダーに渡すカスケード情報用）
    hr = createBuffer<CascadeConstants>(device, constantBuffer.GetAddressOf());
    if (FAILED(hr))
    {
        return false;
    }

    // サンプラーステートの作成（シャドウマップ読み取り用）
    if (!CreateSamplerState(device))
    {
        return false;
    }

    // すべてのメンバーをゼロで初期化
    memset(&cascadeConstants, 0, sizeof(CascadeConstants));

    // デフォルト値を設定
    cascadeConstants.cascade_shadow_bias = { 0.001f, 0.002f, 0.003f, 0.004f };  // シャドウアクネ防止用バイアス
    cascadeConstants.cascade_shadow_attenuation = 0.5f;                         // 影の濃さ（0.0=真っ黒、1.0=影なし）
    cascadeConstants.display_cascade_area = FALSE;                              // カスケードエリア表示（デバッグ用）
    cascadeConstants.cascade_shadow_dummy = 0.0f;                               // 予約用
    cascadeConstants.padding = 0.0f;                                            // パディング

    return true;
}


 //4つのカスケード分のシャドウマップを作成する：
 //- 2048x2048の32bit浮動小数点深度テクスチャ
 //- 深度ステンシルビュー（レンダリング用）
 //- シェーダーリソースビュー（読み取り用）
 //TYPELESS形式を使用して深度書き込みと読み取りの両方に対応
bool CascadeShadowMap::CreateShadowMapResources(ID3D11Device* device)
{
    HRESULT hr = S_OK;

    // カスケード用シャドウマップのテクスチャ設定
    D3D11_TEXTURE2D_DESC textureDesc{};
    textureDesc.Width = SHADOWMAP_SIZE;                                    // 2048x2048の高解像度
    textureDesc.Height = SHADOWMAP_SIZE;
    textureDesc.MipLevels = 1;                                             // ミップマップなし
    textureDesc.ArraySize = 1;                                             // 単一テクスチャ
    textureDesc.Format = DXGI_FORMAT_R32_TYPELESS;                        // 32bit浮動小数点（用途に応じて形式変更可能）
    textureDesc.SampleDesc.Count = 1;                                     // マルチサンプリングなし
    textureDesc.SampleDesc.Quality = 0;
    textureDesc.Usage = D3D11_USAGE_DEFAULT;                              // GPU読み書き用
    textureDesc.BindFlags = D3D11_BIND_DEPTH_STENCIL | D3D11_BIND_SHADER_RESOURCE; // 深度バッファ&シェーダーリソース両用
    textureDesc.CPUAccessFlags = 0;                                       // CPU読み書き不要
    textureDesc.MiscFlags = 0;

    // 4つのカスケード分のリソースを作成
    for (int i = 0; i < CASCADE_COUNT; ++i)
    {
        Microsoft::WRL::ComPtr<ID3D11Texture2D> depthBuffer;
        hr = device->CreateTexture2D(&textureDesc, nullptr, depthBuffer.GetAddressOf());
        if (FAILED(hr))
        {
            return false;
        }

        // 深度ステンシルビューの作成（シャドウマップへの描画用）
        D3D11_DEPTH_STENCIL_VIEW_DESC dsvDesc{};
        dsvDesc.Format = DXGI_FORMAT_D32_FLOAT;                           // 32bit浮動小数点深度
        dsvDesc.ViewDimension = D3D11_DSV_DIMENSION_TEXTURE2D;            // 2Dテクスチャとして使用
        dsvDesc.Texture2D.MipSlice = 0;                                   // ミップレベル0を使用
        hr = device->CreateDepthStencilView(
            depthBuffer.Get(),
            &dsvDesc,
            shadowMapDSVs[i].GetAddressOf()
        );
        if (FAILED(hr))
        {
            return false;
        }

        // シェーダーリソースビューの作成（シャドウマップの読み取り用）
        D3D11_SHADER_RESOURCE_VIEW_DESC srvDesc{};
        srvDesc.Format = DXGI_FORMAT_R32_FLOAT;                           // 32bit浮動小数点として読み取り
        srvDesc.ViewDimension = D3D11_SRV_DIMENSION_TEXTURE2D;            // 2Dテクスチャとして読み取り
        srvDesc.Texture2D.MostDetailedMip = 0;                            // 最高詳細レベル
        srvDesc.Texture2D.MipLevels = 1;                                  // 1つのミップレベルのみ
        hr = device->CreateShaderResourceView(
            depthBuffer.Get(),
            &srvDesc,
            shadowMapSRVs[i].GetAddressOf()
        );
        if (FAILED(hr))
        {
            return false;
        }
    }

    return true;
}


 //シャドウマップを読み取るためのサンプラーステートを作成：
 //- ポイントフィルタリング（最近傍補間）
 //- ボーダーアドレシング（範囲外は最大値を返す）
 //- FLT_MAXボーダーカラー（影響なしを表現）
bool CascadeShadowMap::CreateSamplerState(ID3D11Device* device)
{
    HRESULT hr = S_OK;

    D3D11_SAMPLER_DESC samplerDesc{};
    samplerDesc.Filter = D3D11_FILTER_MIN_MAG_MIP_LINEAR;        // *** LINEARに変更 ***
    samplerDesc.AddressU = D3D11_TEXTURE_ADDRESS_CLAMP;          // *** CLAMPに変更 ***
    samplerDesc.AddressV = D3D11_TEXTURE_ADDRESS_CLAMP;          // *** CLAMPに変更 ***
    samplerDesc.AddressW = D3D11_TEXTURE_ADDRESS_CLAMP;          // *** CLAMPに変更 ***
    samplerDesc.MipLODBias = 0;
    samplerDesc.MaxAnisotropy = 16;
    samplerDesc.ComparisonFunc = D3D11_COMPARISON_ALWAYS;
    samplerDesc.BorderColor[0] = 1.0f;                           // *** 1.0fに変更 ***
    samplerDesc.BorderColor[1] = 1.0f;
    samplerDesc.BorderColor[2] = 1.0f;
    samplerDesc.BorderColor[3] = 1.0f;
    samplerDesc.MinLOD = 0;
    samplerDesc.MaxLOD = D3D11_FLOAT32_MAX;

    hr = device->CreateSamplerState(&samplerDesc, shadowSamplerState.GetAddressOf());
    return SUCCEEDED(hr);
}


 
 // cameraView カメラのビュー行列
 // cameraProjection カメラの投影行列（現在未使用）
 // lightDirection ライトの方向ベクトル（正規化済み）
 // fovY 縦方向の視野角（ラジアン）
 // aspectRatio アスペクト比（幅/高さ）
 //   cameraPosition カメラの世界座標位置
 //   各カスケードレベルに対して以下を実行：
 //        1. カメラの視錐台を分割してカスケードエリアを決定
 //        2. 各エリアをライト空間に変換してタイトな境界ボックスを計算
 //        3. ライトビュープロジェクション行列を生成
 //        4. 定数バッファに結果を格納
void CascadeShadowMap::CalculateCascades(
    ID3D11DeviceContext* context,
    const DirectX::XMFLOAT4X4& cameraView,
    const DirectX::XMFLOAT4X4& cameraProjection,
    const DirectX::XMFLOAT4& lightDirection,
    float fovY,
    float aspectRatio,
    const DirectX::XMFLOAT3& cameraPosition)
{
    DirectX::XMVECTOR lightDirVec = DirectX::XMLoadFloat4(&lightDirection);
    lightDirVec = DirectX::XMVector3Normalize(lightDirVec);

    DirectX::XMMATRIX viewMatrix = DirectX::XMLoadFloat4x4(&cameraView);
    DirectX::XMMATRIX invViewMatrix = DirectX::XMMatrixInverse(nullptr, viewMatrix);

    DirectX::XMVECTOR cameraRight = DirectX::XMVector3Normalize(invViewMatrix.r[0]);
    DirectX::XMVECTOR cameraUp = DirectX::XMVector3Normalize(invViewMatrix.r[1]);
    DirectX::XMVECTOR cameraFront = DirectX::XMVector3Normalize(invViewMatrix.r[2]);

    for (int i = 0; i < CASCADE_COUNT; ++i)
    {
        float nearDepth = SPLIT_AREA_TABLE[i];
        float farDepth = SPLIT_AREA_TABLE[i + 1];

        DirectX::XMVECTOR vertices[8];
        CalculateFrustumVertices(
            cameraPosition,
            DirectX::XMFLOAT3(DirectX::XMVectorGetX(cameraFront), DirectX::XMVectorGetY(cameraFront), DirectX::XMVectorGetZ(cameraFront)),
            DirectX::XMFLOAT3(DirectX::XMVectorGetX(cameraUp), DirectX::XMVectorGetY(cameraUp), DirectX::XMVectorGetZ(cameraUp)),
            DirectX::XMFLOAT3(DirectX::XMVectorGetX(cameraRight), DirectX::XMVectorGetY(cameraRight), DirectX::XMVectorGetZ(cameraRight)),
            nearDepth,
            farDepth,
            fovY,
            aspectRatio,
            vertices
        );

        // フラスタ中心
        DirectX::XMVECTOR frustumCenter = DirectX::XMVectorZero();
        for (int j = 0; j < 8; ++j) frustumCenter = DirectX::XMVectorAdd(frustumCenter, vertices[j]);
        frustumCenter = DirectX::XMVectorScale(frustumCenter, 1.0f / 8.0f);

        // ライト位置（中心からライト方向へ離す）
        DirectX::XMVECTOR lightPos = DirectX::XMVectorAdd(
            frustumCenter,
            DirectX::XMVectorScale(lightDirVec, -lightDistance)
        );

        DirectX::XMMATRIX lightView = DirectX::XMMatrixLookAtLH(
            lightPos,
            frustumCenter,
            DirectX::XMVectorSet(0.0f, 1.0f, 0.0f, 0.0f)
        );

        DirectX::XMMATRIX lightViewProjection = CalculateLightViewProjection(vertices, lightView);
        DirectX::XMStoreFloat4x4(&cascadeConstants.cascade_light_view_projection[i], lightViewProjection);
    }
}


  //視錐台の8頂点を計算
  //cameraPos カメラの世界座標位置
  //cameraFront カメラの前方向ベクトル（正規化済み）
  //cameraUp カメラの上方向ベクトル（正規化済み）
  //cameraRight カメラの右方向ベクトル（正規化済み）
  //nearDepth ニアプレーンまでの距離
  //farDepth ファープレーンまでの距離
  //fovY 縦方向視野角（ラジアン）
  //aspectRatio アスペクト比
  //vertices[out] 計算された8頂点を格納する配列
  //  透視投影の視錐台を表す8つの頂点を計算：
  //        [0-3]: ニアプレーンの4頂点（右上、左上、右下、左下）
  //       [4-7]: ファープレーンの4頂点（右上、左上、右下、左下）
void CascadeShadowMap::CalculateFrustumVertices(
    const DirectX::XMFLOAT3& cameraPos,
    const DirectX::XMFLOAT3& cameraFront,
    const DirectX::XMFLOAT3& cameraUp,
    const DirectX::XMFLOAT3& cameraRight,
    float nearDepth,
    float farDepth,
    float fovY,
    float aspectRatio,
    DirectX::XMVECTOR* vertices)
{
    // DirectXMath形式に変換
    DirectX::XMVECTOR cameraPosVec = DirectX::XMLoadFloat3(&cameraPos);
    DirectX::XMVECTOR cameraFrontVec = DirectX::XMLoadFloat3(&cameraFront);
    DirectX::XMVECTOR cameraUpVec = DirectX::XMLoadFloat3(&cameraUp);
    DirectX::XMVECTOR cameraRightVec = DirectX::XMLoadFloat3(&cameraRight);

    // ニアプレーンでの視錐台の半分の幅と高さを計算
    float nearY = tanf(fovY * 0.5f) * nearDepth;    // ニアプレーンの半分の高さ
    float nearX = nearY * aspectRatio;               // ニアプレーンの半分の幅

    // ファープレーンでの視錐台の半分の幅と高さを計算
    float farY = tanf(fovY * 0.5f) * farDepth;       // ファープレーンの半分の高さ
    float farX = farY * aspectRatio;                 // ファープレーンの半分の幅

    // ニアプレーンの中心位置を計算
    DirectX::XMVECTOR nearPosition = DirectX::XMVectorAdd(cameraPosVec,
        DirectX::XMVectorScale(cameraFrontVec, nearDepth));

    // ファープレーンの中心位置を計算
    DirectX::XMVECTOR farPosition = DirectX::XMVectorAdd(cameraPosVec,
        DirectX::XMVectorScale(cameraFrontVec, farDepth));

    // 視錐台の8頂点を計算
    // ニアプレーンの右上
    vertices[0] = DirectX::XMVectorAdd(nearPosition,
        DirectX::XMVectorAdd(
            DirectX::XMVectorScale(cameraUpVec, nearY),      // 上方向にnearY移動
            DirectX::XMVectorScale(cameraRightVec, nearX))); // 右方向にnearX移動

    // ニアプレーンの左上
    vertices[1] = DirectX::XMVectorAdd(nearPosition,
        DirectX::XMVectorAdd(
            DirectX::XMVectorScale(cameraUpVec, nearY),       // 上方向にnearY移動
            DirectX::XMVectorScale(cameraRightVec, -nearX))); // 左方向にnearX移動

    // ニアプレーンの右下
    vertices[2] = DirectX::XMVectorAdd(nearPosition,
        DirectX::XMVectorAdd(
            DirectX::XMVectorScale(cameraUpVec, -nearY),     // 下方向にnearY移動
            DirectX::XMVectorScale(cameraRightVec, nearX))); // 右方向にnearX移動

    // ニアプレーンの左下
    vertices[3] = DirectX::XMVectorAdd(nearPosition,
        DirectX::XMVectorAdd(
            DirectX::XMVectorScale(cameraUpVec, -nearY),      // 下方向にnearY移動
            DirectX::XMVectorScale(cameraRightVec, -nearX))); // 左方向にnearX移動

    // ファープレーンの右上
    vertices[4] = DirectX::XMVectorAdd(farPosition,
        DirectX::XMVectorAdd(DirectX::XMVectorScale(cameraUpVec, farY),
            DirectX::XMVectorScale(cameraRightVec, farX)));

    // ファープレーンの左上
    vertices[5] = DirectX::XMVectorAdd(farPosition,
        DirectX::XMVectorAdd(DirectX::XMVectorScale(cameraUpVec, farY),
            DirectX::XMVectorScale(cameraRightVec, -farX)));

    // ファープレーンの右下
    vertices[6] = DirectX::XMVectorAdd(farPosition,
        DirectX::XMVectorAdd(DirectX::XMVectorScale(cameraUpVec, -farY),
            DirectX::XMVectorScale(cameraRightVec, farX)));

    // ファープレーンの左下
    vertices[7] = DirectX::XMVectorAdd(farPosition,
        DirectX::XMVectorAdd(DirectX::XMVectorScale(cameraUpVec, -farY),
            DirectX::XMVectorScale(cameraRightVec, -farX)));
}


  //ライトビュープロジェクション行列の計算
  //frustumVertices 視錐台の8頂点（ワールド座標）
  //lightView ライトのビュー行列
  // ライトビュープロジェクション行列
  // 以下の手順でタイトなライトプロジェクション行列を作成：
  // 1. 8頂点をライト空間に変換
  // 2. ライト空間での軸並行境界ボックス（AABB）を計算
  // 3. AABBにフィットする正射影行列を作成
  // 4. ライトビュー行列と結合して最終行列を返す
  // この方式により、影の描画領域を最小限に抑制して解像度を向上
DirectX::XMMATRIX CascadeShadowMap::CalculateLightViewProjection(
    const DirectX::XMVECTOR* frustumVertices,
    const DirectX::XMMATRIX& lightView)
{
    // 1) ライトビュー空間へ
    DirectX::XMVECTOR lv[8];
    for (int i = 0; i < 8; ++i)
    {
        lv[i] = DirectX::XMVector3TransformCoord(frustumVertices[i], lightView);
    }

    // 2) AABB（x,y,z の最小最大）
    DirectX::XMVECTOR vmin = lv[0];
    DirectX::XMVECTOR vmax = lv[0];
    for (int i = 1; i < 8; ++i)
    {
        vmin = DirectX::XMVectorMin(vmin, lv[i]);
        vmax = DirectX::XMVectorMax(vmax, lv[i]);
    }

    DirectX::XMFLOAT3 minL, maxL;
    DirectX::XMStoreFloat3(&minL, vmin);
    DirectX::XMStoreFloat3(&maxL, vmax);

    // 3) 少しマージンを取る（シャドウ安定化のため）
    const float xyPadding = 2.0f;   // 必要に応じて調整
    const float zPadding = 50.0f;  // ライト方向の前後クリップ余裕

    float left = minL.x - xyPadding;
    float right = maxL.x + xyPadding;
    float bottom = minL.y - xyPadding;
    float top = maxL.y + xyPadding;
    float zn = minL.z - zPadding;
    float zf = maxL.z + zPadding;

    // 4) ライト直交射影（OffCenter）
    DirectX::XMMATRIX lightProj = DirectX::XMMatrixOrthographicOffCenterLH(left, right, bottom, top, zn, zf);

    // 5) 最終 LVP
    return lightView * lightProj;
}


 // シャドウマップ描画の開始設定
 // context Direct3D11デバイスコンテキスト
 // cascadeIndex 描画対象のカスケードインデックス（0-3）
 //指定されたカスケードのシャドウマップに描画するための設定：
 //1. 深度バッファをクリア（1.0で初期化）
 //2. レンダーターゲットを無効化して深度のみ描画
 //3. ビューポートをシャドウマップサイズに設定
 //この後、オブジェクトを描画してシャドウマップを生成
void CascadeShadowMap::BeginShadowRender(ID3D11DeviceContext* context, int cascadeIndex)
{
    // 有効範囲チェック
    if (cascadeIndex < 0 || cascadeIndex >= CASCADE_COUNT) return;

    // 深度バッファをクリア（深度=1.0、ステンシル=0で初期化）
    context->ClearDepthStencilView(shadowMapDSVs[cascadeIndex].Get(),
        D3D11_CLEAR_DEPTH | D3D11_CLEAR_STENCIL, 1.0f, 0);

    // レンダーターゲットを無効にして深度バッファのみ設定
    // シャドウマップでは深度情報のみが必要でカラー出力は不要
    context->OMSetRenderTargets(0, nullptr, shadowMapDSVs[cascadeIndex].Get());

    // ビューポートをシャドウマップのサイズに設定
    D3D11_VIEWPORT viewport{};
    viewport.TopLeftX = 0;                                      // 左上X座標
    viewport.TopLeftY = 0;                                      // 左上Y座標
    viewport.Width = static_cast<float>(SHADOWMAP_SIZE);        // 幅（2048）
    viewport.Height = static_cast<float>(SHADOWMAP_SIZE);       // 高さ（2048）
    viewport.MinDepth = 0.0f;                                   // 最小深度
    viewport.MaxDepth = 1.0f;                                   // 最大深度
    context->RSSetViewports(1, &viewport);
}

 //シャドウマップ描画の終了処理
 //context Direct3D11デバイスコンテキスト
 //シャドウマップ描画後のクリーンアップ：
 //レンダーターゲットをnullに設定してシャドウマップの描画を終了
 //これにより後続の描画がシャドウマップに影響しないようにする
void CascadeShadowMap::EndShadowRender(ID3D11DeviceContext* context)
{
    // レンダーターゲットをクリアしてシャドウマップ描画を終了
    ID3D11RenderTargetView* nullRTV = nullptr;
    context->OMSetRenderTargets(1, &nullRTV, nullptr);
}

//シャドウマップをシェーダーリソースとして設定
void CascadeShadowMap::SetShaderResources(ID3D11DeviceContext* context, UINT startSlot)
{
    for (int i = 0; i < CASCADE_COUNT; ++i)
    {
        context->PSSetShaderResources(startSlot + i, 1, shadowMapSRVs[i].GetAddressOf());
    }
}


 //カスケードシャドウマップ用定数バッファの設定
void CascadeShadowMap::SetConstantBuffer(ID3D11DeviceContext* context, UINT slot)
{
    // CPU側のデータをGPU定数バッファに転送
    context->UpdateSubresource(constantBuffer.Get(), 0, 0, &cascadeConstants, 0, 0);

    // ピクセルシェーダーとバーテックスシェーダーの両方に定数バッファを設定
    context->PSSetConstantBuffers(slot, 1, constantBuffer.GetAddressOf());  // ピクセルシェーダー用
    context->VSSetConstantBuffers(slot, 1, constantBuffer.GetAddressOf());  // バーテックスシェーダー用
}


//  シャドウマップ用サンプラーステートの設定
void CascadeShadowMap::SetSamplerState(ID3D11DeviceContext* context, UINT slot)
{
    context->PSSetSamplers(slot, 1, shadowSamplerState.GetAddressOf());
}

 //全カスケードシャドウマップのクリア
void CascadeShadowMap::ClearShadowMaps(ID3D11DeviceContext* context)
{
    for (int i = 0; i < CASCADE_COUNT; ++i)
    {
        context->ClearDepthStencilView(shadowMapDSVs[i].Get(),
            D3D11_CLEAR_DEPTH | D3D11_CLEAR_STENCIL, 1.0f, 0);
    }
}


 //指定カスケードのシャドウマップSRVを取得
 //index カスケードインデックス（0-3）
 // シェーダーリソースビューのポインタ、無効なインデックスの場合nullptr
 //外部からシャドウマップに直接アクセスする場合に使用
 //通常はSetShaderResources()を使用することを推奨
ID3D11ShaderResourceView* CascadeShadowMap::GetShadowMapSRV(int index) const
{
    if (index < 0 || index >= CASCADE_COUNT) return nullptr;
    return shadowMapSRVs[index].Get();
}




//4つのカスケードシャドウマップをピクセルシェーダーからアンバインド：
//NULLのSRVを設定してシェーダーリソースとの関連付けを解除
//これにより同じテクスチャを後で別の用途（例：RTV）で使用可能になる
//Direct3D11では同じリソースを複数の用途で同時に使用できないため必要
 
void CascadeShadowMap::UnbindShaderResources(ID3D11DeviceContext* context, UINT startSlot)
{
    // NULLのシェーダーリソースビューを4つ準備
    ID3D11ShaderResourceView* nullSRVs[CASCADE_COUNT] = { nullptr };

    // 4つのスロットに一括でNULLを設定してアンバインド
    context->PSSetShaderResources(startSlot, CASCADE_COUNT, nullSRVs);
}