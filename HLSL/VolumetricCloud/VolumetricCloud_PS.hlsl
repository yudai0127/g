#include "VolumetricCloud.hlsli"

static const float CLOUD_LIGHT_SCALE = 0.7;





// from: https://www.shadertoy.com/view/4sfgzs credit to iq
float hash(float3 p)
{
    p = frac(p * 0.3183099 + 0.1);
    p *= 17.0;
    return frac(p.x * p.y * p.z * (p.x + p.y + p.z));
}

// utility function that maps a value from one range to another
//float remap(float original_value, float original_min, float original_max, float new_min, float new_max)
//{
//    return new_min + (((original_value - original_min) / (original_max - original_min)) * (new_max - new_min));
//}

// henyey-greenstein phase function
float henyey_greenstein(float cos_theta, float g)
{
    return (1.0 - g * g) / (pow(1.0 + g * g - 2.0 * g * cos_theta, 1.50) * 4 * PI);
}

// simple analytic sky
float3 atmosphere(float3 eye_dir)
{
	// sun constants
#if 0	
	const float3 sun_direction = normalize(-directional_light_direction[0].xyz);
#else
    const float distance_to_sun = 1000.0;
    const float3 sun_direction = normalize(normalize(sunDirection.xyz) * distance_to_sun - camera_position.xyz);
#endif	
    const float3 light_color = float3(1.0, 1.0, 1.0);
    const float3 ground_color = float3(1.0, 1.0, 1.0);
	
	// optical length at zenith for molecules
    const float rayleigh_zenith_size = 8.4e3;
    const float mie_zenith_size = 1.25e3;
	//const float rayleigh = 2.0; // [0.0, 64.0]
    const float rayleigh = 1.0; // [0.0, 64.0]
    const float4 rayleigh_color = float4(0.26, 0.41, 0.58, 1.0);
    const float mie = 0.005; // [0.0, 1.0]
	//const float mie_eccentricity = 0.8; // [-1.0, +1.0]
    const float mie_eccentricity = 0.9; // [-1.0, +1.0]
    const float4 mie_color = float4(0.63, 0.77, 0.92, 1.0);

    const float turbidity = 10.0; // [0.0, 1000.0]
    const float exposure = 0.1; // [0.0, 128.0]
	
	
	
    float zenith_angle = clamp(dot(float3(0.0, 1.0, 0.0), sun_direction), -1.0, 1.0);
    float sun_energy = max(0.0, 1.0 - exp(-((PI * 0.5) - acos(zenith_angle)))) * 1000.0;
    float sun_fade = 1.0 - clamp(1.0 - exp(sun_direction.y), 0.0, 1.0);

	// rayleigh coefficients
    float rayleigh_coefficient = rayleigh - (1.0 * (1.0 - sun_fade));
    float3 rayleigh_beta = rayleigh_coefficient * rayleigh_color.rgb * 0.0001;
	// mie coefficients from Preetham
    float3 mie_beta = turbidity * mie * mie_color.rgb * 0.000434;

	// optical length
    float zenith = acos(clamp(dot(float3(0.0, 1.0, 0.0), eye_dir), 0.0, 1.0));

    float optical_mass = 1.0 / (cos(zenith) + 0.15 * pow(93.885 - degrees(zenith), -1.253));
    float rayleigh_scatter = rayleigh_zenith_size * optical_mass;
    float mie_scatter = mie_zenith_size * optical_mass;

	// light extinction based on thickness of atmosphere
    float3 extinction = exp(-(rayleigh_beta * rayleigh_scatter + mie_beta * mie_scatter));

	// in scattering
    float cos_theta = dot(eye_dir, sun_direction);

    float rayleigh_phase = (3.0 / (16.0 * PI)) * (1.0 + pow(cos_theta * 0.5 + 0.5, 2.0));
    float3 rayleigh_beta_theta = rayleigh_beta * rayleigh_phase;

    float mie_phase = henyey_greenstein(cos_theta, mie_eccentricity);
    float3 mie_beta_theta = mie_beta * mie_phase;

    float3 Li = pow(sun_energy * ((rayleigh_beta_theta + mie_beta_theta) / (rayleigh_beta + mie_beta)) * (1.0 - extinction), 1.5);
	// hack from https://github.com/mrdoob/three.js/blob/master/examples/jsm/objects/Sky.js
    Li *= lerp(1.0, pow(sun_energy * ((rayleigh_beta_theta + mie_beta_theta) / (rayleigh_beta + mie_beta)) * extinction, 0.5), clamp(pow(1.0 - zenith_angle, 5.0), 0.0, 1.0));

	// hack in the ground color
    Li *= lerp(ground_color, 1.0, smoothstep(-0.1, 0.1, dot(float3(0.0, 1.0, 0.0), eye_dir)));

#if 0
	float3 L0 = 0;
#else
    const float sol_size = 0.00872663806;
    const float sun_disk_scale = 2.0; // [0.0, 360.0]
	// solar disk and out-scattering
    float sun_angular_diameter_cos_min = cos(sol_size * sun_disk_scale);
    float sun_angular_diameter_cos_max = cos(sol_size * sun_disk_scale * 0.5);
    float sun_disk = smoothstep(sun_angular_diameter_cos_min, sun_angular_diameter_cos_max, cos_theta);
    float3 Lo = (sun_energy * 1900.0 * extinction) * sun_disk * light_color;
	// note: add nightime here: L0 += night_sky * extinction
#endif
	
    float3 color = (Li + Lo) * 0.04;
    color = pow(color, 1.0 / (1.2 + (1.2 * sun_fade)));
    color *= exposure;
	
    return color;
}



float4 mix_gradients(float cloud_type)
{
    const float4 stratus_gradient = float4(0.02f, 0.05f, 0.09f, 0.11f);
    const float4 stratocumulus_gradient = float4(0.02f, 0.2f, 0.48f, 0.625f);
    const float4 cumulus_gradient = float4(0.01f, 0.0625f, 0.78f, 1.0f);
	
    float stratus = 1.0f - clamp(cloud_type * 2.0f, 0.0, 1.0);
    float stratocumulus = 1.0f - abs(cloud_type - 0.5f) * 2.0f;
    float cumulus = clamp(cloud_type - 0.5f, 0.0, 1.0) * 2.0f;
	
    return stratus_gradient * stratus + stratocumulus_gradient * stratocumulus + cumulus_gradient * cumulus;
}



float intersect_sphere(float3 pos, float3 dir, float r)
{
	// define the center of the sphere as the origin of coordinates
    float a = dot(dir, dir);
    float b = 2.0 * dot(dir, pos);
    float c = dot(pos, pos) - (r * r);
    float d = sqrt((b * b) - 4.0 * a * c);
    float p = -b - d;
    float p2 = -b + d;
    return max(p, p2) / (2.0 * a);
}

#define ENABLE_CLOUD_ANIMATION 


static const float3 noise_kernel[6] = { float3(0.38051305f, 0.92453449f, -0.02111345f), float3(-0.50625799f, -0.03590792f, -0.86163418f), float3(-0.32509218f, -0.94557439f, 0.01428793f), float3(0.09026238f, -0.27376545f, 0.95755165f), float3(0.28128598f, 0.42443639f, -0.86065785f), float3(-0.16852403f, 0.14748697f, 0.97460106f) };
// a function to gather density in a cone for use with lighting clouds
float sample_cloud_density_along_cone(float3 ray_origin, float3 ray_direction /*normalized*/, float cone_spread_multplier /*how wide to make the cone*/)
{
	
    float3 sample_point = ray_origin;
	
    float3 weather_data = 0.0;
    float density_along_cone = 0.0;
	
	// lighting ray-march loop
	[unroll]
    for (int i = 0; i < 4; i++)
    {
		// add the current step offset to the sample position
        sample_point += (ray_direction + noise_kernel[i] * float(i)) * cone_spread_multplier;
        weather_data = sample_weather_data(sample_point.xz);
#if 0
		// sample cloud density the cheap way, using only one level of noise
		density_along_cone += sample_cloud_density(sample_point, weather_data, float(i) /*mip_level*/, density_along_cone > 0.3 /*cheap_sample*/);
#else
		// always sample cloud density the expensive way
        density_along_cone += sample_cloud_density(sample_point, weather_data, float(i) /*mip_level*/, false /*cheap_sample*/);
#endif
    }

    return density_along_cone;
}
// long distance light sample combined with the cone samples
float sample_cloud_density_long_distance(float3 ray_origin, float3 ray_direction /*normalized*/, float cone_spread_multplier /*how wide to make the cone*/)
{
	//const float cloud_density_long_distance_scale = 18.0;
    const float long_distance = cloud_density_long_distance_scale * cone_spread_multplier;
	
    float3 sample_point = ray_origin + ray_direction * long_distance;
	
    float height_fraction = get_height_fraction_for_point(length(sample_point));
    float3 weather_data = sample_weather_data(sample_point.xz);
	
    return pow(sample_cloud_density(sample_point, weather_data, 5.0 /*mip_level*/, false /*cheap_sample*/), (1.0 - height_fraction) * 0.8 + 0.5);
}

float3 GetSunTransmittance(float height, float sunZenithCos)
{
    // LUT作成時と同じマッピングでUV計算
    float u = (sunZenithCos + 1.0) * 0.5;
    float v = (height - planetRadius) / (atmosphereRadius - planetRadius);
    v = saturate(v);
    u = saturate(u);
    
    // サンプリング (LINEAR clamp)
    return transmittance_texture.SampleLevel(sampler_states[LINEAR], float2(u, v), 0).rgb;
}

float4 ray_march(float3 ray_origin, float3 ray_step, int steps)
{
    float step_size = length(ray_step);

    // ジッタリング（バンディング対策）
#if 1
    float3 sample_point = ray_origin + ray_step * hash(ray_origin * 10.0);
#else
    float3 sample_point = ray_origin + ray_step;
#endif
    
    float3 sun_direction = normalize(sunDirection.xyz);
    float cos_theta = dot(sun_direction, normalize(ray_step));

    // --- 位相関数（Phase Function）の計算 ---
#if 1
    
    float g = 0.1; // eccentricity
    float henyey_greenstein_phase = henyey_greenstein(cos_theta, g);
#else
    float henyey_greenstein_phase = max(max(henyey_greenstein(cos_theta, 0.6), henyey_greenstein(cos_theta, (0.4 - 1.4 * sun_direction.y))), henyey_greenstein(cos_theta, -0.2));
#endif
    
    // コーンサンプリング用のパラメータ
    const float cone_spread_multplier = ((cloud_altitudes_min_max.y - cloud_altitudes_min_max.x) / 36.0);
    
    float3 color = 0.0;
    float density = 0;
    float transmittence = 1.0; // 視点からの透過率
    float cloud_test = 0;
    int zero_density_sample_count = 0;

    // --- レイマーチング ループ開始 ---
    [loop]
    for (int i = 0; i < steps; i++)
    {
        // 密度サンプリング最適化ロジック（既存のまま）
        if (cloud_test > 0.0)
        {
            float3 weather_data = sample_weather_data(sample_point.xz);
            float sampled_density = sample_cloud_density(sample_point, weather_data, 0.0, false /*cheap_sample*/);

            if (sampled_density == 0.0)
            {
                zero_density_sample_count++;
            }

            if (zero_density_sample_count != 6)
            {
                // 累積密度を加算
                density += sampled_density;

                // 雲がある場合のみライティング計算
                if (sampled_density != 0.0)
                {
                    // 視点からの透過率を減衰させる (Beer's Law)
                    transmittence *= exp(-density_scale * sampled_density * step_size);


                    // 1. 現在地点の情報を取得
                    float current_height = length(sample_point);
                    float3 up_vector = sample_point / current_height; // 地球中心からの方向
                    float sun_zenith_cos = dot(up_vector, sun_direction);

                    // 2. LUTから「大気を通過してきた太陽光の色と強さ」を取得
                    float3 sun_transmittance = GetSunTransmittance(current_height, sun_zenith_cos);
                    float3 incoming_sun_light = sunIntensity * sun_transmittance * CLOUD_LIGHT_SCALE;

                    // サンプル毎に周囲のスカイ照度を参照して間接光を得る ---
                    // irradiance_texture（キューブマップ）から up_vector に対する放射照度を取得
                    float3 sky_irradiance = irradiance_texture.SampleLevel(sampler_states[LINEAR], up_vector, 0).rgb;
                    
                    float3 ambient_light = sky_irradiance;

                    // 3. 太陽方向への雲自身の影 (Self-shadowing)
                    float density_along_light_ray = 0.0;
                    density_along_light_ray += sample_cloud_density_along_cone(sample_point, sun_direction, cone_spread_multplier);
                    density_along_light_ray += sample_cloud_density_long_distance(sample_point, sun_direction, cone_spread_multplier);
                    
                    float optical_thickness = density_scale * density_along_light_ray * cone_spread_multplier;
                    float rain_cloud_absorption = exp(-weather_data.g) * rain_cloud_absorption_scale;
                    
                    // Beer's law (雲による光の減衰)
#if 0
                    float beers_law = exp(-optical_thickness * rain_cloud_absorption);
#else
                    float beers_law = max(exp(-optical_thickness * rain_cloud_absorption), exp(-optical_thickness * 0.25 * rain_cloud_absorption) * 0.35);
#endif
                    // Powdered sugar effect
                    float powdered_sugar = enable_powdered_sugar_efffect ? (1.0 - exp(-optical_thickness * 2.0)) : 1.0;

                    // --- 最終色の合成 ---
                    // Direct Light = (太陽光 * 雲の影 * 位相関数 * シュガー効果)
                    float3 direct_light = incoming_sun_light * beers_law * powdered_sugar * henyey_greenstein_phase;
                    
                    // 積分: (直接光 + 環境光) * (視点からの透過率) * (散乱確率/密度) * ステップサイズ
                    color += (direct_light + ambient_light) * transmittence * sampled_density * step_size;
                }
                
                // 透過率がほぼ0になったら打ち切り (Early exit)
                if (transmittence < 0.01)
                {
                    break;
                }
                
                sample_point += ray_step;
            }
            else
            {
                cloud_test = 0.0;
                zero_density_sample_count = 0;
            }
        }
        else
        {
            // Cheap sample logic (既存のまま)
            float3 weather_data = sample_weather_data(sample_point.xz);
            cloud_test = sample_cloud_density(sample_point, weather_data, 0.0, true /*cheap_sample*/);
            if (cloud_test == 0.0)
            {
                sample_point += ray_step;
            }
        }
    }
    
    float alpha = 1.0 - transmittence;
    return max(0.0, float4(color, alpha));
}

float4 main(VS_OUT pin) : SV_TARGET
{
	// from texture-space to ndc
    float4 ndc = float4(2.0 * pin.texcoord.x - 1.0, 1.0 - 2.0 * pin.texcoord.y, 0.0, 1.0);

	// from ndc to world-space
    float4 pos = mul(ndc, inverse_view_projection);
    pos /= pos.w;

    float3 ray_dir = normalize(pos.xyz - camera_position.xyz);
	
	
#if 0
	const float4x4 dither_patterns =
	{
		{ 0.0f, 0.5f, 0.125f, 0.625f },
		{ 0.75f, 0.22f, 0.875f, 0.375f },
		{ 0.1875f, 0.6875f, 0.0625f, 0.5625 },
		{ 0.9375f, 0.4375f, 0.8125f, 0.3125 }
	};
	ray_dir *= dither_patterns[pin.position.x % 4][pin.position.y % 4];
#endif	
	
	
    float3 color = 0.0;
    if (ray_dir.y > 0.0)
    {
        
		
        float3 eye_pos = float3(0.0, planetRadius, 0.0) + camera_position.xyz;
        float3 ray_origin = eye_pos + ray_dir * intersect_sphere(eye_pos, ray_dir, cloud_altitudes_min_max.x);
        float3 ray_endpoint = eye_pos + ray_dir * intersect_sphere(eye_pos, ray_dir, cloud_altitudes_min_max.y);
        float shell_dist = length(ray_endpoint - ray_origin);
		
        float steps = ray_marching_steps;
        if (auto_ray_marching_steps)
        {
            const float attenuation = 0.5625;
#if 1
			// take more steps towards horizon
            steps = lerp(ray_marching_steps, ray_marching_steps / attenuation, 1.0 - clamp(dot(ray_dir, float3(0.0, 1.0, 0.0)), 0.0, 1.0));
#else
			// take more steps towards horizon
			steps = lerp(ray_marching_steps, ray_marching_steps * attenuation, clamp(dot(ray_dir, float3(0.0, 1.0, 0.0)), 0.0, 1.0));
#endif
        }

		
        float3 ray_step = ray_dir * shell_dist / steps;
        float4 volume = ray_march(ray_origin, ray_step, int(steps));
		
		
		
        float3 background = skybox.Sample(sampler_states[LINEAR], ray_dir).rgb;
		// draw cloud shape
        color = background * (1.0 - volume.a) + volume.xyz;
		
        color = lerp(max(color, 0.0), max(background, 0.0), smoothstep(0.6, 1.0, 1.0 - ray_dir.y));
    }
    else
    {
        color = skybox.Sample(sampler_states[LINEAR], ray_dir).rgb;
    }
	
    return float4(color, 1);
}