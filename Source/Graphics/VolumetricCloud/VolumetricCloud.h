#pragma once
#include <d3d11.h>
#include <wrl.h>
#include <DirectXMath.h>
#include "Graphics/ShaderConstants.h"

#define HIGH_FREQ_WORLEY_DIMENSIONS 32
#define HIGH_FREQ_WORLEY_NUMTHREADS 8
#define LOW_FREQ_PERLIN_WORLEY_DIMENSIONS 128
#define LOW_FREQ_PERLIN_WORLEY_NUMTHREADS 8

class VolumetricCloud
{
public:
    VolumetricCloud(ID3D11Device* device, const wchar_t* filename/*weather map*/);
    VolumetricCloud(const VolumetricCloud& rhs) = delete;
    VolumetricCloud& operator=(const VolumetricCloud& rhs) = delete;
    VolumetricCloud(VolumetricCloud&&) noexcept = delete;
    VolumetricCloud& operator=(VolumetricCloud&&) noexcept = delete;
    virtual ~VolumetricCloud() = default;


    ID3D11ShaderResourceView* getWeatherTextureSRV() const { return weather_shader_resource_view.Get(); }


    //void blit(ID3D11DeviceContext* immediate_context, ID3D11ShaderResourceView* sky_cubemap_srv, ID3D11ShaderResourceView* transmittance_srv, const AtmosphereConstants& atmosphere_data);

    void blit(ID3D11DeviceContext* immediate_context, ID3D11ShaderResourceView* sky_cubemap_srv, ID3D11ShaderResourceView* transmittance_srv, ID3D11ShaderResourceView* irradiance_srv, const AtmosphereConstants& atmosphere_data);

    // クラウドシャドウマップ生成
    void generateCloudShadow(ID3D11DeviceContext* immediate_context);
    ID3D11ShaderResourceView* getCloudShadowSRV() const { return cloud_shadow_srv.Get(); }

    AtmosphereConstants atmosphere_constants_data;




    struct VOLUMETRIC_CLOUD_CONSTANT_BUFFER
    {
        DirectX::XMFLOAT2 wind_direction = { 1.0f, 0.0f };
        DirectX::XMFLOAT2 cloud_altitudes_min_max = { 6372.5f, 6600.0f };
        float wind_speed = 0.2f;



        float density_scale = 1.13f;

        float cloud_coverage_scale = 0.4f;
        float rain_cloud_absorption_scale = 0.5f;
        float cloud_type_scale = 0.25f;

        float horizon_distance_scale = 0.8f;



        float low_frequency_perlin_worley_sampling_scale = 0.005f;


        float high_frequency_worley_sampling_scale = 0.5f;

        float cloud_density_long_distance_scale = 18.0f;
        int enable_powdered_sugar_efffect = false;

        int ray_marching_steps = 64;
        int auto_ray_marching_steps = true;
        float time;
    };

    VOLUMETRIC_CLOUD_CONSTANT_BUFFER volumetric_cloud_constant_data;
private:
    Microsoft::WRL::ComPtr<ID3D11VertexShader> vertex_shader;
    Microsoft::WRL::ComPtr<ID3D11PixelShader> pixel_shader;
    Microsoft::WRL::ComPtr<ID3D11ComputeShader> low_freq_perlin_worley_cs;
    Microsoft::WRL::ComPtr<ID3D11ComputeShader> high_freq_worley_cs;

    Microsoft::WRL::ComPtr<ID3D11Buffer> volumetric_cloud_constant_buffer;
    Microsoft::WRL::ComPtr<ID3D11Buffer> atmosphere_constant_buffer;
    /*
        low_frequency_perlin_worley_texture
        r channel is perln-worley noise, gba channels are worley noise at increasing frequencies
    */
    Microsoft::WRL::ComPtr<ID3D11ShaderResourceView> low_freq_perlin_worley_shader_resource_view;
    /*
        low_frequency_perlin_worley_texture
        rgb channels are worley noise at increasing frequencies
    */
    Microsoft::WRL::ComPtr<ID3D11ShaderResourceView> high_freq_worley_shader_resource_view;
    /*
        weather_texture
        - cloud coverage(r channel): the precentage of cloud coverage in the sky
        - precipitation(g channel): the chance that the cloud overhead will produce rain
        - cloud type(b channel): a value of 0.0 indicates stratus, 0.5 indicates stratocumulus, and 1.0 indicate cumulus cloud
    */
    Microsoft::WRL::ComPtr<ID3D11ShaderResourceView> weather_shader_resource_view;
    Microsoft::WRL::ComPtr<ID3D11ShaderResourceView> curl_noise_shader_resource_view;

    Microsoft::WRL::ComPtr<ID3D11SamplerState> sampler_state;
    Microsoft::WRL::ComPtr<ID3D11RasterizerState> rasterizer_state;
    Microsoft::WRL::ComPtr<ID3D11DepthStencilState> depth_stencil_state;
    Microsoft::WRL::ComPtr<ID3D11BlendState> blend_state;

    // Shadow Map Resources
    Microsoft::WRL::ComPtr<ID3D11PixelShader> cloud_shadow_ps;
    Microsoft::WRL::ComPtr<ID3D11RenderTargetView> cloud_shadow_rtv;
    Microsoft::WRL::ComPtr<ID3D11ShaderResourceView> cloud_shadow_srv;
    Microsoft::WRL::ComPtr<ID3D11Texture2D> cloud_shadow_texture;
};