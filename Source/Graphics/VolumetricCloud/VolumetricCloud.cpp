#include "VolumetricCloud.h"
#include "misc.h"
#include "Graphics/Shader.h"
#include "Graphics/Texture.h"
#include "Graphics/DeviceManager.h"



VolumetricCloud::VolumetricCloud(ID3D11Device* device, const wchar_t* filename)
{
	HRESULT hr = S_OK;

	TextureManager::instance()->loadTextureFromFile(device, L".\\Resources\\Sprite\\low_freq_perlin_worley.dds", low_freq_perlin_worley_shader_resource_view.GetAddressOf(), nullptr);
	_ASSERT_EXPR(SUCCEEDED(hr), hrTrace(hr));


	TextureManager::instance()->loadTextureFromFile(device, L".\\Resources\\Sprite\\high_freq_worley.dds", high_freq_worley_shader_resource_view.GetAddressOf(), nullptr);
	_ASSERT_EXPR(SUCCEEDED(hr), hrTrace(hr));



	TextureManager::instance()->loadTextureFromFile(device, filename, weather_shader_resource_view.GetAddressOf(), nullptr);
	TextureManager::instance()->loadTextureFromFile(device, L".\\Resources\\Texture\\curl_noise.png", curl_noise_shader_resource_view.GetAddressOf(), nullptr);

	//シェダー読み込み
	ShaderManager::instance()->createPsFromCso(device, ".\\Shader\\VolumetricCloud_PS.cso", pixel_shader.GetAddressOf());
	ShaderManager::instance()->createVsFromCso(device, ".\\Shader\\VolumetricCloud_VS.cso", vertex_shader.GetAddressOf(), nullptr, nullptr, 0);

	// シャドウマップ生成用シェーダー
	ShaderManager::instance()->createPsFromCso(device, ".\\Shader\\CloudShadowGen_PS.cso", cloud_shadow_ps.GetAddressOf());

	//定数バッファの作成
	D3D11_BUFFER_DESC buffer_desc{};
	buffer_desc.ByteWidth = (sizeof(VOLUMETRIC_CLOUD_CONSTANT_BUFFER) + 0x0f) & ~0x0f;
	buffer_desc.Usage = D3D11_USAGE_DEFAULT;
	buffer_desc.BindFlags = D3D11_BIND_CONSTANT_BUFFER;
	hr = device->CreateBuffer(&buffer_desc, NULL, volumetric_cloud_constant_buffer.ReleaseAndGetAddressOf());
	_ASSERT_EXPR(SUCCEEDED(hr), hrTrace(hr));

	buffer_desc.ByteWidth = (sizeof(AtmosphereConstants) + 0x0f) & ~0x0f; // サイズをVolumetricCloud.hのものに合わせる
	buffer_desc.Usage = D3D11_USAGE_DEFAULT;
	buffer_desc.BindFlags = D3D11_BIND_CONSTANT_BUFFER;
	hr = device->CreateBuffer(&buffer_desc, NULL, atmosphere_constant_buffer.ReleaseAndGetAddressOf());
	_ASSERT_EXPR(SUCCEEDED(hr), hrTrace(hr));

	D3D11_SAMPLER_DESC sampler_desc{};
	sampler_desc.Filter = D3D11_FILTER_MIN_MAG_MIP_LINEAR;
	sampler_desc.AddressU = D3D11_TEXTURE_ADDRESS_MIRROR;
	sampler_desc.AddressV = D3D11_TEXTURE_ADDRESS_MIRROR;
	sampler_desc.AddressW = D3D11_TEXTURE_ADDRESS_MIRROR;
	sampler_desc.BorderColor[0] = 0;
	sampler_desc.BorderColor[1] = 0;
	sampler_desc.BorderColor[2] = 0;
	sampler_desc.BorderColor[3] = 0;
	hr = device->CreateSamplerState(&sampler_desc, sampler_state.ReleaseAndGetAddressOf());
	_ASSERT_EXPR(SUCCEEDED(hr), hrTrace(hr));

	// ラスタライザーステートの作成
	D3D11_RASTERIZER_DESC rasterizer_desc{};
	rasterizer_desc.FillMode = D3D11_FILL_SOLID;
	rasterizer_desc.CullMode = D3D11_CULL_NONE;
	rasterizer_desc.FrontCounterClockwise = TRUE;
	rasterizer_desc.DepthClipEnable = TRUE;
	rasterizer_desc.AntialiasedLineEnable = TRUE;
	hr = device->CreateRasterizerState(&rasterizer_desc, rasterizer_state.ReleaseAndGetAddressOf());
	_ASSERT_EXPR(SUCCEEDED(hr), hrTrace(hr));

	// デプスステンシルステートの作成
	D3D11_DEPTH_STENCIL_DESC depth_stencil_desc{};
	depth_stencil_desc.DepthEnable = FALSE;
	depth_stencil_desc.DepthWriteMask = D3D11_DEPTH_WRITE_MASK_ZERO;
	depth_stencil_desc.DepthFunc = D3D11_COMPARISON_LESS_EQUAL;
	hr = device->CreateDepthStencilState(&depth_stencil_desc, depth_stencil_state.ReleaseAndGetAddressOf());
	_ASSERT_EXPR(SUCCEEDED(hr), hrTrace(hr));

	// ブレンドステートの作成
	D3D11_BLEND_DESC blend_desc{};
	blend_desc.RenderTarget[0].BlendEnable = FALSE;
	blend_desc.RenderTarget[0].SrcBlend = D3D11_BLEND_ONE;
	blend_desc.RenderTarget[0].DestBlend = D3D11_BLEND_ZERO;
	blend_desc.RenderTarget[0].RenderTargetWriteMask = D3D11_COLOR_WRITE_ENABLE_ALL;
	hr = device->CreateBlendState(&blend_desc, blend_state.ReleaseAndGetAddressOf());
	_ASSERT_EXPR(SUCCEEDED(hr), hrTrace(hr));

	// シャドウマップ用テクスチャ・RTV・SRV作成
	{
		D3D11_TEXTURE2D_DESC shadow_desc = {};
		shadow_desc.Width = 1024;
		shadow_desc.Height = 1024;
		shadow_desc.MipLevels = 1;
		shadow_desc.ArraySize = 1;
		shadow_desc.Format = DXGI_FORMAT_R16_FLOAT; // 透過率(0.0-1.0)を保存
		shadow_desc.SampleDesc.Count = 1;
		shadow_desc.Usage = D3D11_USAGE_DEFAULT;
		shadow_desc.BindFlags = D3D11_BIND_RENDER_TARGET | D3D11_BIND_SHADER_RESOURCE;
		hr = device->CreateTexture2D(&shadow_desc, nullptr, cloud_shadow_texture.GetAddressOf());
		_ASSERT_EXPR(SUCCEEDED(hr), hrTrace(hr));

		D3D11_RENDER_TARGET_VIEW_DESC rtv_desc = {};
		rtv_desc.Format = shadow_desc.Format;
		rtv_desc.ViewDimension = D3D11_RTV_DIMENSION_TEXTURE2D;
		hr = device->CreateRenderTargetView(cloud_shadow_texture.Get(), &rtv_desc, cloud_shadow_rtv.GetAddressOf());
		_ASSERT_EXPR(SUCCEEDED(hr), hrTrace(hr));

		D3D11_SHADER_RESOURCE_VIEW_DESC srv_desc = {};
		srv_desc.Format = shadow_desc.Format;
		srv_desc.ViewDimension = D3D11_SRV_DIMENSION_TEXTURE2D;
		srv_desc.Texture2D.MostDetailedMip = 0;
		srv_desc.Texture2D.MipLevels = 1;
		hr = device->CreateShaderResourceView(cloud_shadow_texture.Get(), &srv_desc, cloud_shadow_srv.GetAddressOf());
		_ASSERT_EXPR(SUCCEEDED(hr), hrTrace(hr));
	}
}

void VolumetricCloud::blit(ID3D11DeviceContext* immediate_context, ID3D11ShaderResourceView* sky_cubemap_srv, ID3D11ShaderResourceView* transmittance_srv, ID3D11ShaderResourceView* irradiance_srv, const AtmosphereConstants& atmosphere_data)
{
	this->atmosphere_constants_data = atmosphere_data;
	// ステートを保存
	Microsoft::WRL::ComPtr<ID3D11RasterizerState> old_rasterizer_state;
	immediate_context->RSGetState(old_rasterizer_state.GetAddressOf());
	Microsoft::WRL::ComPtr<ID3D11DepthStencilState> old_depth_stencil_state;
	UINT old_stencil_ref;
	immediate_context->OMGetDepthStencilState(old_depth_stencil_state.GetAddressOf(), &old_stencil_ref);
	Microsoft::WRL::ComPtr<ID3D11BlendState> old_blend_state;
	FLOAT old_blend_factor[4];
	UINT old_sample_mask;
	immediate_context->OMGetBlendState(old_blend_state.GetAddressOf(), old_blend_factor, &old_sample_mask);

	// ステートを設定
	immediate_context->RSSetState(rasterizer_state.Get());
	immediate_context->OMSetDepthStencilState(depth_stencil_state.Get(), 0);
	immediate_context->OMSetBlendState(blend_state.Get(), nullptr, 0xffffffff);


	immediate_context->UpdateSubresource(volumetric_cloud_constant_buffer.Get(), 0, 0, &volumetric_cloud_constant_data, 0, 0);
	immediate_context->UpdateSubresource(atmosphere_constant_buffer.Get(), 0, 0, &atmosphere_constants_data, 0, 0);
	ID3D11Buffer* constant_buffers[] = { atmosphere_constant_buffer.Get(), volumetric_cloud_constant_buffer.Get() };
	immediate_context->PSSetConstantBuffers(3, 1, constant_buffers);
	immediate_context->PSSetConstantBuffers(8, 1, &constant_buffers[1]);

	// t0, t1, t2, t3 にノイズテクスチャ等を設定
	ID3D11ShaderResourceView* shader_resource_views[] =
	{
		low_freq_perlin_worley_shader_resource_view.Get(),
		high_freq_worley_shader_resource_view.Get(),
		weather_shader_resource_view.Get(),
		curl_noise_shader_resource_view.Get(),
	};
	immediate_context->PSSetShaderResources(0, 1, &sky_cubemap_srv);

	immediate_context->PSSetShaderResources(1, _countof(shader_resource_views), shader_resource_views);

	immediate_context->PSSetShaderResources(5, 1, &transmittance_srv);

	immediate_context->PSSetShaderResources(6, 1, &irradiance_srv); // t6: irradiance_texture を設定


	ID3D11SamplerState* s = sampler_state.Get();
	ID3D11SamplerState* samplers[6] = { s, s, s, s, s, s };


	immediate_context->PSSetSamplers(0, 6, samplers);

	immediate_context->VSSetShader(vertex_shader.Get(), nullptr, 0);
	immediate_context->PSSetShader(pixel_shader.Get(), nullptr, 0);

	immediate_context->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLESTRIP);
	immediate_context->IASetInputLayout(nullptr);

	immediate_context->Draw(4, 0); // 雲を描画


	ID3D11ShaderResourceView* null_shader_resource_views[5] = {}; // 配列のサイズを 5 に
	immediate_context->PSSetShaderResources(0, 5, null_shader_resource_views); // 解除する数を 5 に


	immediate_context->VSSetShader(nullptr, nullptr, 0);
	immediate_context->PSSetShader(nullptr, nullptr, 0);

	immediate_context->RSSetState(old_rasterizer_state.Get());
	immediate_context->OMSetDepthStencilState(old_depth_stencil_state.Get(), old_stencil_ref);
	immediate_context->OMSetBlendState(old_blend_state.Get(), old_blend_factor, old_sample_mask);
}

void VolumetricCloud::generateCloudShadow(ID3D11DeviceContext* immediate_context)
{
	// ステート保存
	D3D11_VIEWPORT old_vp;
	UINT num_vp = 1;
	immediate_context->RSGetViewports(&num_vp, &old_vp);

	Microsoft::WRL::ComPtr<ID3D11RenderTargetView> old_rtv;
	Microsoft::WRL::ComPtr<ID3D11DepthStencilView> old_dsv;
	immediate_context->OMGetRenderTargets(1, old_rtv.GetAddressOf(), old_dsv.GetAddressOf());

	// レンダーターゲット設定
	ID3D11RenderTargetView* rtv = cloud_shadow_rtv.Get();
	immediate_context->OMSetRenderTargets(1, &rtv, nullptr);

	// クリア (1.0 = 透過率100% = 影なし)
	float clearColor[] = { 1.0f, 1.0f, 1.0f, 1.0f };
	immediate_context->ClearRenderTargetView(rtv, clearColor);

	// ビューポート設定
	D3D11_VIEWPORT vp = {};
	vp.Width = 1024.0f;
	vp.Height = 1024.0f;
	vp.MinDepth = 0.0f;
	vp.MaxDepth = 1.0f;
	immediate_context->RSSetViewports(1, &vp);

	// 定数バッファ更新
	immediate_context->UpdateSubresource(volumetric_cloud_constant_buffer.Get(), 0, 0, &volumetric_cloud_constant_data, 0, 0);
	immediate_context->PSSetConstantBuffers(8, 1, volumetric_cloud_constant_buffer.GetAddressOf());

	// リソースバインド (ノイズ、Weather)
	ID3D11ShaderResourceView* srvs[] = {
		low_freq_perlin_worley_shader_resource_view.Get(),
		high_freq_worley_shader_resource_view.Get(),
		weather_shader_resource_view.Get(),
		curl_noise_shader_resource_view.Get(),
	};
	// t1, t2, t3, t4
	immediate_context->PSSetShaderResources(1, _countof(srvs), srvs);

	// サンプラー
	ID3D11SamplerState* s = sampler_state.Get();
	ID3D11SamplerState* samplers[6] = { s, s, s, s, s, s };
	immediate_context->PSSetSamplers(0, 6, samplers);

	// シェーダー設定 (VSは使い回し)
	immediate_context->VSSetShader(vertex_shader.Get(), nullptr, 0);
	immediate_context->PSSetShader(cloud_shadow_ps.Get(), nullptr, 0);

	// 描画
	immediate_context->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLESTRIP);
	immediate_context->Draw(4, 0);

	// 解除
	ID3D11ShaderResourceView* null_srvs[_countof(srvs)] = {};
	immediate_context->PSSetShaderResources(1, _countof(srvs), null_srvs);
	immediate_context->PSSetShader(nullptr, nullptr, 0);

	// ステート復元
	immediate_context->RSSetViewports(1, &old_vp);
	immediate_context->OMSetRenderTargets(1, old_rtv.GetAddressOf(), old_dsv.Get());
}