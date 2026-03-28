#pragma once
#include <d3d11.h>
#include <wrl.h>
#include <directxmath.h>
#include "Graphics/ShaderConstants.h"

class sky_map
{
public:
	// プロシージャルスカイでは特定のテクスチャファイルは不要なため。
	// もしテクスチャベースと共存させる場合は、引数をオプションにするなどの対応をします。
	sky_map(ID3D11Device* device);
	virtual ~sky_map() = default;
	sky_map(const sky_map&) = delete;
	sky_map& operator =(const sky_map&) = delete;
	sky_map(sky_map&&) noexcept = delete;
	sky_map& operator =(sky_map&&) noexcept = delete;

	void updateSky(ID3D11DeviceContext* immediate_context, const DirectX::XMFLOAT3& camera_position);

	
	void renderSky(ID3D11DeviceContext* immediate_context, const DirectX::XMFLOAT4X4& view_projection);
	
	void renderSky(ID3D11DeviceContext* immediate_context, const DirectX::XMFLOAT4X4& view_projection, ID3D11ShaderResourceView* moonTexture);

	Microsoft::WRL::ComPtr<ID3D11ShaderResourceView> shader_resource_view;

	Microsoft::WRL::ComPtr<ID3D11SamplerState> point_sampler;
	Microsoft::WRL::ComPtr<ID3D11SamplerState> linear_sampler;
	Microsoft::WRL::ComPtr<ID3D11SamplerState> anisotropic_sampler;

	ID3D11ShaderResourceView* getSkyCubemapSRV() { return sky_cubemap_srv.Get(); }

	// 外部から設定できるようにします。
	enum SkyType { TextureCube, Texture2D, Procedural };
	SkyType skyType = SkyType::Procedural; // デフォルトをプロシージャルに設定


	AtmosphereConstants atmosphere_constants_data;

	struct SkyMapConstants
	{
		DirectX::XMFLOAT4X4 inverse_view_projection;
		int sky_type;
	DirectX::XMFLOAT3 padding{};
	};
	SkyMapConstants sky_map_constants_data;

	const AtmosphereConstants& getAtmosphereConstants() const { return atmosphere_constants_data; }
private:
	Microsoft::WRL::ComPtr<ID3D11VertexShader> sky_map_vs; 
	Microsoft::WRL::ComPtr<ID3D11PixelShader> sky_map_ps; 
	Microsoft::WRL::ComPtr<ID3D11PixelShader> sky_box_ps; 
	Microsoft::WRL::ComPtr<ID3D11PixelShader>  sky_depth_ps;

	//CSとキューブマップリソースを追加 ---
	Microsoft::WRL::ComPtr<ID3D11ComputeShader> procedural_sky_cs; // ProceduralSkyCS.cso

	Microsoft::WRL::ComPtr<ID3D11Texture2D>          sky_cubemap_texture;
	Microsoft::WRL::ComPtr<ID3D11UnorderedAccessView> sky_cubemap_uav;
	Microsoft::WRL::ComPtr<ID3D11ShaderResourceView>  sky_cubemap_srv;
	UINT cubemap_resolution = 512; // CSで生成するキューブマップの解像度
	
	Microsoft::WRL::ComPtr<ID3D11Buffer> atmosphere_constant_buffer;
	Microsoft::WRL::ComPtr<ID3D11Buffer> sky_map_constant_buffer;

	Microsoft::WRL::ComPtr<ID3D11Buffer> constant_buffer;
	
	Microsoft::WRL::ComPtr<ID3D11RasterizerState> cull_none_rasterizer_state;
	Microsoft::WRL::ComPtr<ID3D11DepthStencilState> less_equal_depth_stencil_state;
	Microsoft::WRL::ComPtr<ID3D11DepthStencilState> depth_disabled_depth_stencil_state;
	Microsoft::WRL::ComPtr<ID3D11DepthStencilState> depth_write_less_depth_stencil_state; // 追加: 深度書き込み+LESS
	Microsoft::WRL::ComPtr<ID3D11BlendState> opaque_blend_state;

public:
	ID3D11Buffer* getConstantBuffer() const { return constant_buffer.Get(); }

	Microsoft::WRL::ComPtr<ID3D11Texture2D> transmittance_texture;
	Microsoft::WRL::ComPtr<ID3D11ShaderResourceView> transmittance_srv;
	Microsoft::WRL::ComPtr<ID3D11UnorderedAccessView> transmittance_uav;
	Microsoft::WRL::ComPtr<ID3D11ComputeShader> transmittance_cs;


	void updateTransmittance(ID3D11DeviceContext* context);
	ID3D11ShaderResourceView* getTransmittanceSRV() const { return transmittance_srv.Get(); }
	
};