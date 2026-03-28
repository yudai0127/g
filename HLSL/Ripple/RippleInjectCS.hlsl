// 読み取り側テクスチャに直接速度を加算（UAV）
// 1x1ディスパッチで中心＋半径範囲に放射状減衰で注入
RWTexture2D<float2> gTex : register(u0);

cbuffer InjectCB : register(b0)
{
    uint2 center; // 注入中心(ピクセル座標)
    float velocity; // 加算する速度の大きさ（正/負）
    float radius; // ピクセル半径（0で中心1pxのみ）
    float falloff; // 減衰 0..1（1で線形）
}

[numthreads(1, 1, 1)]
void main(uint3 id : SV_DispatchThreadID)
{
    uint w, h;
    gTex.GetDimensions(w, h);

    int rad = (int) max(radius, 0.0f);
    if (rad == 0)
    {
        uint2 p = uint2(min(max(center.x, 0u), w - 1), min(max(center.y, 0u), h - 1));
        float2 v = gTex[p];
        v.y += velocity;
        gTex[p] = v;
        return;
    }

    int2 c = int2(center);
    for (int dy = -rad; dy <= rad; ++dy)
    {
        for (int dx = -rad; dx <= rad; ++dx)
        {
            int2 p = c + int2(dx, dy);
            if ((uint) p.x >= w || (uint) p.y >= h)
                continue;

            float d = length(float2(dx, dy));
            if (d > radius)
                continue;

            float wgt = 1.0f - pow(saturate(d / radius), falloff);
            uint2 pp = uint2(p);
            float2 v = gTex[pp];
            v.y += velocity * wgt;
            gTex[pp] = v;
        }
    }
}