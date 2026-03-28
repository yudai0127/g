#include "VolumetricFog.h"
#include "Graphics/Shader.h"
#include "Graphics/Texture.h"
#include "misc.h"

VolumetricFog::VolumetricFog(ID3D11Device* device)
{
	HRESULT hr = S_OK;

	// シェーダー読み込み
	ShaderManager::instance()->createVsFromCso(device, ".\\Shader\\VolumetricFog_VS.cso", vertex_shader.GetAddressOf(), nullptr, nullptr, 0);
	ShaderManager::instance()->createPsFromCso(device, ".\\Shader\\VolumetricFog_PS.cso", pixel_shader.GetAddressOf());
    ShaderManager::instance()->createPsFromCso(device, ".\\Shader\\VolumetricFogUpscale_PS.cso", upscale_pixel_shader.GetAddressOf());

	// 定数バッファの作成
	D3D11_BUFFER_DESC buffer_desc{};
	buffer_desc.ByteWidth = sizeof(VOLUMETRIC_FOG_CONSTANT_BUFFER);
	buffer_desc.Usage = D3D11_USAGE_DEFAULT;
	buffer_desc.BindFlags = D3D11_BIND_CONSTANT_BUFFER;
	hr = device->CreateBuffer(&buffer_desc, nullptr, volumetric_fog_constant_buffer.GetAddressOf());
	_ASSERT_EXPR(SUCCEEDED(hr), hrTrace(hr));

    buffer_desc.ByteWidth = sizeof(SceneConstants);
    hr = device->CreateBuffer(&buffer_desc, nullptr, scene_constant_buffer.GetAddressOf());
	_ASSERT_EXPR(SUCCEEDED(hr), hrTrace(hr));

	buffer_desc.ByteWidth = sizeof(CascadeConstants);
	hr = device->CreateBuffer(&buffer_desc, nullptr, cascade_constant_buffer.GetAddressOf());
	_ASSERT_EXPR(SUCCEEDED(hr), hrTrace(hr));

	buffer_desc.ByteWidth = sizeof(AtmosphereConstants);
	hr = device->CreateBuffer(&buffer_desc, nullptr, atmosphere_constant_buffer.GetAddressOf());
	_ASSERT_EXPR(SUCCEEDED(hr), hrTrace(hr));

	// サンプラーステートの作成
	D3D11_SAMPLER_DESC sampler_desc{};
	sampler_desc.Filter = D3D11_FILTER_MIN_MAG_MIP_LINEAR;
	sampler_desc.AddressU = D3D11_TEXTURE_ADDRESS_WRAP;
	sampler_desc.AddressV = D3D11_TEXTURE_ADDRESS_WRAP;
	sampler_desc.AddressW = D3D11_TEXTURE_ADDRESS_WRAP;
	hr = device->CreateSamplerState(&sampler_desc, sampler_state.GetAddressOf());
	_ASSERT_EXPR(SUCCEEDED(hr), hrTrace(hr));

	sampler_desc.Filter = D3D11_FILTER_MIN_MAG_MIP_POINT;
	sampler_desc.AddressU = D3D11_TEXTURE_ADDRESS_WRAP;
	sampler_desc.AddressV = D3D11_TEXTURE_ADDRESS_WRAP;
	sampler_desc.AddressW = D3D11_TEXTURE_ADDRESS_WRAP;
	hr = device->CreateSamplerState(&sampler_desc, point_sampler_state.GetAddressOf());
	_ASSERT_EXPR(SUCCEEDED(hr), hrTrace(hr));

	// 比較サンプラーステートの作成
	sampler_desc.Filter = D3D11_FILTER_COMPARISON_MIN_MAG_LINEAR_MIP_POINT;
	sampler_desc.AddressU = D3D11_TEXTURE_ADDRESS_CLAMP;
	sampler_desc.AddressV = D3D11_TEXTURE_ADDRESS_CLAMP;
	sampler_desc.AddressW = D3D11_TEXTURE_ADDRESS_CLAMP;
	sampler_desc.ComparisonFunc = D3D11_COMPARISON_LESS_EQUAL;
	hr = device->CreateSamplerState(&sampler_desc, comparison_sampler_state.GetAddressOf());
	_ASSERT_EXPR(SUCCEEDED(hr), hrTrace(hr));

	// ラスタライザーステートの作成
	D3D11_RASTERIZER_DESC rasterizer_desc{};
	rasterizer_desc.FillMode = D3D11_FILL_SOLID;
	rasterizer_desc.CullMode = D3D11_CULL_NONE;
	rasterizer_desc.FrontCounterClockwise = TRUE;
	rasterizer_desc.DepthClipEnable = TRUE;
	hr = device->CreateRasterizerState(&rasterizer_desc, rasterizer_state.GetAddressOf());
	_ASSERT_EXPR(SUCCEEDED(hr), hrTrace(hr));

	// デプスステンシルステートの作成
	D3D11_DEPTH_STENCIL_DESC depth_stencil_desc{};
	depth_stencil_desc.DepthEnable = FALSE;
	depth_stencil_desc.DepthWriteMask = D3D11_DEPTH_WRITE_MASK_ZERO;
	depth_stencil_desc.DepthFunc = D3D11_COMPARISON_ALWAYS;
	hr = device->CreateDepthStencilState(&depth_stencil_desc, depth_stencil_state.GetAddressOf());
	_ASSERT_EXPR(SUCCEEDED(hr), hrTrace(hr));

	// ブレンドステートの作成
	D3D11_BLEND_DESC blend_desc{};
	blend_desc.RenderTarget[0].BlendEnable = TRUE;
	blend_desc.RenderTarget[0].SrcBlend = D3D11_BLEND_ONE;
	blend_desc.RenderTarget[0].DestBlend = D3D11_BLEND_INV_SRC_ALPHA;
	blend_desc.RenderTarget[0].BlendOp = D3D11_BLEND_OP_ADD;
	blend_desc.RenderTarget[0].SrcBlendAlpha = D3D11_BLEND_ONE;
	blend_desc.RenderTarget[0].DestBlendAlpha = D3D11_BLEND_ZERO;
	blend_desc.RenderTarget[0].BlendOpAlpha = D3D11_BLEND_OP_ADD;
	blend_desc.RenderTarget[0].RenderTargetWriteMask = D3D11_COLOR_WRITE_ENABLE_ALL;
	hr = device->CreateBlendState(&blend_desc, blend_state.GetAddressOf());
	_ASSERT_EXPR(SUCCEEDED(hr), hrTrace(hr));

	// ノイズテクスチャの読み込み
	TextureManager::instance()->loadTextureFromFile(device, L".\\Resources\\Texture\\_noise_3d.dds", noise_texture_srv.GetAddressOf(), nullptr);
}




void VolumetricFog::blit(
	ID3D11DeviceContext* immediate_context,
	ID3D11ShaderResourceView* depth_srv,
	ID3D11ShaderResourceView** shadow_srv,
	ID3D11ShaderResourceView* cloud_shadow_srv,
	ID3D11RenderTargetView* current_rtv,
	ID3D11DepthStencilView* current_dsv)
{
	// リソースが未作成なら何もしない (またはここで create する)
	if (!lowResRTV) return;

	// --- 状態の保存 ---
	Microsoft::WRL::ComPtr<ID3D11RasterizerState> old_rasterizer_state;
	immediate_context->RSGetState(old_rasterizer_state.GetAddressOf());
	Microsoft::WRL::ComPtr<ID3D11DepthStencilState> old_depth_stencil_state;
	UINT old_stencil_ref;
	immediate_context->OMGetDepthStencilState(old_depth_stencil_state.GetAddressOf(), &old_stencil_ref);
	Microsoft::WRL::ComPtr<ID3D11BlendState> old_blend_state;
	FLOAT old_blend_factor[4];
	UINT old_sample_mask;
	immediate_context->OMGetBlendState(old_blend_state.GetAddressOf(), old_blend_factor, &old_sample_mask);
	D3D11_VIEWPORT old_viewport[D3D11_VIEWPORT_AND_SCISSORRECT_OBJECT_COUNT_PER_PIPELINE];
	UINT num_viewports = 1;
	immediate_context->RSGetViewports(&num_viewports, old_viewport);

	// ==========================================================
	// Pass 1: 低解像度テクスチャへのフォグ描画
	// ==========================================================

	// ビューポートを低解像度用に設定
	D3D11_VIEWPORT low_viewport = old_viewport[0];
	low_viewport.Width /= downscaleFactor;
	low_viewport.Height /= downscaleFactor;
	immediate_context->RSSetViewports(1, &low_viewport);

	// レンダーターゲット設定 (深度なし、ブレンドなしで上書き)
	ID3D11RenderTargetView* low_rtvs[] = { lowResRTV.Get() };
	immediate_context->OMSetRenderTargets(1, low_rtvs, nullptr);
	float clear_color[] = { 0.0f, 0.0f, 0.0f, 0.0f };
	immediate_context->ClearRenderTargetView(lowResRTV.Get(), clear_color);

	// ステート設定
	immediate_context->RSSetState(rasterizer_state.Get());
	immediate_context->OMSetDepthStencilState(depth_stencil_state.Get(), 0);
	immediate_context->OMSetBlendState(nullptr, nullptr, 0xffffffff); // 上書き

	// 定数バッファ更新
	immediate_context->UpdateSubresource(volumetric_fog_constant_buffer.Get(), 0, nullptr, &volumetric_fog_constant_data, 0, 0);
	immediate_context->UpdateSubresource(scene_constant_buffer.Get(), 0, nullptr, &scene_constants, 0, 0);
	immediate_context->UpdateSubresource(cascade_constant_buffer.Get(), 0, nullptr, &cascade_constants, 0, 0);
	immediate_context->UpdateSubresource(atmosphere_constant_buffer.Get(), 0, nullptr, &atmosphere_constants_data, 0, 0);

	// 定数バッファセット
	immediate_context->PSSetConstantBuffers(1, 1, scene_constant_buffer.GetAddressOf());
	immediate_context->PSSetConstantBuffers(3, 1, atmosphere_constant_buffer.GetAddressOf());
	immediate_context->PSSetConstantBuffers(5, 1, cascade_constant_buffer.GetAddressOf());
	immediate_context->PSSetConstantBuffers(9, 1, volumetric_fog_constant_buffer.GetAddressOf());

	// リソースセット (深度、シャドウ、ノイズ)
	ID3D11ShaderResourceView* srvs[] = { depth_srv, shadow_srv[0], shadow_srv[1], shadow_srv[2], shadow_srv[3] };
	immediate_context->PSSetShaderResources(0, 5, srvs);
	immediate_context->PSSetShaderResources(5, 1, &cloud_shadow_srv);
	immediate_context->PSSetShaderResources(10, 1, noise_texture_srv.GetAddressOf());

	// サンプラーセット
	ID3D11SamplerState* samplers[] = {
		point_sampler_state.Get(), sampler_state.Get(), sampler_state.Get(),
		sampler_state.Get(), sampler_state.Get(), sampler_state.Get(),
		comparison_sampler_state.Get()
	};
	immediate_context->PSSetSamplers(0, _countof(samplers), samplers);
	// Upscaleパスで使うPointサンプラーもセットしておく(Pass1では使わないがバグ回避のため念のため)
	// immediate_context->PSSetSamplers(10, 1, point_sampler_state.GetAddressOf());

	// シェーダーセット
	immediate_context->VSSetShader(vertex_shader.Get(), nullptr, 0);
	immediate_context->PSSetShader(pixel_shader.Get(), nullptr, 0);

	immediate_context->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLESTRIP);
	immediate_context->IASetInputLayout(nullptr);

	// 描画 (Pass 1)
	immediate_context->Draw(4, 0);

	// リソース解除
	ID3D11ShaderResourceView* null_srvs[] = { nullptr, nullptr, nullptr, nullptr, nullptr, nullptr }; // 6個
	immediate_context->PSSetShaderResources(0, 6, null_srvs);

	// ==========================================================
	// Pass 2: アップスケールしてシーンに合成
	// ==========================================================

	// ビューポートを元に戻す
	immediate_context->RSSetViewports(1, old_viewport);


	immediate_context->OMSetRenderTargets(1, &current_rtv, nullptr);        

	immediate_context->OMSetBlendState(blend_state.Get(), nullptr, 0xffffffff);

	// アップスケールシェーダーセット
	immediate_context->PSSetShader(upscale_pixel_shader.Get(), nullptr, 0);

	// リソースセット: 
	// t6: Pass1で作ったフォグテクスチャ
	// t7: フル解像度の深度バッファ
	immediate_context->PSSetShaderResources(6, 1, lowResSRV.GetAddressOf());
	immediate_context->PSSetShaderResources(7, 1, &depth_srv);

	// サンプラーセット (Upscale Shader用: s9=Linear, s10=Point)
	immediate_context->PSSetSamplers(9, 1, sampler_state.GetAddressOf());
	immediate_context->PSSetSamplers(10, 1, point_sampler_state.GetAddressOf());

	// 定数バッファ (逆射影行列等のためにSceneConstantsが必要)
	immediate_context->PSSetConstantBuffers(1, 1, scene_constant_buffer.GetAddressOf());

	// 描画 (Pass 2)
	immediate_context->Draw(4, 0);

	// --- 後始末 ---
	ID3D11ShaderResourceView* null_srvs_upscale[] = { nullptr, nullptr };
	immediate_context->PSSetShaderResources(6, 2, null_srvs_upscale); // t6, t7 解除

	immediate_context->RSSetState(old_rasterizer_state.Get());
	immediate_context->OMSetDepthStencilState(old_depth_stencil_state.Get(), old_stencil_ref);
	immediate_context->OMSetBlendState(old_blend_state.Get(), old_blend_factor, old_sample_mask);
}

void VolumetricFog::resize(ID3D11Device* device, uint32_t width, uint32_t height)
{
	if (m_width == width && m_height == height) return;

	m_width = width;
	m_height = height;

	// ダウンクスケールサイズの計算 (例: 1/2)
	uint32_t low_width = width / downscaleFactor;
	uint32_t low_height = height / downscaleFactor;

	// 既存リソースの解放
	lowResTexture.Reset();
	lowResRTV.Reset();
	lowResSRV.Reset();

	// 低解像度テクスチャの作成
	D3D11_TEXTURE2D_DESC texture_desc = {};
	texture_desc.Width = low_width;
	texture_desc.Height = low_height;
	texture_desc.MipLevels = 1;
	texture_desc.ArraySize = 1;
	texture_desc.Format = DXGI_FORMAT_R16G16B16A16_FLOAT; // 高精度なフォーマット推奨
	texture_desc.SampleDesc.Count = 1;
	texture_desc.Usage = D3D11_USAGE_DEFAULT;
	texture_desc.BindFlags = D3D11_BIND_RENDER_TARGET | D3D11_BIND_SHADER_RESOURCE;

	HRESULT hr = device->CreateTexture2D(&texture_desc, nullptr, lowResTexture.GetAddressOf());
	_ASSERT_EXPR(SUCCEEDED(hr), hrTrace(hr));

	// RTVの作成
	D3D11_RENDER_TARGET_VIEW_DESC rtv_desc = {};
	rtv_desc.Format = texture_desc.Format;
	rtv_desc.ViewDimension = D3D11_RTV_DIMENSION_TEXTURE2D;
	hr = device->CreateRenderTargetView(lowResTexture.Get(), &rtv_desc, lowResRTV.GetAddressOf());
	_ASSERT_EXPR(SUCCEEDED(hr), hrTrace(hr));

	// SRVの作成
	D3D11_SHADER_RESOURCE_VIEW_DESC srv_desc = {};
	srv_desc.Format = texture_desc.Format;
	srv_desc.ViewDimension = D3D11_SRV_DIMENSION_TEXTURE2D;
	srv_desc.Texture2D.MipLevels = 1;
	hr = device->CreateShaderResourceView(lowResTexture.Get(), &srv_desc, lowResSRV.GetAddressOf());
	_ASSERT_EXPR(SUCCEEDED(hr), hrTrace(hr));
}