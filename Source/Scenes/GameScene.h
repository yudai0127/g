#pragma once

#include <DirectXMath.h>
#include <d3d11.h>
#include <wrl.h>

#include "Camera/CameraController.h"
#include "Scene.h"
#include "Graphics/ShaderConstants.h"
#include "Graphics/Sky/Skymap.h"
#include "Graphics/framebuffer.h"
#include "Graphics/fullscreen_quad.h"
#include "Graphics/CascadeShadowMap.h"
#include "Graphics/Water/Water.h"
#include "Graphics/SSR/SSR.h"
#include "Graphics/Gbuffer/Gbuffer.h"
#include "Graphics/VolumetricCloud/VolumetricCloud.h"
#include "Graphics/VolumetricFog/VolumetricFog.h"
#include "Stage/StageManager.h"
#include "Stage/StageBackground.h"

// ÉQÅ[ÉÄÉVÅ[Éì
class GameScene : public Scene
{
public:
	GameScene() {}
	~GameScene() override {}

	void initialize() override;
	void finalize() override;
	void update(float elapsedTime) override;
	void render() override;

	std::unique_ptr<framebuffer> framebuffers[8];
	std::unique_ptr<fullscreen_quad> bit_block_transfer;
	float critical_depth_value = 0.0f;

private:
	void render_shadow(ID3D11DeviceContext* dc);
	void DebugGui();
	void updateFreeCamera(float elapsedTime);
	void injectRippleFromCursor();
	void injectAutoRipple(float elapsedTime);

private:
	Microsoft::WRL::ComPtr<ID3D11Buffer> buffer;
	Microsoft::WRL::ComPtr<ID3D11InputLayout> inputLayout;
	Microsoft::WRL::ComPtr<ID3D11VertexShader> vertexShader;
	Microsoft::WRL::ComPtr<ID3D11PixelShader> pixelShader;

	struct LIGHT_CONSTANT
	{
		DirectX::XMFLOAT4 ambientColor;
		DirectX::XMFLOAT4 lightDirection;
		DirectX::XMFLOAT4 lightColor;
		DirectX::XMFLOAT4 iblParams;
	};
	Microsoft::WRL::ComPtr<ID3D11Buffer> lightBuffer;

	DirectX::XMFLOAT4 AmbientColor = { 0.1f, 0.1f, 0.09f, 0.0f };
	DirectX::XMFLOAT4 LightDirection = { 0.3f, -0.7f, 0.3f, 0.0f };
	DirectX::XMFLOAT4 LightColor = { 1.0f, 1.0f, 1.0f, 1.0f };

	float iblDiffuseIntensity = 1.0f;
	float iblSpecularIntensity = 1.0f;
	float iblSheenIntensity = 0.0f;
	float directSheenIntensity = 0.0f;

	Microsoft::WRL::ComPtr<ID3D11ShaderResourceView> diffuse_iem_srv;
	Microsoft::WRL::ComPtr<ID3D11ShaderResourceView> specular_pmrem_srv;
	Microsoft::WRL::ComPtr<ID3D11ShaderResourceView> lut_ggx_srv;
	Microsoft::WRL::ComPtr<ID3D11ShaderResourceView> lut_charrlie_srv;

private:
	std::unique_ptr<CameraController> cameraCtrl = nullptr;
	std::unique_ptr<sky_map> skyMap = nullptr;
	std::unique_ptr<VolumetricCloud> volumetricCloud = nullptr;
	std::unique_ptr<VolumetricFog> volumetricFog = nullptr;
	std::unique_ptr<StageBackground> stageBackground = nullptr;

	float m_elapsedTime = 0.0f;
	bool m_isDayNightCycleEnabled = true;

	bool useSpaceDivision = true;

	bool m_isFreeCameraMode = false;
	DirectX::XMFLOAT3 m_freeCameraTarget = { 0, 10, 0 };
	float m_freeCameraRange = 10.0f;
	DirectX::XMFLOAT2 m_freeCameraAngle = { 0, 0 };

	float m_fps = 0.0f;
	float m_cpuUsage = 0.0f;
	float m_gpuUsage = 0.0f;
	float m_performanceUpdateTimer = 0.0f;
	HANDLE m_processHandle;
	int m_numProcessors;
	ULARGE_INTEGER m_lastProcessKernelTime{};
	ULARGE_INTEGER m_lastProcessUserTime{};
	ULARGE_INTEGER m_lastSystemTime{};

private:
	std::unique_ptr<CascadeShadowMap> cascadeShadowMap;
	bool useCascadeShadowMap = true;

	bool showAnimSeqEditor = false;

private:
	Microsoft::WRL::ComPtr<ID3D11ComputeShader> irradiance_cs;
	Microsoft::WRL::ComPtr<ID3D11ComputeShader> specular_filter_cs;

	Microsoft::WRL::ComPtr<ID3D11Texture2D> diffuse_iem_texture;
	Microsoft::WRL::ComPtr<ID3D11UnorderedAccessView> diffuse_iem_uav;

	Microsoft::WRL::ComPtr<ID3D11Texture2D> specular_pmrem_texture;
	std::vector<Microsoft::WRL::ComPtr<ID3D11UnorderedAccessView>> specular_pmrem_uav_mips;

	Microsoft::WRL::ComPtr<ID3D11Buffer> specular_cb;
	struct SpecularConstants {
		float roughness;
		float padding[3];
		unsigned int numSamples;
		float padding2[3];
	};
	Microsoft::WRL::ComPtr<ID3D11Buffer> material_roughness_cb;
	struct MaterialRoughnessConstants {
		float global_roughness_scale;
		float padding[3];
	};
	float globalRoughnessScale = 1.0f;

private:
	std::unique_ptr<Water_Simulation> water_simulation = nullptr;
	Microsoft::WRL::ComPtr<ID3D11Texture2D> sceneColorCopyTex;
	Microsoft::WRL::ComPtr<ID3D11ShaderResourceView> sceneColorCopySRV;

	static inline float Lerp(float a, float b, float t) { return a + (b - a) * t; }

	Microsoft::WRL::ComPtr<ID3D11ShaderResourceView> ssrColorSRV;
	std::unique_ptr<Gbuffer> gbuffer;
	std::unique_ptr<ScreenSpaceReflection> ssr;
	bool useSSR = true;
	ScreenSpaceReflection::ParamCB ssrParams{};

	// Ripple control
	float m_rippleTimer = 0.0f;
	float m_autoRippleInterval = 1.5f;

	Microsoft::WRL::ComPtr<ID3D11Query> m_queryDisjoint;
	Microsoft::WRL::ComPtr<ID3D11Query> m_queryBeginFrame;
	Microsoft::WRL::ComPtr<ID3D11Query> m_queryEndFrame;

	bool m_queryStarted = false;

	static const int GRAPH_HISTORY_COUNT = 120;
	float m_fpsHistory[GRAPH_HISTORY_COUNT] = {};
	float m_cpuHistory[GRAPH_HISTORY_COUNT] = {};
	float m_gpuHistory[GRAPH_HISTORY_COUNT] = {};
};