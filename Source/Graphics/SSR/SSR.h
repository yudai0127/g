#pragma once
#include <d3d11.h>
#include <wrl.h>
#include <DirectXMath.h>

class ScreenSpaceReflection
{
public:
    struct CameraCB {
        DirectX::XMFLOAT4X4 ssr_view;
        DirectX::XMFLOAT4X4 ssr_proj;
        DirectX::XMFLOAT4X4 ssr_inv_view;
        DirectX::XMFLOAT4X4 ssr_inv_proj;
        DirectX::XMFLOAT2 ssr_inv_screen_size;
        float ssr_near;
        float ssr_far;
    };
    struct ParamCB {
        float screen_space_reflection_max_distance;
        int   screen_space_reflection_iteration;
        float screen_space_reflection_tickness;
        int   screen_space_reflection_flags;
        int   screen_space_reflection_binary_search;
        float screen_space_reflection_stride;
        float screen_space_reflection_fade_start;
        float screen_space_reflection_fade_end;
    };

    bool Initialize(ID3D11Device* dev);
    void Resize(ID3D11Device* dev, UINT w, UINT h);
    void UpdateConstants(ID3D11DeviceContext* dc,
        const DirectX::XMFLOAT4X4& view,
        const DirectX::XMFLOAT4X4& proj,
        float nearZ, float farZ,
        UINT screenW, UINT screenH,
        const ParamCB& params);
    void Execute(ID3D11DeviceContext* dc,
        ID3D11ShaderResourceView* sceneColorSRV,
        ID3D11ShaderResourceView* normalRoughnessSRV,
        ID3D11ShaderResourceView* depthSRV);

    ID3D11ShaderResourceView* GetResultSRV() const { return m_resultSRV.Get(); }

private:
    Microsoft::WRL::ComPtr<ID3D11Buffer> m_cbCamera;
    Microsoft::WRL::ComPtr<ID3D11Buffer> m_cbParam;
    Microsoft::WRL::ComPtr<ID3D11VertexShader> m_vs;
    Microsoft::WRL::ComPtr<ID3D11PixelShader>  m_ps;

    Microsoft::WRL::ComPtr<ID3D11Texture2D> m_resultTex;
    Microsoft::WRL::ComPtr<ID3D11RenderTargetView> m_resultRTV;
    Microsoft::WRL::ComPtr<ID3D11ShaderResourceView> m_resultSRV;

    UINT m_w = 0, m_h = 0;
};
