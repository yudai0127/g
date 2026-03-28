#include "Skymap.h"
#include "Graphics/Shader.h"
#include "misc.h"

#include <cstdio>

sky_map::sky_map(ID3D11Device* device)
{
	HRESULT hr; // エラーチェック用

	// シェーダーの読み込み
	ShaderManager::instance()->createVsFromCso(device, ".\\Shader\\SkymapVS.cso", sky_map_vs.GetAddressOf(), NULL, NULL, 0);
	ShaderManager::instance()->createCsFromCso(device, ".\\Shader\\ProceduralSkyCS.cso", procedural_sky_cs.GetAddressOf());
	ShaderManager::instance()->createPsFromCso(device, ".\\Shader\\SkyboxPS.cso", sky_box_ps.GetAddressOf());
	ShaderManager::instance()->createCsFromCso(device, ".\\Shader\\TransmittanceCS.cso", transmittance_cs.GetAddressOf());


	
	D3D11_BUFFER_DESC buffer_desc{};
	buffer_desc.Usage = D3D11_USAGE_DEFAULT;
	buffer_desc.BindFlags = D3D11_BIND_CONSTANT_BUFFER;

	// Atmosphere Constant Buffer (b3)
	buffer_desc.ByteWidth = sizeof(AtmosphereConstants);
	hr = device->CreateBuffer(&buffer_desc, nullptr, atmosphere_constant_buffer.GetAddressOf());
	_ASSERT_EXPR(SUCCEEDED(hr), hrTrace(hr));

	// SkyMap Constant Buffer (b4)
	buffer_desc.ByteWidth = sizeof(SkyMapConstants);
	hr = device->CreateBuffer(&buffer_desc, nullptr, sky_map_constant_buffer.GetAddressOf());
	_ASSERT_EXPR(SUCCEEDED(hr), hrTrace(hr));
	
	//CS用のキューブマップリソースを作成
	// 1. テクスチャ2D (キューブマップ) のデスクリプタ
	D3D11_TEXTURE2D_DESC texDesc = {};
	texDesc.Width = cubemap_resolution;
	texDesc.Height = cubemap_resolution;
	texDesc.MipLevels = 1; // ミップマップは無し
	texDesc.ArraySize = 6; // キューブマップの面数
	texDesc.Format = DXGI_FORMAT_R16G16B16A16_FLOAT; // HDRフォーマット
	texDesc.SampleDesc.Count = 1;
	texDesc.Usage = D3D11_USAGE_DEFAULT;
	texDesc.BindFlags = D3D11_BIND_SHADER_RESOURCE | D3D11_BIND_UNORDERED_ACCESS;
	texDesc.MiscFlags = D3D11_RESOURCE_MISC_TEXTURECUBE;
	hr = device->CreateTexture2D(&texDesc, nullptr, sky_cubemap_texture.GetAddressOf());
	_ASSERT_EXPR(SUCCEEDED(hr), hrTrace(hr));

	// 2. UAV (コンピュートシェーダー書き込み用)
	D3D11_UNORDERED_ACCESS_VIEW_DESC uavDesc = {};
	uavDesc.Format = texDesc.Format;
	uavDesc.ViewDimension = D3D11_UAV_DIMENSION_TEXTURE2DARRAY; // 2D配列としてアクセス
	uavDesc.Texture2DArray.MipSlice = 0;
	uavDesc.Texture2DArray.FirstArraySlice = 0;
	uavDesc.Texture2DArray.ArraySize = 6; // 6面すべてを対象
	hr = device->CreateUnorderedAccessView(sky_cubemap_texture.Get(), &uavDesc, sky_cubemap_uav.GetAddressOf());
	_ASSERT_EXPR(SUCCEEDED(hr), hrTrace(hr));

	// 3. SRV (ピクセルシェーダー読み込み用)
	D3D11_SHADER_RESOURCE_VIEW_DESC srvDesc = {};
	srvDesc.Format = texDesc.Format;
	srvDesc.ViewDimension = D3D11_SRV_DIMENSION_TEXTURECUBE; // キューブとしてアクセス
	srvDesc.TextureCube.MostDetailedMip = 0;
	srvDesc.TextureCube.MipLevels = 1;
	hr = device->CreateShaderResourceView(sky_cubemap_texture.Get(), &srvDesc, sky_cubemap_srv.GetAddressOf());
	_ASSERT_EXPR(SUCCEEDED(hr), hrTrace(hr));
	


	// 1. ラスタライザーステートの作成（カリングなし）
	D3D11_RASTERIZER_DESC rasterizer_desc = {};
	rasterizer_desc.FillMode = D3D11_FILL_SOLID;
	rasterizer_desc.CullMode = D3D11_CULL_NONE; // カリングを無効化
	rasterizer_desc.FrontCounterClockwise = FALSE;
	rasterizer_desc.DepthClipEnable = TRUE;
	hr = device->CreateRasterizerState(&rasterizer_desc, cull_none_rasterizer_state.GetAddressOf());
	_ASSERT_EXPR(SUCCEEDED(hr), hrTrace(hr));

	// 2. 深度ステンシルステートの作成（深度テストをLESS_EQUALに）
	D3D11_DEPTH_STENCIL_DESC depth_stencil_desc = {};
	depth_stencil_desc.DepthEnable = TRUE;
	depth_stencil_desc.DepthWriteMask = D3D11_DEPTH_WRITE_MASK_ZERO; // 深度は書き込まない
	depth_stencil_desc.DepthFunc = D3D11_COMPARISON_LESS_EQUAL; // Z=1.0でも描画できるようにする
	depth_stencil_desc.StencilEnable = FALSE;
	hr = device->CreateDepthStencilState(&depth_stencil_desc, less_equal_depth_stencil_state.GetAddressOf());
	_ASSERT_EXPR(SUCCEEDED(hr), hrTrace(hr));

	

	// ブレンドステートの作成（不透明：ブレンド無効）
	D3D11_BLEND_DESC blend_desc = {};
	blend_desc.RenderTarget[0].BlendEnable = FALSE; // ブレンドを無効化
	blend_desc.RenderTarget[0].RenderTargetWriteMask = D3D11_COLOR_WRITE_ENABLE_ALL;
	hr = device->CreateBlendState(&blend_desc, opaque_blend_state.GetAddressOf());
	_ASSERT_EXPR(SUCCEEDED(hr), hrTrace(hr));

	// サンプラーステートの作成（テクスチャベース用）
	// POINT
	D3D11_SAMPLER_DESC pointDesc = {};
	pointDesc.Filter = D3D11_FILTER_MIN_MAG_MIP_POINT;
	pointDesc.AddressU = D3D11_TEXTURE_ADDRESS_CLAMP;
	pointDesc.AddressV = D3D11_TEXTURE_ADDRESS_CLAMP;
	pointDesc.AddressW = D3D11_TEXTURE_ADDRESS_CLAMP;
	hr = device->CreateSamplerState(&pointDesc, point_sampler.GetAddressOf());
	_ASSERT_EXPR(SUCCEEDED(hr), hrTrace(hr));
	// LINEAR 
	D3D11_SAMPLER_DESC linearDesc = pointDesc;
	linearDesc.Filter = D3D11_FILTER_MIN_MAG_MIP_LINEAR;
	hr = device->CreateSamplerState(&linearDesc, linear_sampler.GetAddressOf());
	_ASSERT_EXPR(SUCCEEDED(hr), hrTrace(hr));
	// ANISOTROPIC 
	D3D11_SAMPLER_DESC anisoDesc = pointDesc;
	anisoDesc.Filter = D3D11_FILTER_ANISOTROPIC;
	anisoDesc.MaxAnisotropy = 16;
	hr = device->CreateSamplerState(&anisoDesc, anisotropic_sampler.GetAddressOf());
	_ASSERT_EXPR(SUCCEEDED(hr), hrTrace(hr));

	D3D11_TEXTURE2D_DESC lutDesc = {};
	lutDesc.Width = 256;
	lutDesc.Height = 64;
	lutDesc.MipLevels = 1;
	lutDesc.ArraySize = 1;
	lutDesc.Format = DXGI_FORMAT_R16G16B16A16_FLOAT;
	lutDesc.SampleDesc.Count = 1;
	lutDesc.Usage = D3D11_USAGE_DEFAULT;
	lutDesc.BindFlags = D3D11_BIND_SHADER_RESOURCE | D3D11_BIND_UNORDERED_ACCESS;
	hr = device->CreateTexture2D(&lutDesc, nullptr, transmittance_texture.GetAddressOf());

	_ASSERT_EXPR(SUCCEEDED(hr), hrTrace(hr));

	// Transmittance 用 UAV
	D3D11_UNORDERED_ACCESS_VIEW_DESC transUavDesc = {};
	transUavDesc.Format = lutDesc.Format;
	transUavDesc.ViewDimension = D3D11_UAV_DIMENSION_TEXTURE2D;
	transUavDesc.Texture2D.MipSlice = 0;
	hr = device->CreateUnorderedAccessView(transmittance_texture.Get(), &transUavDesc, transmittance_uav.GetAddressOf());
	_ASSERT_EXPR(SUCCEEDED(hr), hrTrace(hr));

	// Transmittance 用 SRV（PS等でサンプリングする場合）
	D3D11_SHADER_RESOURCE_VIEW_DESC transSrvDesc = {};
	transSrvDesc.Format = lutDesc.Format;
	transSrvDesc.ViewDimension = D3D11_SRV_DIMENSION_TEXTURE2D;
	transSrvDesc.Texture2D.MostDetailedMip = 0;
	transSrvDesc.Texture2D.MipLevels = 1;
	hr = device->CreateShaderResourceView(transmittance_texture.Get(), &transSrvDesc, transmittance_srv.GetAddressOf());
	_ASSERT_EXPR(SUCCEEDED(hr), hrTrace(hr));

	// 定数バッファの初期値設定
	atmosphere_constants_data = {}; // ゼロクリア
	const float DEG2RAD = 3.14159265358979323846f / 180.0f;
	float sunElevationDeg = 80.0f;
	float sunAzimuthDeg = 0.0f;
	float elev = sunElevationDeg * DEG2RAD;
	float azim = sunAzimuthDeg * DEG2RAD;
	DirectX::XMFLOAT3 sunDir;
	sunDir.x = cosf(azim) * cosf(elev);
	sunDir.y = sinf(elev);
	sunDir.z = sinf(azim) * cosf(elev);
	DirectX::XMStoreFloat3(&atmosphere_constants_data.sunDirection, DirectX::XMVector3Normalize(DirectX::XMLoadFloat3(&sunDir)));
	atmosphere_constants_data.sunIntensity =25.0f;
	atmosphere_constants_data.planetRadius = 6371.0f;
	atmosphere_constants_data.atmosphereRadius = 6471.0f;
	atmosphere_constants_data.rayleighScaleHeight = 8.0f;
	atmosphere_constants_data.rayleighScatteringCoefficient = { 0.005802f*0.9f, 0.013558f*0.95f, 0.033100f*1.8f };
	atmosphere_constants_data.mieScaleHeight = 1.2f;
	atmosphere_constants_data.mieScatteringCoefficient = 0.0003f;
	atmosphere_constants_data.mieEccentricity = 0.99f;
	atmosphere_constants_data.nightIntensity = 0.02f;

	// 月の初期値
	atmosphere_constants_data.moonDirection = { 0.0f, -1.0f, 0.0f };
	atmosphere_constants_data.moonIntensity = 2.0f;
	atmosphere_constants_data.moonColor = { 0.8f, 0.85f, 0.9f };
	atmosphere_constants_data.moonRadius = 0.5f;
	sky_map_constants_data = {};
}

void sky_map::updateSky(ID3D11DeviceContext* immediate_context, const DirectX::XMFLOAT3& camera_position)
{
	updateTransmittance(immediate_context);
	// 1. カメラ位置を ワールド[m] -> 惑星中心[km] に変換 
	DirectX::XMVECTOR camMeters = DirectX::XMLoadFloat3(&camera_position);
	DirectX::XMVECTOR camKm = DirectX::XMVectorScale(camMeters, 0.001f); // m -> km
	DirectX::XMVECTOR camPlanetCenteredKm = DirectX::XMVectorAdd(camKm, DirectX::XMVectorSet(0.0f, atmosphere_constants_data.planetRadius, 0.0f, 0.0f));
	DirectX::XMStoreFloat3(&this->atmosphere_constants_data.cameraPosition, camPlanetCenteredKm);

	// 3. 定数バッファ更新 (カメラ位置、太陽方向など)
	immediate_context->UpdateSubresource(atmosphere_constant_buffer.Get(), 0, 0, &this->atmosphere_constants_data, 0, 0);

	// CSセット
	immediate_context->CSSetShader(procedural_sky_cs.Get(), 0, 0);
	immediate_context->CSSetUnorderedAccessViews(0, 1, sky_cubemap_uav.GetAddressOf(), nullptr);
	immediate_context->CSSetConstantBuffers(3, 1, atmosphere_constant_buffer.GetAddressOf());

	// UAV を黒でクリア（残留を排除）
	const float clearColor[4] = { 0.0f, 0.0f, 0.0f, 1.0f };
	immediate_context->ClearUnorderedAccessViewFloat(sky_cubemap_uav.Get(), clearColor);

	// ceil ディスパッチ
	const UINT THREAD_GROUP_SIZE = 8;
	UINT dispatchX = (cubemap_resolution + THREAD_GROUP_SIZE - 1) / THREAD_GROUP_SIZE;
	UINT dispatchY = dispatchX;
	immediate_context->Dispatch(dispatchX, dispatchY, 6);

	// アンバインド
	ID3D11UnorderedAccessView* pNullUAV = nullptr;
	immediate_context->CSSetUnorderedAccessViews(0, 1, &pNullUAV, nullptr);
	immediate_context->CSSetShader(NULL, 0, 0);
}

void sky_map::renderSky(ID3D11DeviceContext* immediate_context, const DirectX::XMFLOAT4X4& view_projection)
{
	// --- ステートの保存・設定 --- 
	Microsoft::WRL::ComPtr<ID3D11RasterizerState> original_rasterizer_state;
	immediate_context->RSGetState(original_rasterizer_state.GetAddressOf());
	Microsoft::WRL::ComPtr<ID3D11DepthStencilState> original_depth_stencil_state;
	UINT original_stencil_ref;
	immediate_context->OMGetDepthStencilState(original_depth_stencil_state.GetAddressOf(), &original_stencil_ref);
	Microsoft::WRL::ComPtr<ID3D11BlendState> original_blend_state;
	FLOAT original_blend_factor[4];
	UINT original_sample_mask;
	immediate_context->OMGetBlendState(original_blend_state.GetAddressOf(), original_blend_factor, &original_sample_mask);

	
	immediate_context->RSSetState(cull_none_rasterizer_state.Get());
	immediate_context->OMSetDepthStencilState(less_equal_depth_stencil_state.Get(), 0);
	immediate_context->OMSetBlendState(opaque_blend_state.Get(), nullptr, 0xFFFFFFFF);

	// --- シェーダーとトポロジの設定 
	immediate_context->IASetVertexBuffers(0, 0, NULL, NULL, NULL);
	immediate_context->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLESTRIP);
	immediate_context->IASetInputLayout(NULL);

	
	immediate_context->VSSetShader(sky_map_vs.Get(), 0, 0);
	immediate_context->PSSetShader(sky_box_ps.Get(), 0, 0); 

	// --- 定数バッファとSRVの設定 ---
	DirectX::XMMATRIX VP = DirectX::XMLoadFloat4x4(&view_projection);
	DirectX::XMMATRIX invVP = DirectX::XMMatrixInverse(nullptr, VP);
	DirectX::XMStoreFloat4x4(&sky_map_constants_data.inverse_view_projection, invVP);

	// 定数バッファ更新 (inverse_view_projection をPSに送る)
	//immediate_context->UpdateSubresource(constant_buffer.Get(), 0, 0, &this->constants_data, 0, 0);
	immediate_context->UpdateSubresource(atmosphere_constant_buffer.Get(), 0, 0, &this->atmosphere_constants_data, 0, 0);
	immediate_context->UpdateSubresource(sky_map_constant_buffer.Get(), 0, 0, &this->sky_map_constants_data, 0, 0);
	sky_map_constants_data.sky_type = static_cast<int>(skyType); // 追加: Procedural 判定用

	ID3D11Buffer* ps_cbs[] = { atmosphere_constant_buffer.Get(), sky_map_constant_buffer.Get() };
	immediate_context->UpdateSubresource(sky_map_constant_buffer.Get(), 0, 0, &this->sky_map_constants_data, 0, 0);
	
	immediate_context->PSSetConstantBuffers(3, 2, ps_cbs);
	//immediate_context->PSSetConstantBuffers(3, 1, constant_buffer.GetAddressOf()); // b3

	// CSが生成したキューブマップ(SRV) をPSにセット
	immediate_context->PSSetShaderResources(0, 1, sky_cubemap_srv.GetAddressOf()); // t0
	ID3D11SamplerState* pSamplers[3] = { point_sampler.Get(), linear_sampler.Get(), anisotropic_sampler.Get() };
    immediate_context->PSSetSamplers(0, 3, pSamplers);
	
	// --- 描画とステートの復元 --- 
	immediate_context->Draw(4, 0);

	immediate_context->VSSetShader(NULL, 0, 0);
	immediate_context->PSSetShader(NULL, 0, 0);

	
	ID3D11ShaderResourceView* pNullSRV = nullptr;
	immediate_context->PSSetShaderResources(0, 1, &pNullSRV);
	
	immediate_context->RSSetState(original_rasterizer_state.Get());
	immediate_context->OMSetDepthStencilState(original_depth_stencil_state.Get(), original_stencil_ref);
	immediate_context->OMSetBlendState(original_blend_state.Get(), original_blend_factor, original_sample_mask);
}

void sky_map::updateTransmittance(ID3D11DeviceContext* context)
{
	// 定数バッファ(Atmosphere)更新
	context->UpdateSubresource(atmosphere_constant_buffer.Get(), 0, 0, &this->atmosphere_constants_data, 0, 0);
	context->CSSetConstantBuffers(3, 1, atmosphere_constant_buffer.GetAddressOf()); // b3 にバインド

	context->CSSetShader(transmittance_cs.Get(), nullptr, 0);
	context->CSSetUnorderedAccessViews(0, 1, transmittance_uav.GetAddressOf(), nullptr);

	// 256x64 / 8x8 = 32x8 グループ
	context->Dispatch(32, 8, 1);

	// 後始末
	ID3D11UnorderedAccessView* nullUAV = nullptr;
	context->CSSetUnorderedAccessViews(0, 1, &nullUAV, nullptr);
	context->CSSetShader(nullptr, nullptr, 0);
}