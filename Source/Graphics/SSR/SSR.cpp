#include "SSR.h"
#include "Graphics/Shader.h"
#include "Graphics/GraphicsManager.h"
#include "misc.h"

using namespace DirectX;

template<typename T>
static HRESULT CreateCB(ID3D11Device* dev, Microsoft::WRL::ComPtr<ID3D11Buffer>& out)
{
    D3D11_BUFFER_DESC desc{};
    desc.BindFlags = D3D11_BIND_CONSTANT_BUFFER;
    desc.ByteWidth = (UINT)(((sizeof(T) + 15) / 16) * 16);
    desc.Usage = D3D11_USAGE_DEFAULT;
    return dev->CreateBuffer(&desc, nullptr, out.GetAddressOf());
}

bool ScreenSpaceReflection::Initialize(ID3D11Device* dev)
{
    if (!dev) return false;
    HRESULT hr = CreateCB<CameraCB>(dev, m_cbCamera);
    _ASSERT_EXPR(SUCCEEDED(hr), hrTrace(hr));
    hr = CreateCB<ParamCB>(dev, m_cbParam);
    _ASSERT_EXPR(SUCCEEDED(hr), hrTrace(hr));

    // ここを二重バックスラッシュに修正
    hr = ShaderManager::instance()->createVsFromCso(dev, ".\\Shader\\SSR_VS.cso",
        m_vs.GetAddressOf(), nullptr, nullptr, 0);
    _ASSERT_EXPR(SUCCEEDED(hr), hrTrace(hr));
    hr = ShaderManager::instance()->createPsFromCso(dev, ".\\Shader\\SSR_PS.cso",
        m_ps.GetAddressOf());
    _ASSERT_EXPR(SUCCEEDED(hr), hrTrace(hr));
    return true;
}

void ScreenSpaceReflection::Resize(ID3D11Device* dev, UINT w, UINT h)
{
    if (!dev) return;
    if (w == m_w && h == m_h && m_resultTex) return;
    m_w = w; m_h = h;

    m_resultTex.Reset();
    m_resultRTV.Reset();
    m_resultSRV.Reset();

    D3D11_TEXTURE2D_DESC td{};
    td.Width = w;
    td.Height = h;
    td.MipLevels = 1;
    td.ArraySize = 1;
    td.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
    td.SampleDesc.Count = 1;
    td.Usage = D3D11_USAGE_DEFAULT;
    td.BindFlags = D3D11_BIND_RENDER_TARGET | D3D11_BIND_SHADER_RESOURCE;
    HRESULT hr = dev->CreateTexture2D(&td, nullptr, m_resultTex.GetAddressOf());
    _ASSERT_EXPR(SUCCEEDED(hr), hrTrace(hr));
    hr = dev->CreateRenderTargetView(m_resultTex.Get(), nullptr, m_resultRTV.GetAddressOf());
    _ASSERT_EXPR(SUCCEEDED(hr), hrTrace(hr));
    hr = dev->CreateShaderResourceView(m_resultTex.Get(), nullptr, m_resultSRV.GetAddressOf());
    _ASSERT_EXPR(SUCCEEDED(hr), hrTrace(hr));
}

void ScreenSpaceReflection::UpdateConstants(ID3D11DeviceContext* dc,
    const XMFLOAT4X4& view, const XMFLOAT4X4& proj,
    float nearZ, float farZ,
    UINT screenW, UINT screenH,
    const ParamCB& params)
{
    XMMATRIX v = XMLoadFloat4x4(&view);
    XMMATRIX p = XMLoadFloat4x4(&proj);
    XMMATRIX iv = XMMatrixInverse(nullptr, v);
    XMMATRIX ip = XMMatrixInverse(nullptr, p);

    CameraCB cam{};
    cam.ssr_view = view;
    cam.ssr_proj = proj;
    XMStoreFloat4x4(&cam.ssr_inv_view, iv);
    XMStoreFloat4x4(&cam.ssr_inv_proj, ip);
    cam.ssr_inv_screen_size = XMFLOAT2(1.0f / screenW, 1.0f / screenH);
    cam.ssr_near = nearZ;
    cam.ssr_far = farZ;

    dc->UpdateSubresource(m_cbCamera.Get(), 0, nullptr, &cam, 0, 0);
    dc->UpdateSubresource(m_cbParam.Get(), 0, nullptr, &params, 0, 0);
}

void ScreenSpaceReflection::Execute(ID3D11DeviceContext* dc,
    ID3D11ShaderResourceView* sceneColorSRV,
    ID3D11ShaderResourceView* normalRoughnessSRV,
    ID3D11ShaderResourceView* depthSRV)
{
    if (!dc || !m_resultRTV) return;

    float clear[4] = { 0,0,0,0 };
    dc->OMSetRenderTargets(1, m_resultRTV.GetAddressOf(), nullptr);
    dc->ClearRenderTargetView(m_resultRTV.Get(), clear);

    ID3D11ShaderResourceView* srvs[3] = { sceneColorSRV, normalRoughnessSRV, depthSRV };
    dc->PSSetShaderResources(20, 3, srvs);

    auto linear = GraphicsManager::instance()->getSamplerState(SAMPLER_STATE::LINEAR).Get();
    auto point = GraphicsManager::instance()->getSamplerState(SAMPLER_STATE::POINT).Get();
    dc->PSSetSamplers(8, 1, &point);
    dc->PSSetSamplers(9, 1, &linear);

    // 入力レイアウトはnullptr（VSがSV_VertexIDのみのため）
    dc->IASetInputLayout(nullptr);
    dc->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLESTRIP);

    dc->VSSetShader(m_vs.Get(), nullptr, 0);
    dc->PSSetShader(m_ps.Get(), nullptr, 0);
    dc->PSSetConstantBuffers(6, 1, m_cbCamera.GetAddressOf());
    dc->PSSetConstantBuffers(7, 1, m_cbParam.GetAddressOf());

   
    dc->Draw(4, 0);


    ID3D11ShaderResourceView* nulls[3] = { nullptr,nullptr,nullptr };
    dc->PSSetShaderResources(20, 3, nulls);

   
    ID3D11SamplerState* nullSmp[1] = { nullptr };
    dc->PSSetSamplers(8, 1, nullSmp);
    dc->PSSetSamplers(9, 1, nullSmp);
}