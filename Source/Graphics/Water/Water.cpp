#include "Water.h"
#include "Graphics/Shader.h"
#include "Graphics/DeviceManager.h"
#include "Graphics/Texture.h"
#include "misc.h"
#include "Graphics/Debug/ImGuiRenderer.h"

#include <vector>
#include <cstring>
#include <cassert>

using namespace DirectX;


//================================================================================
// RippleSimulation Implementation
//================================================================================

RippleSimulation::RippleSimulation() = default;
RippleSimulation::~RippleSimulation() = default;

bool RippleSimulation::Initialize(ID3D11Device* device, uint32_t width, uint32_t height)
{
    m_width = width;
    m_height = height;

    // Load Compute Shaders
    HRESULT hr = ShaderManager::instance()->createCsFromCso(device, ".\\Shader\\RippleSimCS.cso", m_simCS.GetAddressOf());
    _ASSERT_EXPR(SUCCEEDED(hr), hrTrace(hr));
    hr = ShaderManager::instance()->createCsFromCso(device, ".\\Shader\\RippleInjectCS.cso", m_injectCS.GetAddressOf());
    _ASSERT_EXPR(SUCCEEDED(hr), hrTrace(hr));

    // Create Constant Buffers
    D3D11_BUFFER_DESC cbDesc{};
    cbDesc.BindFlags = D3D11_BIND_CONSTANT_BUFFER;
    cbDesc.Usage = D3D11_USAGE_DEFAULT;
    cbDesc.ByteWidth = sizeof(SimCB);
    hr = device->CreateBuffer(&cbDesc, nullptr, m_simCB.GetAddressOf());
    _ASSERT_EXPR(SUCCEEDED(hr), hrTrace(hr));

    cbDesc.ByteWidth = sizeof(InjectCB);
    hr = device->CreateBuffer(&cbDesc, nullptr, m_injectCB.GetAddressOf());
    _ASSERT_EXPR(SUCCEEDED(hr), hrTrace(hr));

    // Create Textures and Views
    D3D11_TEXTURE2D_DESC texDesc{};
    texDesc.Width = width;
    texDesc.Height = height;
    texDesc.MipLevels = 1;
    texDesc.ArraySize = 1;
    texDesc.Format = DXGI_FORMAT_R32G32_FLOAT; // height, velocity
    texDesc.SampleDesc.Count = 1;
    texDesc.Usage = D3D11_USAGE_DEFAULT;
    texDesc.BindFlags = D3D11_BIND_SHADER_RESOURCE | D3D11_BIND_UNORDERED_ACCESS;

    for (int i = 0; i < 2; ++i)
    {
        hr = device->CreateTexture2D(&texDesc, nullptr, m_textures[i].GetAddressOf());
        _ASSERT_EXPR(SUCCEEDED(hr), hrTrace(hr));
        hr = device->CreateShaderResourceView(m_textures[i].Get(), nullptr, m_srvs[i].GetAddressOf());
        _ASSERT_EXPR(SUCCEEDED(hr), hrTrace(hr));
        hr = device->CreateUnorderedAccessView(m_textures[i].Get(), nullptr, m_uavs[i].GetAddressOf());
        _ASSERT_EXPR(SUCCEEDED(hr), hrTrace(hr));
    }

    // デフォルトパラメータ設定
    m_simParams.c = 30.0f;      // 波の伝播速度 (texels/sec)
    m_simParams.damping = 1.5f; // 減衰係数

    return true;
}

void RippleSimulation::Update(ID3D11DeviceContext* context, float dt)
{
    context->CSSetShader(m_simCS.Get(), nullptr, 0);

    m_simParams.texel = { 1.0f / m_width, 1.0f / m_height };
    m_simParams.dt = dt;
    context->UpdateSubresource(m_simCB.Get(), 0, nullptr, &m_simParams, 0, 0);
    context->CSSetConstantBuffers(0, 1, m_simCB.GetAddressOf());

    // Set resources
    ID3D11ShaderResourceView* srv = m_srvs[m_currentBufferIdx].Get();
    ID3D11UnorderedAccessView* uav = m_uavs[1 - m_currentBufferIdx].Get();
    context->CSSetShaderResources(0, 1, &srv);
    context->CSSetUnorderedAccessViews(0, 1, &uav, nullptr);

    // Dispatch
    context->Dispatch((m_width + 7) / 8, (m_height + 7) / 8, 1);

    // Unbind resources
    ID3D11ShaderResourceView* nullSRV[] = { nullptr };
    ID3D11UnorderedAccessView* nullUAV[] = { nullptr };
    context->CSSetShaderResources(0, 1, nullSRV);
    context->CSSetUnorderedAccessViews(0, 1, nullUAV, nullptr);

    // Ping-pong
    m_currentBufferIdx = 1 - m_currentBufferIdx;
}

void RippleSimulation::InjectRipple(ID3D11DeviceContext* context, const DirectX::XMFLOAT2& center, float strength, float radius)
{
    context->CSSetShader(m_injectCS.Get(), nullptr, 0);

    InjectCB cb{};
    cb.center = { (uint32_t)center.x, (uint32_t)center.y };
    cb.velocity = strength;
    cb.radius = radius;
    cb.falloff = 1.0f;
    context->UpdateSubresource(m_injectCB.Get(), 0, nullptr, &cb, 0, 0);
    context->CSSetConstantBuffers(0, 1, m_injectCB.GetAddressOf());

    // Set UAV of the current buffer
    ID3D11UnorderedAccessView* uav = m_uavs[m_currentBufferIdx].Get();
    context->CSSetUnorderedAccessViews(0, 1, &uav, nullptr);

    // Dispatch a single thread group
    context->Dispatch(1, 1, 1);

    // Unbind
    ID3D11UnorderedAccessView* nullUAV[] = { nullptr };
    context->CSSetUnorderedAccessViews(0, 1, nullUAV, nullptr);
}


// --- ctor / dtor ---
Water_Simulation::Water_Simulation()
    : m_indexCount(0)
{
}

Water_Simulation::~Water_Simulation()
{

}

// --- グリッドメッシュ作成 ---
bool Water_Simulation::CreateGridMesh(ID3D11Device* device, uint32_t gridWidth, uint32_t gridHeight)
{
    if (!device) return false;
    if (gridWidth < 2 || gridHeight < 2) return false;

    const float sizeX = m_worldSizeX; // 任意: Xサイズ（ワールド単位）
    const float sizeZ = m_worldSizeZ; // 任意: Zサイズ
    const float dx = sizeX / float(gridWidth - 1);
    const float dz = sizeZ / float(gridHeight - 1);
    const float x0 = -sizeX * 0.5f;
    const float z0 = -sizeZ * 0.5f;

    std::vector<Vertex> verts;
    verts.reserve(size_t(gridWidth) * size_t(gridHeight));

    for (uint32_t z = 0; z < gridHeight; ++z)
    {
        for (uint32_t x = 0; x < gridWidth; ++x)
        {
            Vertex v{};
            v.pos = XMFLOAT3(x0 + dx * float(x), 0.0f, z0 + dz * float(z));
            v.nrm = XMFLOAT3(0.0f, 1.0f, 0.0f);
            v.uv = XMFLOAT2(float(x) / float(gridWidth - 1), float(z) / float(gridHeight - 1));
            verts.push_back(v);
        }
    }

    std::vector<uint32_t> idx;
    idx.reserve((gridWidth - 1) * (gridHeight - 1) * 6u);

    for (uint32_t z = 0; z < gridHeight - 1; ++z)
    {
        for (uint32_t x = 0; x < gridWidth - 1; ++x)
        {
            uint32_t i0 = z * gridWidth + x;
            uint32_t i1 = i0 + 1;
            uint32_t i2 = i0 + gridWidth;
            uint32_t i3 = i2 + 1;

            // tri1: i0, i2, i1
            idx.push_back(i0); idx.push_back(i2); idx.push_back(i1);
            // tri2: i1, i2, i3
            idx.push_back(i1); idx.push_back(i2); idx.push_back(i3);
        }
    }

    // VB
    D3D11_BUFFER_DESC vbDesc{};
    vbDesc.BindFlags = D3D11_BIND_VERTEX_BUFFER;
    vbDesc.ByteWidth = static_cast<UINT>(verts.size() * sizeof(Vertex));
    vbDesc.Usage = D3D11_USAGE_DEFAULT;
    D3D11_SUBRESOURCE_DATA vbInit{ verts.data(), 0, 0 };
    HRESULT hr = device->CreateBuffer(&vbDesc, &vbInit, m_vertexBuffer.GetAddressOf());
    _ASSERT_EXPR(SUCCEEDED(hr), hrTrace(hr));

    // IB
    D3D11_BUFFER_DESC ibDesc{};
    ibDesc.BindFlags = D3D11_BIND_INDEX_BUFFER;
    ibDesc.ByteWidth = static_cast<UINT>(idx.size() * sizeof(uint32_t));
    ibDesc.Usage = D3D11_USAGE_DEFAULT;
    D3D11_SUBRESOURCE_DATA ibInit{ idx.data(), 0, 0 };
    hr = device->CreateBuffer(&ibDesc, &ibInit, m_indexBuffer.GetAddressOf());
    _ASSERT_EXPR(SUCCEEDED(hr), hrTrace(hr));

    m_indexCount = static_cast<uint32_t>(idx.size());
    return true;
}

// --- 初期化: シェーダ / メッシュ / バッファ / テクスチャ ---
bool Water_Simulation::Initialize(ID3D11Device* device, uint32_t gridWidth, uint32_t gridHeight)
{
    if (!device) return false;

    // シェーダ読み込み (.cso)
    D3D11_INPUT_ELEMENT_DESC inputLayout[] = {
        { "POSITION", 0, DXGI_FORMAT_R32G32B32_FLOAT, 0, offsetof(Vertex, pos), D3D11_INPUT_PER_VERTEX_DATA, 0 },
        { "NORMAL",   0, DXGI_FORMAT_R32G32B32_FLOAT, 0, offsetof(Vertex, nrm), D3D11_INPUT_PER_VERTEX_DATA, 0 },
        { "TEXCOORD", 0, DXGI_FORMAT_R32G32_FLOAT,    0, offsetof(Vertex, uv),  D3D11_INPUT_PER_VERTEX_DATA, 0 },
    };

    HRESULT hr = ShaderManager::instance()->createVsFromCso(device, ".\\Shader\\Water_VS.cso",
        m_vertexShader.GetAddressOf(), m_inputLayout.GetAddressOf(),
        inputLayout, _countof(inputLayout));
    _ASSERT_EXPR(SUCCEEDED(hr), hrTrace(hr));

    hr = ShaderManager::instance()->createPsFromCso(device, ".\\Shader\\Water_PS.cso", m_pixelShader.GetAddressOf());
    _ASSERT_EXPR(SUCCEEDED(hr), hrTrace(hr));

    // グリッドメッシュ作成
    if (!CreateGridMesh(device, gridWidth, gridHeight))
        return false;

    // 定数バッファ (VS で b6)
    D3D11_BUFFER_DESC cbVSDesc{};
    cbVSDesc.BindFlags = D3D11_BIND_CONSTANT_BUFFER;
    cbVSDesc.Usage = D3D11_USAGE_DEFAULT;
    cbVSDesc.ByteWidth = static_cast<UINT>(((sizeof(CB_Water) + 15) / 16) * 16); // 16バイト整列
    hr = device->CreateBuffer(&cbVSDesc, nullptr, m_constantBufferVS.GetAddressOf());
    _ASSERT_EXPR(SUCCEEDED(hr), hrTrace(hr));

    // PS パラメータ (b7) - DYNAMIC (Map/Unmap で更新)
    D3D11_BUFFER_DESC cbPSDesc{};
    cbPSDesc.BindFlags = D3D11_BIND_CONSTANT_BUFFER;
    cbPSDesc.Usage = D3D11_USAGE_DEFAULT;      // ← ここを DEFAULT に
    cbPSDesc.CPUAccessFlags = 0;               // ← CPUアクセス不要
    cbPSDesc.ByteWidth = static_cast<UINT>(((sizeof(PSParams) + 15) / 16) * 16);
    hr = device->CreateBuffer(&cbPSDesc, nullptr, m_constantBufferPS.GetAddressOf());

    if (FAILED(hr))
    {
        // エラーログを出力
        OutputDebugStringA("FATAL ERROR: Failed to create m_constantBufferPS in Water_Simulation::Initialize.\n");
        // デバッグビルド時はここでアサート停止させる
        _ASSERT_EXPR(SUCCEEDED(hr), hrTrace(hr));
        // 失敗したので false を返して初期化を中断する
        return false;
    }



    // サンプラ (法線マップ・キューブマップ用)
    D3D11_SAMPLER_DESC sd{};
    sd.Filter = D3D11_FILTER_MIN_MAG_MIP_LINEAR;
    sd.AddressU = D3D11_TEXTURE_ADDRESS_WRAP;
    sd.AddressV = D3D11_TEXTURE_ADDRESS_WRAP;
    sd.AddressW = D3D11_TEXTURE_ADDRESS_WRAP;
    sd.ComparisonFunc = D3D11_COMPARISON_NEVER;
    sd.MinLOD = 0;
    sd.MaxLOD = D3D11_FLOAT32_MAX;
    hr = device->CreateSamplerState(&sd, m_linearSampler.GetAddressOf());
    _ASSERT_EXPR(SUCCEEDED(hr), hrTrace(hr));

    // 法線マップ読み込み（ファイルはプロジェクト内のパスに合わせてください）
    D3D11_TEXTURE2D_DESC texDesc{};
    TextureManager::instance()->loadTextureFromFile(device, L".\\Resources\\Texture\\Water\\Texture\\Water_002_NORM.DDS", m_normalMapSRV[0].GetAddressOf(), &texDesc);
    m_normalMapSRV[1] = m_normalMapSRV[0];
    m_normalMapSRV[2] = m_normalMapSRV[0];

    // 初期 PS パラメータを設定しておく
    m_psParams.normal0 = XMFLOAT4(0.02f, 0.01f, 12.0f, 0.6f);
    m_psParams.normal1 = XMFLOAT4(-0.01f, 0.02f, 24.0f, 0.3f);
    m_psParams.normal2 = XMFLOAT4(0.01f, -0.01f, 60.0f, 0.1f);
    m_psParams.misc = XMFLOAT4(0.02f, 0.24f, 1.2f, 0.0f); // F0, refractionScale, specIntensity
    m_psParams.waterTint = XMFLOAT4(0.015f, 0.05f, 0.08f, 0.40f);
    m_psParams.alphaParam = XMFLOAT4(0.10f, 0.70f, 0.0f, 0.0f);
    m_psParams.rippleParams = XMFLOAT4(1.0f, 0.0f, 0.0f, 0.0f);

    // 波の初期パラメータ
    m_waves[0] = { {1.0f, 0.2f}, 0.2f, 3.5f, 0.5f, 0.5f };
    m_waves[1] = { {0.7f, 0.7f}, 0.03f, 2.0f, 0.7f, 0.6f };
    m_waves[2] = { {-0.6f, 0.8f}, 0.015f, 1.0f, 0.9f, 0.6f };
    m_waves[3] = { {-0.2f, -1.0f}, 0.01f, 0.5f, 1.2f, 0.5f };

    // 波紋シミュレーションの初期化
    if (!m_rippleSim.Initialize(device, 2048, 2048)) // 波紋マップの解像度
    {
        OutputDebugStringA("FATAL ERROR: Failed to initialize RippleSimulation.\n");
        return false;
    }

    return true;
}




// --- 更新 ---
void Water_Simulation::Update(ID3D11DeviceContext* context, float elapsedTime,
    const XMMATRIX& world,
    const XMMATRIX& viewProjection,
    const XMFLOAT3& cameraPos)
{
    if (!m_paused) {
        m_time += elapsedTime;
        m_rippleSim.Update(context, elapsedTime);
    }

    CB_Water cb{};

    // ワールド行列に +Y の平行移動を後乗せ（ワールド空間で水面を持ち上げる）
    const XMMATRIX liftT = XMMatrixTranslation(0.0f, m_worldOffsetY, 0.0f);
    const XMMATRIX worldLifted = XMMatrixMultiply(world, liftT);

    XMStoreFloat4x4(&cb.gWorld, worldLifted);
    XMStoreFloat4x4(&cb.gViewProjection, viewProjection);

    cb.gCameraPos = cameraPos;
    cb._pad_cam = 0.0f;

    cb.gTime = m_time;
    cb.gGravity = 9.81f;
    cb.gWaveCount = 4u;
    cb._pad0 = 0.0f;

    // 波の全体スケール（セッターで調整可能）
    const float waveAmpScale = m_waveAmpScale;
    const float waveSteepScale = m_waveSteepScale;

    // メンバ変数から波のパラメータを設定
    for (int i = 0; i < 4; ++i)
    {
        cb.gWaves[i] = m_waves[i];
        cb.gWaves[i].amplitude *= waveAmpScale;
        cb.gWaves[i].steepness *= waveSteepScale;
    }

    context->UpdateSubresource(m_constantBufferVS.Get(), 0, nullptr, &cb, 0, 0);
}

// --- 描画 ---

void Water_Simulation::Draw(ID3D11DeviceContext* context,
    ID3D11ShaderResourceView* pSceneSRV,
    ID3D11ShaderResourceView* pSkyCubeSRV,
    ID3D11ShaderResourceView* pSSRReflectionSRV,
    ID3D11ShaderResourceView* pRippleDisplacementSRV) // 追加
{
    if (!context || !m_vertexBuffer || !m_indexBuffer) return;

    m_psParams.misc.w = (pSceneSRV == nullptr) ? 1.0f : 0.0f;
    context->UpdateSubresource(m_constantBufferPS.Get(), 0, nullptr, &m_psParams, 0, 0);

    UINT stride = sizeof(Vertex);
    UINT offset = 0;
    ID3D11Buffer* vb = m_vertexBuffer.Get();
    context->IASetVertexBuffers(0, 1, &vb, &stride, &offset);
    context->IASetIndexBuffer(m_indexBuffer.Get(), DXGI_FORMAT_R32_UINT, 0);
    context->IASetInputLayout(m_inputLayout.Get());
    context->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);

    context->VSSetShader(m_vertexShader.Get(), nullptr, 0);
    context->PSSetShader(m_pixelShader.Get(), nullptr, 0);

    context->VSSetConstantBuffers(6, 1, m_constantBufferVS.GetAddressOf());
    context->PSSetConstantBuffers(6, 1, m_constantBufferVS.GetAddressOf());
    context->PSSetConstantBuffers(7, 1, m_constantBufferPS.GetAddressOf());

    ID3D11ShaderResourceView* nm0 = m_normalMapSRV[0] ? m_normalMapSRV[0].Get() : nullptr;
    ID3D11ShaderResourceView* nm1 = m_normalMapSRV[1] ? m_normalMapSRV[1].Get() : nm0;
    ID3D11ShaderResourceView* nm2 = m_normalMapSRV[2] ? m_normalMapSRV[2].Get() : nm0;

    // t0-t2: normal maps, t3: scene color (屈折), t4: sky cube, t5: SSR, t6: ripple
    ID3D11ShaderResourceView* srvs[7] = { nm0, nm1, nm2, pSceneSRV, pSkyCubeSRV, pSSRReflectionSRV, pRippleDisplacementSRV };
    context->PSSetShaderResources(0, 7, srvs);
    context->VSSetShaderResources(6, 1, &pRippleDisplacementSRV); // VSにも波紋マップを設定

    ID3D11SamplerState* samp = m_linearSampler.Get();
    context->PSSetSamplers(1, 1, &samp);
    context->VSSetSamplers(1, 1, &samp); // VSにもサンプラーを設定

    context->DrawIndexed(m_indexCount, 0, 0);

    ID3D11ShaderResourceView* nullSRVs[7] = { nullptr };
    context->PSSetShaderResources(0, 7, nullSRVs);
    ID3D11ShaderResourceView* nullVsSRVs[1] = { nullptr };
    context->VSSetShaderResources(6, 1, nullVsSRVs);

    ID3D11SamplerState* nullSmp[1] = { nullptr };
    context->PSSetSamplers(1, 1, nullSmp);
    context->VSSetSamplers(1, 1, nullSmp); // VSのサンプラーも解除
}

void Water_Simulation::DrawDebugGui()
{
    if (ImGui::TreeNode("Gerstner Waves"))
    {
        ImGui::DragFloat("World Offset Y", &m_worldOffsetY, 0.01f);
        ImGui::SliderFloat("Global Amplitude", &m_waveAmpScale, 0.0f, 1.0f);
        ImGui::SliderFloat("Global Steepness", &m_waveSteepScale, 0.0f, 2.0f);

        for (int i = 0; i < 4; ++i)
        {
            char label[32];
            sprintf_s(label, "Wave %d", i);
            if (ImGui::TreeNode(label))
            {
                ImGui::DragFloat2("Direction", &m_waves[i].direction.x, 0.01f, -1.0f, 1.0f);
                ImGui::DragFloat("Amplitude", &m_waves[i].amplitude, 0.001f, 0.0f, 1.0f);
                ImGui::DragFloat("Wavelength", &m_waves[i].wavelength, 0.1f, 0.1f, 50.0f);
                ImGui::DragFloat("Speed", &m_waves[i].speed, 0.01f, 0.0f, 5.0f);
                ImGui::DragFloat("Steepness", &m_waves[i].steepness, 0.01f, 0.0f, 2.0f);
                ImGui::TreePop();
            }
        }
        ImGui::TreePop();
    }

    if (ImGui::TreeNode("Shading"))
    {
        ImGui::ColorEdit3("Tint", &m_psParams.waterTint.x);
        ImGui::SliderFloat("Absorption", &m_psParams.waterTint.w, 0.0f, 10.0f);
        ImGui::SliderFloat("Fresnel (F0)", &m_psParams.misc.x, 0.0f, 1.0f);
        ImGui::SliderFloat("Refraction", &m_psParams.misc.y, 0.0f, 1.0f);
        ImGui::SliderFloat("Specular", &m_psParams.misc.z, 0.0f, 5.0f);
        ImGui::SliderFloat("Alpha Min", &m_psParams.alphaParam.x, 0.0f, 1.0f);
        ImGui::SliderFloat("Alpha Max", &m_psParams.alphaParam.y, 0.0f, 1.0f);
        ImGui::TreePop();
    }

    if (ImGui::TreeNode("Normal Maps"))
    {
        ImGui::Text("Normal 0 (Scroll, Tile, Strength)");
        ImGui::DragFloat2("Scroll##N0", &m_psParams.normal0.x, 0.001f);
        ImGui::DragFloat("Tile##N0", &m_psParams.normal0.z, 0.1f, 0.0f, 100.0f);
        ImGui::DragFloat("Strength##N0", &m_psParams.normal0.w, 0.01f, 0.0f, 2.0f);

        ImGui::Text("Normal 1 (Scroll, Tile, Strength)");
        ImGui::DragFloat2("Scroll##N1", &m_psParams.normal1.x, 0.001f);
        ImGui::DragFloat("Tile##N1", &m_psParams.normal1.z, 0.1f, 0.0f, 100.0f);
        ImGui::DragFloat("Strength##N1", &m_psParams.normal1.w, 0.01f, 0.0f, 2.0f);

        ImGui::Text("Normal 2 (Scroll, Tile, Strength)");
        ImGui::DragFloat2("Scroll##N2", &m_psParams.normal2.x, 0.001f);
        ImGui::DragFloat("Tile##N2", &m_psParams.normal2.z, 0.1f, 0.0f, 100.0f);
        ImGui::DragFloat("Strength##N2", &m_psParams.normal2.w, 0.01f, 0.0f, 2.0f);
        ImGui::TreePop();
    }

    if (ImGui::TreeNode("Ripple Simulation"))
    {
        ImGui::SliderFloat("Ripple Scale", &m_psParams.rippleParams.x, 0.0f, 5.0f);
        ImGui::SliderFloat("Wave Speed", &m_rippleSim.GetWaveSpeed(), 1.0f, 100.0f);
        ImGui::SliderFloat("Damping", &m_rippleSim.GetDamping(), 0.0f, 5.0f);
        ImGui::TreePop();
    }
}