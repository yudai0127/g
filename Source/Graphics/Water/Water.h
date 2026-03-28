#pragma once
#include <d3d11.h>
#include <wrl.h>
#include <directxmath.h>
#include <cstdint>


// Forward declaration
class Water_Simulation;

//================================================================================
// RippleSimulation: 計算シェーダーによる波紋シミュレーション
//================================================================================
class RippleSimulation
{
public:
    RippleSimulation();
    ~RippleSimulation();

    bool Initialize(ID3D11Device* device, uint32_t width, uint32_t height);
    void Update(ID3D11DeviceContext* context, float dt);
    void InjectRipple(ID3D11DeviceContext* context, const DirectX::XMFLOAT2& center, float strength, float radius);

    ID3D11ShaderResourceView* GetDisplacementMap() const {
        return m_srvs[m_currentBufferIdx].Get();
    }
    uint32_t GetWidth()  const { return m_width; }
    uint32_t GetHeight() const { return m_height; }
    // ImGui用にパラメータを公開
    float& GetWaveSpeed() { return m_simParams.c; }
    float& GetDamping() { return m_simParams.damping; }

private:
    struct SimCB
    {
        DirectX::XMFLOAT2 texel;
        float dt;
        float c;
        float damping;
        DirectX::XMFLOAT3 _pad;
    };

    SimCB m_simParams{}; // パラメータをメンバ変数として保持

    struct InjectCB
    {
        DirectX::XMUINT2 center;
        float velocity;
        float radius;
        float falloff;
        DirectX::XMFLOAT3 _pad;
    };

    uint32_t m_width = 0, m_height = 0;
    uint32_t m_currentBufferIdx = 0;

    // Compute Shaders
    Microsoft::WRL::ComPtr<ID3D11ComputeShader> m_simCS;
    Microsoft::WRL::ComPtr<ID3D11ComputeShader> m_injectCS;

    // Constant Buffers
    Microsoft::WRL::ComPtr<ID3D11Buffer> m_simCB;
    Microsoft::WRL::ComPtr<ID3D11Buffer> m_injectCB;

    // Simulation Textures (ping-pong)
    Microsoft::WRL::ComPtr<ID3D11Texture2D> m_textures[2];
    Microsoft::WRL::ComPtr<ID3D11ShaderResourceView> m_srvs[2];
    Microsoft::WRL::ComPtr<ID3D11UnorderedAccessView> m_uavs[2];
};


class Water_Simulation
{
public:
    Water_Simulation();
    ~Water_Simulation();

    // 初期化（メッシュ作成、シェーダーロード、バッファ作成）
    // gridWidth/Height は水面メッシュの分割数です
    bool Initialize(ID3D11Device* device, uint32_t gridWidth, uint32_t gridHeight);

    // 更新（時間更新、CBuffer更新）
    void Update(ID3D11DeviceContext* context, float elapsedTime,
        const DirectX::XMMATRIX& world,
        const DirectX::XMMATRIX& viewProjection,
        const DirectX::XMFLOAT3& cameraPos);

    // 描画（リソース設定、DrawIndexedコール）
    // GameSceneから屈折用のシーンテクスチャと空のキューブマップを受け取ります
    void Draw(ID3D11DeviceContext* context,
        ID3D11ShaderResourceView* pSceneSRV,
        ID3D11ShaderResourceView* pSkyCubeSRV,
        ID3D11ShaderResourceView* pSSRReflectionSRV,
        ID3D11ShaderResourceView* pRippleDisplacementSRV); // ← 追加

    void SetPaused(bool paused) { m_paused = paused; }

    // ImGui描画用のメソッド
    void DrawDebugGui();

    // Vertex layout used by HLSL VSInput
    struct Vertex
    {
        DirectX::XMFLOAT3 pos;
        DirectX::XMFLOAT3 nrm;
        DirectX::XMFLOAT2 uv;
    };

    // CPU-side constant buffer layout (must match HLSL WaterCB)
    struct CB_Wave
    {
        DirectX::XMFLOAT2 direction;
        float amplitude;
        float wavelength;
        float speed;
        float steepness;
        float _pad[2];
    };

    struct CB_Water
    {
        DirectX::XMFLOAT4X4 gWorld;
        DirectX::XMFLOAT4X4 gViewProjection;
        DirectX::XMFLOAT3   gCameraPos;
        float      _pad_cam;

        float      gTime;
        float      gGravity;
        uint32_t   gWaveCount;
        float      _pad0;

        CB_Wave    gWaves[8];
    };


    struct PSParams
    {
        DirectX::XMFLOAT4 normal0;
        DirectX::XMFLOAT4 normal1;
        DirectX::XMFLOAT4 normal2;
        DirectX::XMFLOAT4 misc;

        DirectX::XMFLOAT4 waterTint;
        DirectX::XMFLOAT4 alphaParam;
        DirectX::XMFLOAT4 rippleParams;
    };

    // 波紋シミュレーションのインスタンスを取得
    RippleSimulation* GetRippleSimulation() { return &m_rippleSim; }

    DirectX::XMFLOAT2 GetWorldSize() const { return { m_worldSizeX, m_worldSizeZ }; }

    DirectX::XMFLOAT3 GetWorldCenter() const { return m_worldCenter; } 

    
    PSParams m_psParams{};
    CB_Wave m_waves[4]{};
    float m_worldOffsetY = 0.25f;   // 水面のベース高さ (+Y)
    float m_waveAmpScale = 0.10f;
    float m_waveSteepScale = 0.50f;

private:
    // メッシュ関連
    Microsoft::WRL::ComPtr<ID3D11Buffer> m_vertexBuffer;
    Microsoft::WRL::ComPtr<ID3D11Buffer> m_indexBuffer;
    uint32_t m_indexCount;

    // シェーダー関連
    Microsoft::WRL::ComPtr<ID3D11VertexShader> m_vertexShader;
    Microsoft::WRL::ComPtr<ID3D11PixelShader> m_pixelShader;
    Microsoft::WRL::ComPtr<ID3D11InputLayout> m_inputLayout;

    // 定数バッファ
    Microsoft::WRL::ComPtr<ID3D11Buffer> m_constantBufferVS; // b6
    Microsoft::WRL::ComPtr<ID3D11Buffer> m_constantBufferPS; // b7

    // テクスチャリソース（法線マップなど）
    Microsoft::WRL::ComPtr<ID3D11ShaderResourceView> m_normalMapSRV[3];
    Microsoft::WRL::ComPtr<ID3D11SamplerState> m_linearSampler;

    // ヘルパー（メッシュ作成）
    bool CreateGridMesh(ID3D11Device* device, uint32_t gridWidth, uint32_t gridHeight);

    bool  m_paused = false;
    float m_time = 0.0f;

    float m_worldSizeX = 240.0f;
    float m_worldSizeZ = 240.0f;
    DirectX::XMFLOAT3 m_worldCenter{ 0.0f, 0.0f, 0.0f }; 
    // 波紋シミュレーション
    RippleSimulation m_rippleSim;
};