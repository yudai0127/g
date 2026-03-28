#pragma once
#include <d3d11.h>
#include <wrl.h>
#include <DirectXMath.h>
#include "../ShaderConstants.h"

class VolumetricFog
{
public:
    VolumetricFog(ID3D11Device* device);
    ~VolumetricFog() = default;

    struct VOLUMETRIC_FOG_CONSTANT_BUFFER
    {
        float fog_color[4] = { 1.000f, 0.965f, 0.902f, 1.000f };

        float fog_density = 0.01f;
        float fog_height_falloff = 0.005f;
        float ground_level = 0.0f;
        float fog_cutoff_distance = 2000.0f;

        float mie_scattering_coef = 0.85f;
        int enable_dither = 0;
        float time_scale = 0.02f;
        float noise_scale = 0.03f;

        float time = 0.0f;
        float multi_scatter_strength = 0.2f;
        float ambient_boost = 0.0f;
        float _padding0;

        float wind_direction[3] = { 0.35f, 0.05f, 0.20f };
        float wind_speed = 2.0f;

        
    };

    void blit(
        ID3D11DeviceContext* immediate_context,
        ID3D11ShaderResourceView* depth_srv,
        ID3D11ShaderResourceView** shadow_srv,
        ID3D11ShaderResourceView* cloud_shadow_srv,
        ID3D11RenderTargetView* current_rtv,
        ID3D11DepthStencilView* current_dsv);
   void resize(ID3D11Device* device, uint32_t width, uint32_t height);

    VOLUMETRIC_FOG_CONSTANT_BUFFER volumetric_fog_constant_data{};
    SceneConstants scene_constants{};
    CascadeConstants cascade_constants{};
    AtmosphereConstants atmosphere_constants_data{};

private:
    Microsoft::WRL::ComPtr<ID3D11VertexShader> vertex_shader;
    Microsoft::WRL::ComPtr<ID3D11PixelShader> pixel_shader;
    Microsoft::WRL::ComPtr<ID3D11PixelShader> upscale_pixel_shader;
    Microsoft::WRL::ComPtr<ID3D11Buffer> volumetric_fog_constant_buffer;
    Microsoft::WRL::ComPtr<ID3D11Buffer> scene_constant_buffer;
    Microsoft::WRL::ComPtr<ID3D11Buffer> cascade_constant_buffer;
    Microsoft::WRL::ComPtr<ID3D11Buffer> atmosphere_constant_buffer;
    Microsoft::WRL::ComPtr<ID3D11SamplerState> sampler_state;
    Microsoft::WRL::ComPtr<ID3D11SamplerState> point_sampler_state;
    Microsoft::WRL::ComPtr<ID3D11SamplerState> comparison_sampler_state;
    Microsoft::WRL::ComPtr<ID3D11RasterizerState> rasterizer_state;
    Microsoft::WRL::ComPtr<ID3D11DepthStencilState> depth_stencil_state;
    Microsoft::WRL::ComPtr<ID3D11BlendState> blend_state;
    Microsoft::WRL::ComPtr<ID3D11ShaderResourceView> noise_texture_srv;
    Microsoft::WRL::ComPtr<ID3D11Texture2D> lowResTexture;
    Microsoft::WRL::ComPtr<ID3D11RenderTargetView> lowResRTV;
    Microsoft::WRL::ComPtr<ID3D11ShaderResourceView> lowResSRV;
    uint32_t m_width = 0;
    uint32_t m_height = 0;
    const float downscaleFactor = 2.0f;
};