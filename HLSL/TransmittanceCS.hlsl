#include "Atmosphere.hlsli"

// 出力先: 2Dテクスチャ (R,G,B = 透過率)
RWTexture2D<float4> g_TransmittanceLUT : register(u0);

static const int NUM_SAMPLES = 40; // 積分サンプル数

// (u, v) から (高度, cosθ) へのマッピング定数
// 256x64 程度の解像度を想定
[numthreads(8, 8, 1)]
void main(uint3 dispatchID : SV_DispatchThreadID)
{
    uint width, height;
    g_TransmittanceLUT.GetDimensions(width, height);

    if (dispatchID.x >= width || dispatchID.y >= height)
        return;

    // UV座標 [0, 1]
    float u = (float) dispatchID.x / (float) (width - 1);
    float v = (float) dispatchID.y / (float) (height - 1);

    // --- マッピング ---
    // Y軸: 高度 (地表 ~ 大気上端)
    float r = planetRadius + (atmosphereRadius - planetRadius) * v;
    
    // X軸: 太陽の天頂角のコサイン ( -1.0 ~ 1.0 )
    // ここでは単純化のため線形マッピングしますが、品質向上のため非線形にすることも多いです
    float mu = u * 2.0 - 1.0;

    // レイの始点（惑星中心からの距離 r）
    float3 rayOrigin = float3(0, r, 0);
    // レイの方向（天頂（Y軸）に対して角度 mu を持つベクトル）
    float sinTheta = sqrt(max(0.0, 1.0 - mu * mu));
    float3 rayDir = float3(sinTheta, mu, 0);

    // --- 大気との交差判定 ---
    // 余弦定理などを使って大気上端までの距離を求める
    // r^2 + d^2 + 2rd*mu = R_atm^2  -> d^2 + 2r*mu*d + (r^2 - R_atm^2) = 0
    float a = 1.0;
    float b = 2.0 * r * mu;
    float c = r * r - atmosphereRadius * atmosphereRadius;
    float d = b * b - 4.0 * a * c;
    
    // 完全に埋もれている、あるいは計算誤差対策
    if (d < 0.0)
    {
        g_TransmittanceLUT[dispatchID.xy] = float4(0, 0, 0, 1);
        return;
    }
    
    float distanceToTop = (-b + sqrt(d)) / (2.0 * a);
    if (distanceToTop < 0.0)
        distanceToTop = 0.0; // 本来ありえないが念のため

    // --- レイマーチングで透過率を計算 ---
    float3 opticalDepth = 0;
    float stepSize = distanceToTop / float(NUM_SAMPLES);
    float3 currentPos = rayOrigin;

    for (int i = 0; i < NUM_SAMPLES; ++i)
    {
        float3 samplePos = currentPos + rayDir * (stepSize * 0.5);
        float h = length(samplePos) - planetRadius;
        
        // 高さhでの密度
        float densityR = exp(-h / rayleighScaleHeight);
        float densityM = exp(-h / mieScaleHeight);

        opticalDepth.x += densityR * stepSize; // Rayleigh
        opticalDepth.y += densityM * stepSize; // Mie
        
        currentPos += rayDir * stepSize;
    }

    // 散乱係数を掛けて減衰計算
    // opticalDepth.x はレイリー密度積分、y はミー密度積分
    float3 extinction = opticalDepth.x * rayleighScatteringCoefficient + opticalDepth.y * mieScatteringCoefficient;
    float3 transmittance = exp(-extinction);

    g_TransmittanceLUT[dispatchID.xy] = float4(transmittance, 1.0);
}