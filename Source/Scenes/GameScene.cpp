#include "GameScene.h"
#include "misc.h"
#include "Graphics/DeviceManager.h"
#include "Graphics/GraphicsManager.h"
#include "Graphics/Debug/ImGuiRenderer.h"
#include "Graphics/Shader.h"
#include "Camera/Camera.h"

#include "Effect/EffectManager.h"

#include "Input/InputManager.h"
#include "Input/Mouse.h"
#include "Graphics/Texture.h"

#include <Psapi.h>
#pragma comment(lib, "Psapi.lib")

static inline float lerp(float a, float b, float t) { return a + (b - a) * t; }

void GameScene::initialize()
{
	{
		HRESULT hr = createBuffer<SceneConstants>(DeviceManager::instance()->getDevice(), buffer.GetAddressOf());
		_ASSERT_EXPR(SUCCEEDED(hr), hrTrace(hr));
	}
	{
		HRESULT hr = createBuffer<GameScene::LIGHT_CONSTANT>(DeviceManager::instance()->getDevice(), lightBuffer.GetAddressOf());
		_ASSERT_EXPR(SUCCEEDED(hr), hrTrace(hr));
	}
	{
		SYSTEM_INFO sysInfo;
		FILETIME ftime, fsys, fuser;

		GetSystemInfo(&sysInfo);
		m_numProcessors = sysInfo.dwNumberOfProcessors;
		m_processHandle = GetCurrentProcess();
		GetSystemTimeAsFileTime(&ftime);
		memcpy(&m_lastSystemTime, &ftime, sizeof(FILETIME));

		GetProcessTimes(m_processHandle, &ftime, &ftime, &fsys, &fuser);
		memcpy(&m_lastProcessKernelTime, &fsys, sizeof(FILETIME));
		memcpy(&m_lastProcessUserTime, &fuser, sizeof(FILETIME));
	}
	D3D11_QUERY_DESC queryDesc = {};
	queryDesc.Query = D3D11_QUERY_TIMESTAMP_DISJOINT;
	DeviceManager::instance()->getDevice()->CreateQuery(&queryDesc, m_queryDisjoint.GetAddressOf());

	queryDesc.Query = D3D11_QUERY_TIMESTAMP;
	DeviceManager::instance()->getDevice()->CreateQuery(&queryDesc, m_queryBeginFrame.GetAddressOf());
	DeviceManager::instance()->getDevice()->CreateQuery(&queryDesc, m_queryEndFrame.GetAddressOf());

	StageManager* stageMgr = StageManager::instance();

	stageBackground = std::make_unique<StageBackground>();
	stageMgr->regist(stageBackground.get());

	DeviceManager* devicmgr = DeviceManager::instance();
	Camera* camera = Camera::instance();
	camera->setLookAt(
		DirectX::XMFLOAT3(0, 2, 4),
		DirectX::XMFLOAT3(0, 0, 0),
		DirectX::XMFLOAT3(0, 1, 0));

	camera->setPerspectiveFov(
		DirectX::XMConvertToRadians(45),
		devicmgr->getScreenWidth() / devicmgr->getScreenHeight(),
		0.1f,
		5000.0f);

	cameraCtrl = std::make_unique<CameraController>();

	m_elapsedTime = 0.0f;

	skyMap = std::make_unique<sky_map>(DeviceManager::instance()->getDevice());
	skyMap->skyType = sky_map::SkyType::Procedural;

	volumetricCloud = std::make_unique<VolumetricCloud>(devicmgr->getDevice(), L".\\Resources\\Texture\\weather.bmp");
	volumetricFog = std::make_unique<VolumetricFog>(devicmgr->getDevice());
	volumetricFog->volumetric_fog_constant_data.fog_color[3] = 1.00f;
	volumetricFog->resize(devicmgr->getDevice(), devicmgr->getScreenWidth(), devicmgr->getScreenHeight());

	D3D11_TEXTURE2D_DESC texture2d_desc{};
	TextureManager::instance()->loadTextureFromFile(DeviceManager::instance()->getDevice(), L".\\Resources\\Sprite\\lut_ggx.dds", lut_ggx_srv.GetAddressOf(), &texture2d_desc);
	TextureManager::instance()->loadTextureFromFile(DeviceManager::instance()->getDevice(), L".\\Resources\\Sprite\\lut_charlie.dds", lut_charrlie_srv.GetAddressOf(), &texture2d_desc);
	ShaderManager::instance()->createCsFromCso(devicmgr->getDevice(), ".\\Shader\\IrradianceCS.cso", irradiance_cs.GetAddressOf());
	ShaderManager::instance()->createCsFromCso(devicmgr->getDevice(), ".\\Shader\\SpecularFilterCS.cso", specular_filter_cs.GetAddressOf());
	{
		HRESULT hr = S_OK;
		const UINT DIFFUSE_MAP_SIZE = 64;
		D3D11_TEXTURE2D_DESC diffuseDesc = {};
		diffuseDesc.Width = DIFFUSE_MAP_SIZE;
		diffuseDesc.Height = DIFFUSE_MAP_SIZE;
		diffuseDesc.MipLevels = 1;
		diffuseDesc.ArraySize = 6;
		diffuseDesc.Format = DXGI_FORMAT_R16G16B16A16_FLOAT;
		diffuseDesc.SampleDesc.Count = 1;
		diffuseDesc.Usage = D3D11_USAGE_DEFAULT;
		diffuseDesc.BindFlags = D3D11_BIND_SHADER_RESOURCE | D3D11_BIND_UNORDERED_ACCESS;
		diffuseDesc.MiscFlags = D3D11_RESOURCE_MISC_TEXTURECUBE;
		hr = devicmgr->getDevice()->CreateTexture2D(&diffuseDesc, nullptr, diffuse_iem_texture.GetAddressOf());
		_ASSERT_EXPR(SUCCEEDED(hr), hrTrace(hr));

		hr = devicmgr->getDevice()->CreateShaderResourceView(diffuse_iem_texture.Get(), nullptr, diffuse_iem_srv.GetAddressOf());
		_ASSERT_EXPR(SUCCEEDED(hr), hrTrace(hr));

		hr = devicmgr->getDevice()->CreateUnorderedAccessView(diffuse_iem_texture.Get(), nullptr, diffuse_iem_uav.GetAddressOf());
		_ASSERT_EXPR(SUCCEEDED(hr), hrTrace(hr));

		const UINT SPECULAR_MAP_SIZE = 256;
		const UINT SPECULAR_MIP_LEVELS = 8;
		D3D11_TEXTURE2D_DESC specularDesc = diffuseDesc;
		specularDesc.Width = SPECULAR_MAP_SIZE;
		specularDesc.Height = SPECULAR_MAP_SIZE;
		specularDesc.MipLevels = SPECULAR_MIP_LEVELS;
		hr = devicmgr->getDevice()->CreateTexture2D(&specularDesc, nullptr, specular_pmrem_texture.GetAddressOf());
		_ASSERT_EXPR(SUCCEEDED(hr), hrTrace(hr));

		hr = devicmgr->getDevice()->CreateShaderResourceView(specular_pmrem_texture.Get(), nullptr, specular_pmrem_srv.GetAddressOf());
		_ASSERT_EXPR(SUCCEEDED(hr), hrTrace(hr));

		specular_pmrem_uav_mips.resize(SPECULAR_MIP_LEVELS);
		for (UINT mip = 0; mip < SPECULAR_MIP_LEVELS; ++mip)
		{
			D3D11_UNORDERED_ACCESS_VIEW_DESC uavDesc = {};
			uavDesc.Format = specularDesc.Format;
			uavDesc.ViewDimension = D3D11_UAV_DIMENSION_TEXTURE2DARRAY;
			uavDesc.Texture2DArray.MipSlice = mip;
			uavDesc.Texture2DArray.FirstArraySlice = 0;
			uavDesc.Texture2DArray.ArraySize = 6;
			hr = devicmgr->getDevice()->CreateUnorderedAccessView(specular_pmrem_texture.Get(), &uavDesc, specular_pmrem_uav_mips[mip].GetAddressOf());
			_ASSERT_EXPR(SUCCEEDED(hr), hrTrace(hr));
		}

		hr = createBuffer<SpecularConstants>(devicmgr->getDevice(), specular_cb.GetAddressOf());
		_ASSERT_EXPR(SUCCEEDED(hr), hrTrace(hr));

		hr = createBuffer<MaterialRoughnessConstants>(devicmgr->getDevice(), material_roughness_cb.GetAddressOf());
		_ASSERT_EXPR(SUCCEEDED(hr), hrTrace(hr));
	}
	cascadeShadowMap = std::make_unique<CascadeShadowMap>(DeviceManager::instance()->getDevice());

	water_simulation = std::make_unique<Water_Simulation>();
	if (!water_simulation->Initialize(DeviceManager::instance()->getDevice(), 1280, 1280))
	{
		OutputDebugStringA("GameScene::initialize: Water_Simulation::Initialize failed\n");
		water_simulation.reset();
	}

	

	gbuffer = std::make_unique<Gbuffer>(devicmgr->getDevice(), devicmgr->getScreenWidth(), devicmgr->getScreenHeight());

	ssr = std::make_unique<ScreenSpaceReflection>();
	ssr->Initialize(devicmgr->getDevice());
	ssr->Resize(devicmgr->getDevice(), devicmgr->getScreenWidth(), devicmgr->getScreenHeight());
	ssrParams.screen_space_reflection_max_distance = 100.0f;
	ssrParams.screen_space_reflection_iteration = 64;
	ssrParams.screen_space_reflection_tickness = 0.1f;
	ssrParams.screen_space_reflection_stride = 2.0f;
	ssrParams.screen_space_reflection_binary_search = 5;
	ssrParams.screen_space_reflection_fade_start = 50.0f;
	ssrParams.screen_space_reflection_fade_end = 100.0f;
	ssrParams.screen_space_reflection_flags = (1 << 1);
}

void GameScene::finalize()
{
}

void GameScene::update(float elapsedTime)
{
	if (elapsedTime > 0.0f)
	{
		m_fps = 1.0f / elapsedTime;
	}

	m_performanceUpdateTimer += elapsedTime;
	if (m_performanceUpdateTimer >= 1.0f)
	{
		m_performanceUpdateTimer -= 1.0f;

		FILETIME ftime, fsys, fuser;
		ULARGE_INTEGER now, sys, user;
		GetSystemTimeAsFileTime(&ftime);
		memcpy(&now, &ftime, sizeof(FILETIME));

		GetProcessTimes(m_processHandle, &ftime, &ftime, &fsys, &fuser);
		memcpy(&sys, &fsys, sizeof(FILETIME));
		memcpy(&user, &fuser, sizeof(FILETIME));

		double percent = static_cast<double>((sys.QuadPart - m_lastProcessKernelTime.QuadPart) +
			(user.QuadPart - m_lastProcessUserTime.QuadPart));
		percent /= static_cast<double>(now.QuadPart - m_lastSystemTime.QuadPart);
		percent /= m_numProcessors;

		m_lastSystemTime = now;
		m_lastProcessUserTime = user;
		m_lastProcessKernelTime = sys;
		m_cpuUsage = static_cast<float>(percent * 100);
	}

	for (int i = 0; i < GRAPH_HISTORY_COUNT - 1; ++i)
	{
		m_fpsHistory[i] = m_fpsHistory[i + 1];
		m_cpuHistory[i] = m_cpuHistory[i + 1];
	}
	m_fpsHistory[GRAPH_HISTORY_COUNT - 1] = m_fps;
	m_cpuHistory[GRAPH_HISTORY_COUNT - 1] = m_cpuUsage;

	m_elapsedTime += elapsedTime;

	if (volumetricCloud)
	{
		volumetricCloud->volumetric_cloud_constant_data.time = m_elapsedTime;
	}
	if (volumetricFog)
	{
		volumetricFog->volumetric_fog_constant_data.time = m_elapsedTime;
	}

	if (m_isDayNightCycleEnabled)
	{
		const float cycleDurationSeconds = 30.0f;
		const float cycleSpeed = 1.0f / cycleDurationSeconds;

		float sunAngle = m_elapsedTime * 2.0f * DirectX::XM_PI * cycleSpeed;

		DirectX::XMVECTOR sunDir = DirectX::XMVectorSet(
			sin(sunAngle),
			cos(sunAngle),
			0.2f,
			0.0f);
		sunDir = DirectX::XMVector3Normalize(sunDir);

		DirectX::XMStoreFloat3(&skyMap->atmosphere_constants_data.sunDirection, sunDir);

		DirectX::XMVECTOR lightDir = DirectX::XMVectorNegate(sunDir);
		DirectX::XMStoreFloat4(&LightDirection, DirectX::XMVectorSetW(lightDir, 0.0f));

		DirectX::XMVECTOR moonDir = DirectX::XMVectorNegate(sunDir);
		DirectX::XMStoreFloat3(&skyMap->atmosphere_constants_data.moonDirection, moonDir);
	}

	updateFreeCamera(elapsedTime);

	if (water_simulation)
	{
		// 波紋生成（マウス＋自動）
		injectRippleFromCursor();
		injectAutoRipple(elapsedTime);

		Camera* cam = Camera::instance();
		DirectX::XMMATRIX world = DirectX::XMMatrixIdentity();
		DirectX::XMMATRIX view = DirectX::XMLoadFloat4x4(cam->getView());
		DirectX::XMMATRIX proj = DirectX::XMLoadFloat4x4(cam->getProjection());
		DirectX::XMMATRIX viewProj = view * proj;
		const DirectX::XMFLOAT3* camPos = cam->getEye();

		water_simulation->Update(
			DeviceManager::instance()->getDeviceContext(),
			elapsedTime,
			world,
			viewProj,
			*camPos);
	}

	StageManager::instance()->update(elapsedTime);

	EffectManager::instance()->update(elapsedTime);
}

void GameScene::render()
{
	DeviceManager* mgr = DeviceManager::instance();
	GraphicsManager* graphics = GraphicsManager::instance();

	ID3D11DeviceContext* dc = mgr->getDeviceContext();
	ID3D11RenderTargetView* rtv = mgr->getRenderTargetView();
	ID3D11DepthStencilView* dsv = mgr->getDepthStencilView();

	if (m_queryStarted)
	{
		D3D11_QUERY_DATA_TIMESTAMP_DISJOINT disjointData;
		UINT64 startTime = 0;
		UINT64 endTime = 0;

		if (dc->GetData(m_queryDisjoint.Get(), &disjointData, sizeof(disjointData), D3D11_ASYNC_GETDATA_DONOTFLUSH) == S_OK &&
			dc->GetData(m_queryBeginFrame.Get(), &startTime, sizeof(startTime), D3D11_ASYNC_GETDATA_DONOTFLUSH) == S_OK &&
			dc->GetData(m_queryEndFrame.Get(), &endTime, sizeof(endTime), D3D11_ASYNC_GETDATA_DONOTFLUSH) == S_OK)
		{
			if (!disjointData.Disjoint)
			{
				UINT64 delta = endTime - startTime;
				double frequency = static_cast<double>(disjointData.Frequency);
				double gpuTimeSeconds = static_cast<double>(delta) / frequency;

				float frameTime = (m_fps > 0.0f) ? (1.0f / m_fps) : 0.016f;

				float currentUsage = static_cast<float>(gpuTimeSeconds / frameTime) * 100.0f;

				m_gpuUsage = lerp(m_gpuUsage, currentUsage, 0.05f);
				if (m_gpuUsage > 100.0f) m_gpuUsage = 100.0f;
				if (m_gpuUsage < 0.0f) m_gpuUsage = 0.0f;

				for (int i = 0; i < GRAPH_HISTORY_COUNT - 1; ++i)
				{
					m_gpuHistory[i] = m_gpuHistory[i + 1];
				}
				m_gpuHistory[GRAPH_HISTORY_COUNT - 1] = m_gpuUsage;
			}
			m_queryStarted = false;
		}
	}

	if (!m_queryStarted)
	{
		dc->Begin(m_queryDisjoint.Get());
		dc->End(m_queryBeginFrame.Get());
	}

	render_shadow(dc);

	FLOAT color[] = { 0.0f, 0.0f, 0.5f, 1.0f };
	dc->ClearRenderTargetView(rtv, color);
	dc->ClearDepthStencilView(dsv, D3D11_CLEAR_DEPTH | D3D11_CLEAR_STENCIL, 1.0f, 0);
	dc->OMSetRenderTargets(1, &rtv, dsv);

	Camera* camera = Camera::instance();
	const DirectX::XMFLOAT4X4* view = camera->getView();
	const DirectX::XMFLOAT4X4* proj = camera->getProjection();

	SceneConstants sc;
	{
		DirectX::XMMATRIX View = DirectX::XMLoadFloat4x4(camera->getView());
		DirectX::XMMATRIX Projection = DirectX::XMLoadFloat4x4(camera->getProjection());

		DirectX::XMMATRIX ViewProjection = View * Projection;
		DirectX::XMStoreFloat4x4(&sc.view_projection, ViewProjection);

		DirectX::XMMATRIX InvViewProjection = DirectX::XMMatrixInverse(nullptr, ViewProjection);
		DirectX::XMStoreFloat4x4(&sc.inv_view_projection, InvViewProjection);

		const DirectX::XMFLOAT3* eye = camera->getEye();
		sc.camera_position = DirectX::XMFLOAT4(eye->x, eye->y, eye->z, 1.0f);
	}

	dc->UpdateSubresource(buffer.Get(), 0, 0, &sc, 0, 0);
	dc->VSSetConstantBuffers(1, 1, buffer.GetAddressOf());
	dc->PSSetConstantBuffers(1, 1, buffer.GetAddressOf());

	{
		const DirectX::XMFLOAT4X4* viewPtr = Camera::instance()->getView();
		const DirectX::XMFLOAT4X4* projPtr = Camera::instance()->getProjection();

		DirectX::XMMATRIX viewMatrix = DirectX::XMLoadFloat4x4(viewPtr);
		DirectX::XMMATRIX projectionMatrix = DirectX::XMLoadFloat4x4(projPtr);
		DirectX::XMMATRIX viewProjectionMatrix = viewMatrix * projectionMatrix;

		DirectX::XMFLOAT4X4 viewProjection;
		DirectX::XMStoreFloat4x4(&viewProjection, viewProjectionMatrix);

		const DirectX::XMFLOAT3* cameraWorldPosMetersPtr = Camera::instance()->getPosition();

		static int s_skyUpdateCounter = 0;
		const int SKY_UPDATE_INTERVAL = 4;
		static DirectX::XMFLOAT3 s_lastCameraPos = *cameraWorldPosMetersPtr;
		auto cameraMoved = [](const DirectX::XMFLOAT3& a, const DirectX::XMFLOAT3& b, float thresholdMeters) {
			float dx = a.x - b.x, dy = a.y - b.y, dz = a.z - b.z;
			return (dx * dx + dy * dy + dz * dz) > (thresholdMeters * thresholdMeters);
			};

		bool needIBLUpdate = false;
		if ((s_skyUpdateCounter++ % SKY_UPDATE_INTERVAL) == 0 || cameraMoved(*cameraWorldPosMetersPtr, s_lastCameraPos, 10.0f))
		{
			skyMap->updateSky(dc, *cameraWorldPosMetersPtr);
			s_lastCameraPos = *cameraWorldPosMetersPtr;
			needIBLUpdate = true;
		}

		ID3D11ShaderResourceView* sourceSkySRV = skyMap->getSkyCubemapSRV();

		ID3D11UnorderedAccessView* pNullUAV[1] = { nullptr };
		ID3D11ShaderResourceView* pNullSRV[1] = { nullptr };

		{
			ID3D11ShaderResourceView* nullSRVs[2] = { nullptr, nullptr };
			dc->PSSetShaderResources(8, 2, nullSRVs);
		}

		Microsoft::WRL::ComPtr<ID3D11SamplerState> csSamplerCP = graphics->getSamplerState(SAMPLER_STATE::LINEAR);
		ID3D11SamplerState* csSamplerPtr = csSamplerCP.Get();
		if (csSamplerPtr)
		{
			dc->CSSetSamplers(0, 1, &csSamplerPtr);
		}

		if (needIBLUpdate)
		{
			dc->CSSetShader(irradiance_cs.Get(), nullptr, 0);
			dc->CSSetShaderResources(0, 1, &sourceSkySRV);

			ID3D11UnorderedAccessView* diffuseUAVptr = diffuse_iem_uav.Get();
			dc->CSSetUnorderedAccessViews(0, 1, &diffuseUAVptr, nullptr);

			dc->Dispatch(8, 8, 6);

			dc->CSSetUnorderedAccessViews(0, 1, pNullUAV, nullptr);

			dc->CSSetShader(specular_filter_cs.Get(), nullptr, 0);
			dc->CSSetShaderResources(0, 1, &sourceSkySRV);
			dc->CSSetConstantBuffers(0, 1, specular_cb.GetAddressOf());

			const UINT SPECULAR_MIP_LEVELS = static_cast<UINT>(specular_pmrem_uav_mips.size());
			constexpr UINT THREAD_GROUP = 8;
			const UINT MAX_SPECULAR_SAMPLES = 512;
			const UINT MIN_SPECULAR_SAMPLES = 16;

			for (UINT mip = 0; mip < SPECULAR_MIP_LEVELS; ++mip)
			{
				SpecularConstants scSpec{};
				scSpec.roughness = static_cast<float>(mip) / static_cast<float>(std::max<UINT>(1, SPECULAR_MIP_LEVELS - 1));

				UINT samples = static_cast<UINT>(MAX_SPECULAR_SAMPLES * (1.0f - scSpec.roughness) + 0.5f);
				samples = std::max<UINT>(MIN_SPECULAR_SAMPLES, samples);
				scSpec.numSamples = samples;

				dc->UpdateSubresource(specular_cb.Get(), 0, nullptr, &scSpec, 0, 0);

				ID3D11UnorderedAccessView* pmremUavPtr = specular_pmrem_uav_mips[mip].Get();
				dc->CSSetUnorderedAccessViews(0, 1, &pmremUavPtr, nullptr);

				UINT mipSize = 1;
				if (specular_pmrem_texture)
				{
					D3D11_TEXTURE2D_DESC specDesc = {};
					specular_pmrem_texture->GetDesc(&specDesc);
					mipSize = std::max<UINT>(1, specDesc.Width >> mip);
				}

				UINT dispatchSize = (mipSize + THREAD_GROUP - 1) / THREAD_GROUP;
				dc->Dispatch(dispatchSize, dispatchSize, 6);

				dc->CSSetUnorderedAccessViews(0, 1, pNullUAV, nullptr);
			}

			dc->CSSetShaderResources(0, 1, pNullSRV);
			dc->CSSetShader(nullptr, nullptr, 0);
		}

		skyMap->renderSky(dc, viewProjection);
	}

	const AtmosphereConstants& atmosphereData = skyMap->getAtmosphereConstants();
	if (volumetricCloud)
	{
		if (skyMap)
		{
			ID3D11ShaderResourceView* skySrv = skyMap->getSkyCubemapSRV();
			if (skySrv)
			{
				//volumetricCloud->blit(dc, skySrv, skyMap->getTransmittanceSRV(), diffuse_iem_srv.Get(), atmosphereData);
			}
		}
	}

	dc->PSSetShaderResources(7, 1, lut_charrlie_srv.GetAddressOf());
	dc->PSSetShaderResources(8, 1, diffuse_iem_srv.GetAddressOf());
	dc->PSSetShaderResources(9, 1, specular_pmrem_srv.GetAddressOf());
	dc->PSSetShaderResources(10, 1, lut_ggx_srv.GetAddressOf());

	graphics->SettingRenderContext([](ID3D11DeviceContext* dc, RenderContext* rc) {
		dc->PSSetSamplers(0, 1, rc->samplerStates[static_cast<uint32_t>(SAMPLER_STATE::POINT)].GetAddressOf());
		dc->PSSetSamplers(1, 1, rc->samplerStates[static_cast<uint32_t>(SAMPLER_STATE::LINEAR)].GetAddressOf());
		dc->PSSetSamplers(2, 1, rc->samplerStates[static_cast<uint32_t>(SAMPLER_STATE::ANISOTROPIC)].GetAddressOf());
		dc->OMSetBlendState(rc->blendStates[static_cast<uint32_t>(BLEND_STATE::ALPHABLENDING)].Get(), nullptr, 0xFFFFFFFF);
		dc->OMSetDepthStencilState(rc->depthStencilStates[static_cast<uint32_t>(DEPTH_STENCIL_STATE::ON_ON)].Get(), 0);
		dc->RSSetState(rc->rasterizerStates[static_cast<uint32_t>(RASTERIZER_STATE::SOLID_CULLNONE)].Get());
		});

	LIGHT_CONSTANT lc;
	{
		lc.ambientColor = AmbientColor;
		lc.lightDirection = LightDirection;
		lc.lightColor = LightColor;
		lc.iblParams = DirectX::XMFLOAT4(iblDiffuseIntensity, iblSpecularIntensity, iblSheenIntensity, directSheenIntensity);
	}

	{
		dc->UpdateSubresource(lightBuffer.Get(), 0, 0, &lc, 0, 0);
		dc->VSSetConstantBuffers(2, 1, lightBuffer.GetAddressOf());
		dc->PSSetConstantBuffers(2, 1, lightBuffer.GetAddressOf());

		MaterialRoughnessConstants roughnessCB{};
		roughnessCB.global_roughness_scale = globalRoughnessScale;
		dc->UpdateSubresource(material_roughness_cb.Get(), 0, nullptr, &roughnessCB, 0, 0);
		dc->PSSetConstantBuffers(5, 1, material_roughness_cb.GetAddressOf());

		if (useCascadeShadowMap && cascadeShadowMap)
		{
			cascadeShadowMap->SetShaderResources(dc, 12);
			cascadeShadowMap->SetConstantBuffer(dc, 4);
			cascadeShadowMap->SetSamplerState(dc, 10);
		}

		ID3D11DepthStencilView* sceneDSV = dsv;
		if (gbuffer)
		{
			// GBufferのRT1-RT3とDSVをクリア
			const float clear[4] = { 0, 0, 0, 0 };
			dc->ClearRenderTargetView(gbuffer->get_rtv(1), clear);
			dc->ClearRenderTargetView(gbuffer->get_rtv(2), clear);
			dc->ClearRenderTargetView(gbuffer->get_rtv(3), clear);
			dc->ClearDepthStencilView(gbuffer->get_dsv(), D3D11_CLEAR_DEPTH | D3D11_CLEAR_STENCIL, 1.0f, 0);

			// MRT: RT0=BackBuffer, RT1..RT3=GBuffer
			ID3D11RenderTargetView* mrts[4] = {
				rtv,
				gbuffer->get_rtv(1), // normal/roughness を格納
				gbuffer->get_rtv(2), // emissiveなど（未使用でもOK）
				gbuffer->get_rtv(3)  // world posなど（未使用でもOK）
			};
			dc->OMSetRenderTargets(4, mrts, gbuffer->get_dsv());

			// ステージを描画（Gbuffer_PSが出力するSV_Target1/2/3が正しく受け皿に入る）
			StageManager::instance()->render(dc);

			sceneDSV = gbuffer->get_dsv();
			dc->OMSetRenderTargets(1, &rtv, sceneDSV);
		}
		else
		{
			// フォールバック: 従来通り
			StageManager::instance()->render(dc);
		}

		{
			Microsoft::WRL::ComPtr<ID3D11Resource> rtvRes;
			rtv->GetResource(rtvRes.GetAddressOf());

			Microsoft::WRL::ComPtr<ID3D11Texture2D> backbufferTex;
			rtvRes.As(&backbufferTex);

			D3D11_TEXTURE2D_DESC bbDesc{};
			backbufferTex->GetDesc(&bbDesc);

			const bool needCreateSceneColor =
				!sceneColorCopyTex ||
				[this, &bbDesc]() {
				D3D11_TEXTURE2D_DESC cur{};
				sceneColorCopyTex->GetDesc(&cur);
				return cur.Width != bbDesc.Width ||
					cur.Height != bbDesc.Height ||
					cur.Format != bbDesc.Format;
				}();

			if (needCreateSceneColor)
			{
				D3D11_TEXTURE2D_DESC copyDesc{};
				copyDesc.Width = bbDesc.Width;
				copyDesc.Height = bbDesc.Height;
				copyDesc.MipLevels = 1;
				copyDesc.ArraySize = 1;
				copyDesc.Format = bbDesc.Format;
				copyDesc.SampleDesc.Count = 1;
				copyDesc.SampleDesc.Quality = 0;
				copyDesc.Usage = D3D11_USAGE_DEFAULT;
				copyDesc.BindFlags = D3D11_BIND_SHADER_RESOURCE;
				copyDesc.CPUAccessFlags = 0;
				copyDesc.MiscFlags = 0;

				sceneColorCopyTex.Reset();
				sceneColorCopySRV.Reset();

				HRESULT hr = DeviceManager::instance()->getDevice()->CreateTexture2D(&copyDesc, nullptr, sceneColorCopyTex.GetAddressOf());
				_ASSERT_EXPR(SUCCEEDED(hr), hrTrace(hr));

				D3D11_SHADER_RESOURCE_VIEW_DESC srvDesc{};
				srvDesc.Format = copyDesc.Format;
				srvDesc.ViewDimension = D3D11_SRV_DIMENSION_TEXTURE2D;
				srvDesc.Texture2D.MostDetailedMip = 0;
				srvDesc.Texture2D.MipLevels = 1;

				hr = DeviceManager::instance()->getDevice()->CreateShaderResourceView(sceneColorCopyTex.Get(), &srvDesc, sceneColorCopySRV.GetAddressOf());
				_ASSERT_EXPR(SUCCEEDED(hr), hrTrace(hr));
			}

			if (bbDesc.SampleDesc.Count > 1)
			{
				dc->ResolveSubresource(sceneColorCopyTex.Get(), 0, backbufferTex.Get(), 0, bbDesc.Format);
			}
			else
			{
				dc->CopyResource(sceneColorCopyTex.Get(), backbufferTex.Get());
			}
		}
	}

	if (useSSR && ssr && sceneColorCopySRV) {
		Camera* cam = Camera::instance();
		const auto* view = cam->getView();
		const auto* proj = cam->getProjection();

		ssr->UpdateConstants(
			dc,
			*view,
			*proj,
			0.1f,                // near（カメラ設定に合わせる）
			5000.0f,             // far （カメラ設定に合わせる）
			mgr->getScreenWidth(),
			mgr->getScreenHeight(),
			ssrParams);

		ID3D11ShaderResourceView* normalRoughnessSRV = gbuffer ? gbuffer->get_srv(1) : nullptr; // rt1: normal/roughness
		ID3D11ShaderResourceView* depthSRV = gbuffer ? gbuffer->get_depth_srv() : mgr->getDepthShaderResourceView();
		ID3D11RenderTargetView * savedRTV = rtv;
		ID3D11DepthStencilView * savedDSV = gbuffer ? gbuffer->get_dsv() : dsv;
		

		ssr->Execute(dc, sceneColorCopySRV.Get(), normalRoughnessSRV, depthSRV);
		ssrColorSRV = ssr->GetResultSRV();

		// --- バックバッファに戻す（重要） ---
		dc->OMSetRenderTargets(1, &savedRTV, savedDSV);
	}
	else {
		ssrColorSRV.Reset();
	}

	if (water_simulation)
	{
	ID3D11DepthStencilView * sceneDSV = gbuffer ? gbuffer->get_dsv() : dsv;
	dc->OMSetRenderTargets(1, &rtv, sceneDSV);
	
	ID3D11ShaderResourceView * sceneSRV = sceneColorCopySRV.Get();
	ID3D11ShaderResourceView * skySrv = (skyMap) ? skyMap->getSkyCubemapSRV() : nullptr;
	ID3D11ShaderResourceView * ssrSRV = ssrColorSRV ? ssrColorSRV.Get() : nullptr;
	ID3D11ShaderResourceView * rippleSRV = water_simulation->GetRippleSimulation()->GetDisplacementMap();
	
	water_simulation->Draw(dc, sceneSRV, skySrv, ssrSRV, rippleSRV);
	}

	if (volumetricFog && cascadeShadowMap)
	{
		ID3D11ShaderResourceView* depthSRV = mgr->getDepthShaderResourceView();

		ID3D11ShaderResourceView* shadowSRVs[4] = {
			cascadeShadowMap->GetShadowMapSRV(0),
			cascadeShadowMap->GetShadowMapSRV(1),
			cascadeShadowMap->GetShadowMapSRV(2),
			cascadeShadowMap->GetShadowMapSRV(3)
		};

		if (depthSRV && shadowSRVs[0])
		{
			volumetricFog->cascade_constants = cascadeShadowMap->GetConstants();

			auto fogAtmosphereData = skyMap->getAtmosphereConstants();

			float dayNightFactor = max(0.0f, fogAtmosphereData.sunDirection.y + 0.2f);

			dayNightFactor = min(dayNightFactor, 1.0f);

			fogAtmosphereData.sunIntensity = dayNightFactor;

			volumetricFog->atmosphere_constants_data = fogAtmosphereData;

			volumetricFog->scene_constants = sc;

			ID3D11ShaderResourceView* cloudSRV = nullptr;

			volumetricCloud->generateCloudShadow(dc);
			cloudSRV = volumetricCloud->getCloudShadowSRV();

			//volumetricFog->blit(dc, depthSRV, shadowSRVs, cloudSRV, rtv, dsv);
		}
	}

	EffectManager::instance()->render(view, proj);

	graphics->getLineRenderer()->render(dc, *view, *proj);
	graphics->getDebugRenderer()->render(dc, *view, *proj);

	graphics->SettingRenderContext([](ID3D11DeviceContext* dc, RenderContext* rc) {
		dc->PSSetSamplers(0, 1, rc->samplerStates[static_cast<uint32_t>(SAMPLER_STATE::POINT)].GetAddressOf());
		dc->PSSetSamplers(1, 1, rc->samplerStates[static_cast<uint32_t>(SAMPLER_STATE::LINEAR)].GetAddressOf());
		dc->PSSetSamplers(2, 1, rc->samplerStates[static_cast<uint32_t>(SAMPLER_STATE::ANISOTROPIC)].GetAddressOf());
		dc->OMSetBlendState(rc->blendStates[static_cast<uint32_t>(BLEND_STATE::ALPHABLENDING)].Get(), nullptr, 0xFFFFFFFF);
		dc->OMSetDepthStencilState(rc->depthStencilStates[static_cast<uint32_t>(DEPTH_STENCIL_STATE::OFF_OFF)].Get(), 0);
		dc->RSSetState(rc->rasterizerStates[static_cast<uint32_t>(RASTERIZER_STATE::SOLID_CULLNONE)].Get());
		});

	{
		// 2D描画は現在なし
	}

	DebugGui();

	if (!m_queryStarted)
	{
		dc->End(m_queryEndFrame.Get());
		dc->End(m_queryDisjoint.Get());
		m_queryStarted = true;
	}
}

void GameScene::render_shadow(ID3D11DeviceContext* dc)
{
	if (!useCascadeShadowMap || !cascadeShadowMap)
		return;

	cascadeShadowMap->UnbindShaderResources(dc, 12);

	D3D11_VIEWPORT originalViewport;
	UINT numViewports = 1;
	dc->RSGetViewports(&numViewports, &originalViewport);

	Camera* camera = Camera::instance();
	cascadeShadowMap->CalculateCascades(
		dc,
		*camera->getView(),
		*camera->getProjection(),
		LightDirection,
		DirectX::XMConvertToRadians(45.0f),
		static_cast<float>(DeviceManager::instance()->getScreenWidth()) /
		static_cast<float>(DeviceManager::instance()->getScreenHeight()),
		*camera->getPosition());

	for (int i = 0; i < CASCADE_COUNT; ++i)
	{
		cascadeShadowMap->BeginShadowRender(dc, i);

		dc->OMSetDepthStencilState(GraphicsManager::instance()->getDepthStencilStates(DEPTH_STENCIL_STATE::ON_ON).Get(), 0);

		SceneConstants shadowPassConstants;
		DirectX::XMStoreFloat4x4(
			&shadowPassConstants.view_projection,
			DirectX::XMLoadFloat4x4(&cascadeShadowMap->GetConstants().cascade_light_view_projection[i]));
		dc->UpdateSubresource(buffer.Get(), 0, 0, &shadowPassConstants, 0, 0);
		dc->VSSetConstantBuffers(1, 1, buffer.GetAddressOf());

		StageManager::instance()->renderShadow(dc);

		cascadeShadowMap->EndShadowRender(dc);
	}

	dc->RSSetViewports(1, &originalViewport);

	ID3D11RenderTargetView* rtv = DeviceManager::instance()->getRenderTargetView();
	ID3D11DepthStencilView* dsv = DeviceManager::instance()->getDepthStencilView();
	dc->OMSetRenderTargets(1, &rtv, dsv);
}
void GameScene::injectRippleFromCursor()
{
	if (!water_simulation)
		return;

	Mouse* mouse = InputManager::instance()->getMouse();
	if (!(mouse->getButton() & Mouse::BTN_LEFT))
		return;

	DeviceManager* devicmgr = DeviceManager::instance();
	const float screenW = static_cast<float>(devicmgr->getScreenWidth());
	const float screenH = static_cast<float>(devicmgr->getScreenHeight());

	float ndcX = (static_cast<float>(mouse->getPositionX()) / screenW) * 2.0f - 1.0f;
	float ndcY = (static_cast<float>(mouse->getPositionY()) / screenH) * 2.0f - 1.0f;
	ndcY = -ndcY; // 画面座標→NDC（Y反転）

	Camera* cam = Camera::instance();
	DirectX::XMMATRIX view = DirectX::XMLoadFloat4x4(cam->getView());
	DirectX::XMMATRIX proj = DirectX::XMLoadFloat4x4(cam->getProjection());
	DirectX::XMMATRIX invViewProj = DirectX::XMMatrixInverse(nullptr, view * proj);

	DirectX::XMVECTOR nearPoint = DirectX::XMVectorSet(ndcX, ndcY, 0.0f, 1.0f);
	DirectX::XMVECTOR farPoint = DirectX::XMVectorSet(ndcX, ndcY, 1.0f, 1.0f);

	nearPoint = DirectX::XMVector4Transform(nearPoint, invViewProj);
	farPoint = DirectX::XMVector4Transform(farPoint, invViewProj);

	nearPoint = DirectX::XMVectorScale(nearPoint, 1.0f / DirectX::XMVectorGetW(nearPoint));
	farPoint = DirectX::XMVectorScale(farPoint, 1.0f / DirectX::XMVectorGetW(farPoint));

	DirectX::XMVECTOR dir = DirectX::XMVector3Normalize(DirectX::XMVectorSubtract(farPoint, nearPoint));
	DirectX::XMVECTOR origin = nearPoint;

	const float dirY = DirectX::XMVectorGetY(dir);
	if (fabsf(dirY) < 1e-5f)
		return;

	const float waterY = water_simulation->m_worldOffsetY;
	const float t = (waterY - DirectX::XMVectorGetY(origin)) / dirY;
	if (t < 0.0f)
		return;

	DirectX::XMVECTOR hit = DirectX::XMVectorAdd(origin, DirectX::XMVectorScale(dir, t));
	DirectX::XMFLOAT3 hitPos;
	DirectX::XMStoreFloat3(&hitPos, hit);

	const auto* rippleSim = water_simulation->GetRippleSimulation();
	if (!rippleSim)
		return;

	DirectX::XMFLOAT3 waterCenter = water_simulation->GetWorldCenter();
	DirectX::XMFLOAT2 waterSize = water_simulation->GetWorldSize();
	const float halfX = waterSize.x * 0.5f;
	const float halfZ = waterSize.y * 0.5f;

	const float u = (hitPos.x - waterCenter.x + halfX) / waterSize.x;
	const float v = (hitPos.z - waterCenter.z + halfZ) / waterSize.y;

	if (u < 0.0f || u > 1.0f || v < 0.0f || v > 1.0f)
		return;

	const float rippleResX = static_cast<float>(rippleSim->GetWidth());
	const float rippleResY = static_cast<float>(rippleSim->GetHeight());
	DirectX::XMFLOAT2 rippleCenter = { u * rippleResX, v * rippleResY };

	water_simulation->GetRippleSimulation()->InjectRipple(
		DeviceManager::instance()->getDeviceContext(),
		rippleCenter,
		-1.0f,   // 強さ（負で波紋を生成）
		8.0f     // 半径
	);
}

void GameScene::injectAutoRipple(float elapsedTime)
{
	if (!water_simulation)
		return;

	m_rippleTimer += elapsedTime;
	if (m_rippleTimer < m_autoRippleInterval)
		return;

	m_rippleTimer = 0.0f;

	const auto* rippleSim = water_simulation->GetRippleSimulation();
	if (!rippleSim)
		return;

	DirectX::XMFLOAT2 center = {
		static_cast<float>(rippleSim->GetWidth()) * 0.5f,
		static_cast<float>(rippleSim->GetHeight()) * 0.5f };

	water_simulation->GetRippleSimulation()->InjectRipple(
		DeviceManager::instance()->getDeviceContext(),
		center,
		-0.2f,   // 弱めの周期波紋
		5.0f
	);
}
void GameScene::DebugGui()
{
	ImGui::Begin("Imgui");

	if (ImGui::TreeNode("Performance"))
	{
		ImGui::Text("FPS: %.1f", m_fps);
		ImGui::PlotLines("##FPS", m_fpsHistory, GRAPH_HISTORY_COUNT, 0, nullptr, 0.0f, 144.0f, ImVec2(0, 40));

		ImGui::Text("CPU: %.1f %%", m_cpuUsage);
		ImGui::PlotLines("##CPU", m_cpuHistory, GRAPH_HISTORY_COUNT, 0, nullptr, 0.0f, 100.0f, ImVec2(0, 40));

		ImGui::Text("GPU: %.1f %%", m_gpuUsage);
		ImGui::PlotLines("##GPU", m_gpuHistory, GRAPH_HISTORY_COUNT, 0, nullptr, 0.0f, 100.0f, ImVec2(0, 40));

		ImGui::TreePop();
	}

	if (ImGui::TreeNode("Stage Background"))
	{
		if (stageBackground)
		{
			ImGui::DragFloat3("Position", &stageBackground->position.x, 0.1f);
			ImGui::DragFloat3("Scale", &stageBackground->scale.x, 0.1f);
		}
		ImGui::TreePop();
	}
	if (ImGui::TreeNode("Sun & Sky"))
	{
		ImGui::Checkbox("Day/Night Cycle", &m_isDayNightCycleEnabled);

		if (!m_isDayNightCycleEnabled)
		{
			if (skyMap && skyMap->skyType == sky_map::SkyType::Procedural)
			{
				DirectX::XMVECTOR lightDir = DirectX::XMLoadFloat4(&LightDirection);
				DirectX::XMStoreFloat3(&skyMap->atmosphere_constants_data.sunDirection,
					DirectX::XMVector3Normalize(DirectX::XMVectorNegate(lightDir)));
			}
		}
		ImGui::ColorEdit3("AmbientColor", &AmbientColor.x);

		if (skyMap && skyMap->skyType == sky_map::SkyType::Procedural)
		{
			auto& params = skyMap->atmosphere_constants_data;

			ImGui::Separator();
			ImGui::Text("Procedural Sky");

			if (ImGui::DragFloat3("sunDirection", &params.sunDirection.x, 0.01f, -1.0f, 1.0f))
			{
				DirectX::XMVECTOR sunDir = DirectX::XMLoadFloat3(&params.sunDirection);
				DirectX::XMVECTOR lenVec = DirectX::XMVector3Length(sunDir);
				float len = DirectX::XMVectorGetX(lenVec);
				if (len > 1e-6f)
				{
					sunDir = DirectX::XMVector3Normalize(sunDir);
					DirectX::XMStoreFloat3(&params.sunDirection, sunDir);

					DirectX::XMVECTOR newLight = DirectX::XMVectorSetW(DirectX::XMVectorNegate(sunDir), 0.0f);
					DirectX::XMStoreFloat4(&LightDirection, newLight);
				}
			}

			ImGui::SliderFloat("Sun Intensity", &params.sunIntensity, 0.0f, 10000.0f);
			ImGui::SliderFloat("Night Intensity", &params.nightIntensity, 0.0f, 0.1f, "%.4f");

			ImGui::Separator();
			ImGui::Text("Sky Colors");

			ImGui::ColorEdit3("Rayleigh Coefficient", &params.rayleighScatteringCoefficient.x);

			ImGui::SliderFloat("Scale Height##Rayleigh", &params.rayleighScaleHeight, 0.1f, 20.0f);

			ImGui::Separator();
			ImGui::Text("Mie (Haze, Sun Corona)");
			ImGui::SliderFloat("Scattering Coeff##Mie", &params.mieScatteringCoefficient, 0.0f, 0.0001f, "%.6f");
			ImGui::SliderFloat("Scale Height##Mie", &params.mieScaleHeight, 0.1f, 5.0f);
			ImGui::SliderFloat("Eccentricity", &params.mieEccentricity, 0.0f, 0.999f);
		}

		ImGui::TreePop();
	}

	if (ImGui::TreeNode("Volumetric Cloud"))
	{
		if (volumetricCloud)
		{
			auto& params = volumetricCloud->volumetric_cloud_constant_data;
			ImGui::DragFloat2("Wind Direction", &params.wind_direction.x, 0.01f, -1.0f, 1.0f);
			ImGui::DragFloatRange2("Cloud Altitudes", &params.cloud_altitudes_min_max.x, &params.cloud_altitudes_min_max.y, 0.1f, 6300.0f, 6600.0f);
			ImGui::DragFloat("Wind Speed", &params.wind_speed, 0.0f, 20.0f);
			ImGui::DragFloat("Density Scale", &params.density_scale, 0.01f, 0.2f);
			ImGui::DragFloat("Cloud Coverage Scale", &params.cloud_coverage_scale, 0.1f, 1.0f);
			ImGui::DragFloat("Rain Cloud Absorption", &params.rain_cloud_absorption_scale, 0.0f, 1.0f);
			ImGui::DragFloat("Cloud Type Scale", &params.cloud_type_scale, 0.0f, 1.0f);
			ImGui::DragFloat("Horizon Distance Scale", &params.horizon_distance_scale, 0.1f, 5.0f);
			ImGui::DragFloat("Low Freq Sampling Scale", &params.low_frequency_perlin_worley_sampling_scale, 0.0f, 1.0f);
			ImGui::DragFloat("High Freq Sampling Scale", &params.high_frequency_worley_sampling_scale, 0.0f, 1.0f);
			ImGui::DragFloat("Long Distance Scale", &params.cloud_density_long_distance_scale, 1.0f, 50.0f);
			ImGui::Checkbox("Powdered Sugar Effect", reinterpret_cast<bool*>(&params.enable_powdered_sugar_efffect));
			ImGui::SliderInt("Ray Marching Steps", &params.ray_marching_steps, 32, 256);
			ImGui::Checkbox("Auto Ray Marching Steps", reinterpret_cast<bool*>(&params.auto_ray_marching_steps));
		}
		ImGui::TreePop();
	}

	if (ImGui::TreeNode("Volumetric Fog"))
	{
		if (volumetricFog)
		{
			auto& params = volumetricFog->volumetric_fog_constant_data;
			ImGui::ColorEdit4("Fog Color", params.fog_color);
			ImGui::DragFloat("Fog Intensity", &params.fog_color[3], 0.01f, 0.0f, 10.0f);
			ImGui::DragFloat("Fog Density", &params.fog_density, 0.001f, 0.0f, 1.0f);
			ImGui::DragFloat("Height Falloff", &params.fog_height_falloff, 0.001f, 0.0f, 1.0f);
			ImGui::DragFloat("Ground Level", &params.ground_level, 0.1f, -100.0f, 100.0f);
			ImGui::DragFloat("Cutoff Distance", &params.fog_cutoff_distance, 1.0f, 0.0f, 5000.0f);
			ImGui::SliderFloat("Mie Scattering", &params.mie_scattering_coef, 0.0f, 1.0f);
			ImGui::SliderFloat("Time Scale", &params.time_scale, 0.0f, 2.0f);
			ImGui::SliderFloat("Noise Scale", &params.noise_scale, 0.0f, 1.0f);
			ImGui::Checkbox("Enable Dither", reinterpret_cast<bool*>(&params.enable_dither));
		}
		ImGui::TreePop();
	}

	if (ImGui::TreeNode("Water"))
	{
		if (water_simulation)
		{
			water_simulation->DrawDebugGui();
		}
		ImGui::TreePop();
	}

	if (ImGui::TreeNode("IBL"))
	{
		ImGui::SliderFloat("Diffuse IBL", &iblDiffuseIntensity, 0.0f, 2.0f);
		ImGui::SliderFloat("Specular IBL", &iblSpecularIntensity, 0.0f, 2.0f);
		ImGui::SliderFloat("Sheen IBL", &iblSheenIntensity, 0.0f, 2.0f);
		ImGui::SliderFloat("Sheen Direct", &directSheenIntensity, 0.0f, 2.0f);

		ImGui::SliderFloat("Global Roughness", &globalRoughnessScale, 0.0f, 3.0f);

		ImGui::TreePop();
	}

	if (ImGui::TreeNode("Cascade Shadow Map Debug"))
	{
		ImGui::Checkbox("Use Cascade Shadow Map", &useCascadeShadowMap);

		if (cascadeShadowMap)
		{
			ImGui::Text("Light Direction: (%.3f, %.3f, %.3f)",
				LightDirection.x, LightDirection.y, LightDirection.z);

			float lightLength = sqrt(
				LightDirection.x * LightDirection.x +
				LightDirection.y * LightDirection.y +
				LightDirection.z * LightDirection.z);
			ImGui::Text("Light Direction Length: %.6f", lightLength);

			float lightDistance = cascadeShadowMap->GetLightDistance();
			if (ImGui::SliderFloat("Light Distance", &lightDistance, 50.0f, 1000.0f))
			{
				cascadeShadowMap->SetLightDistance(lightDistance);
			}

			auto& constants = cascadeShadowMap->GetConstants();
			ImGui::SliderFloat4("Shadow Bias", &constants.cascade_shadow_bias.x, 0.0f, 0.01f, "%.6f");
			ImGui::SliderFloat("Shadow Attenuation", &constants.cascade_shadow_attenuation, 0.0f, 1.0f);

			bool displayCascadeArea = static_cast<bool>(constants.display_cascade_area);
			if (ImGui::Checkbox("Display Cascade Area", &displayCascadeArea))
			{
				constants.display_cascade_area = static_cast<BOOL>(displayCascadeArea);
			}

			Camera* camera = Camera::instance();
			const DirectX::XMFLOAT3* eye = camera->getEye();
			ImGui::Text("Camera Position: (%.2f, %.2f, %.2f)", eye->x, eye->y, eye->z);
		}
		ImGui::TreePop();
	}

	if (ImGui::TreeNode("Camera Debug"))
	{
		ImGui::Text("Free Camera: Enabled");
		ImGui::TreePop();
	}

	ImGui::End();
}

void GameScene::updateFreeCamera(float elapsedTime)
{
	Mouse* mouse = InputManager::instance()->getMouse();
	Camera* camera = Camera::instance();

	float moveX = static_cast<float>(mouse->getDeltaX());
	float moveY = static_cast<float>(mouse->getDeltaY());

	if (mouse->getButton() & Mouse::BTN_RIGHT)
	{
		m_freeCameraAngle.y += moveX * 0.005f;
		if (m_freeCameraAngle.y > DirectX::XM_PI)
			m_freeCameraAngle.y -= DirectX::XM_2PI;
		else if (m_freeCameraAngle.y < -DirectX::XM_PI)
			m_freeCameraAngle.y += DirectX::XM_2PI;

		m_freeCameraAngle.x += moveY * 0.005f;
		const float maxPitch = DirectX::XMConvertToRadians(89.9f);
		const float minPitch = -DirectX::XMConvertToRadians(89.9f);
		if (m_freeCameraAngle.x > maxPitch)
			m_freeCameraAngle.x = maxPitch;
		else if (m_freeCameraAngle.x < minPitch)
			m_freeCameraAngle.x = minPitch;
	}
	else if (mouse->getButton() & Mouse::BTN_MIDDLE)
	{
		DirectX::XMMATRIX viewMatrix = DirectX::XMLoadFloat4x4(camera->getView());
		DirectX::XMMATRIX worldMatrix = DirectX::XMMatrixInverse(nullptr, viewMatrix);
		DirectX::XMFLOAT4X4 W;
		DirectX::XMStoreFloat4x4(&W, worldMatrix);

		float scale = m_freeCameraRange * 0.001f;
		float panX = moveX * scale;
		float panY = moveY * scale;

		m_freeCameraTarget.x -= W._11 * panX;
		m_freeCameraTarget.y -= W._12 * panX;
		m_freeCameraTarget.z -= W._13 * panX;

		m_freeCameraTarget.x += W._21 * panY;
		m_freeCameraTarget.y += W._22 * panY;
		m_freeCameraTarget.z += W._23 * panY;
	}

	int wheel = mouse->getWheel();
	if (wheel != 0)
	{
		m_freeCameraRange -= static_cast<float>(wheel) * m_freeCameraRange * 0.001f;
		if (m_freeCameraRange < 0.1f) m_freeCameraRange = 0.1f;
	}

	float sx = ::sinf(m_freeCameraAngle.x);
	float cx = ::cosf(m_freeCameraAngle.x);
	float sy = ::sinf(m_freeCameraAngle.y);
	float cy = ::cosf(m_freeCameraAngle.y);

	DirectX::XMVECTOR focusVec = DirectX::XMLoadFloat3(&m_freeCameraTarget);
	DirectX::XMVECTOR frontVec = DirectX::XMVectorSet(-cx * sy, -sx, -cx * cy, 0.0f);
	DirectX::XMVECTOR distanceVec = DirectX::XMVectorReplicate(m_freeCameraRange);

	frontVec = DirectX::XMVectorMultiply(frontVec, distanceVec);
	DirectX::XMVECTOR eyeVec = DirectX::XMVectorSubtract(focusVec, frontVec);

	DirectX::XMFLOAT3 eyePos;
	DirectX::XMStoreFloat3(&eyePos, eyeVec);

	camera->setLookAt(eyePos, m_freeCameraTarget, DirectX::XMFLOAT3(0.0f, 1.0f, 0.0f));
}