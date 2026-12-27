// OpenBF2 engine shaders: sunlight in the haze. docs/sun-rays.md
//
// The air between the camera and what it sees takes the light of the sun, except where something stands in its
// way; the maps of the sun's shadows (openbf2_sunshadows.fxh) say where. How much haze there is, and where along
// the way it lies, is the fog of the level: nothing here makes it thicker or thinner.

#include "shaders/openbf2_scenedepth.fxh"
#include "shaders/openbf2_sunshadows.fxh"

// The engine finds the parameters of an effect that has no permutation file by their semantics.
// The camera's right and up at the edge of the picture, forward, and the eye. In w: the two numbers that turn the
// depth buffer into metres (metres = [1] / (depth - [0]), both below zero), how far to look, and dust the fog knows nothing of
float4 RayCorner[4] : RayCorner;
float4 RaySun : RaySun;         // the way to the sun; w: how strong its light is
float4 RayLight : RayLight;     // the colour of the light in the haze; w: how much darker haze is in a shadow
float4 RaySize : RaySize;       // the size of a pixel: of the picture drawn to, and of the small one that is read
float4 RayStep : RayStep;       // xy: from one point of the smoothing to the next

texture SceneDepth : SceneDepth;
sampler DepthPicture = sampler_state
{
	Texture = (SceneDepth);
	MinFilter = POINT;
	MagFilter = POINT;
	MipFilter = NONE;
	AddressU = CLAMP;
	AddressV = CLAMP;
};

texture RayPicture : RayPicture;
sampler SmallPicture = sampler_state
{
	Texture = (RayPicture);
	MinFilter = POINT;
	MagFilter = POINT;
	MipFilter = NONE;
	AddressU = CLAMP;
	AddressV = CLAMP;
};

struct ScreenVertex
{
	float4 clip : POSITION;
	float2 at : TEXCOORD0;
	float3 way : TEXCOORD1;     // one metre deep
};

ScreenVertex WholeScreen(float3 corner : POSITION)
{
	ScreenVertex output;
	float2 place = corner.xy * WHOLE_SCREEN;
	output.clip = float4(place, 0.0, 1.0);
	output.at = place * float2(0.5, -0.5) + 0.5 + 0.5 * RaySize.xy;
	output.way = RayCorner[0].xyz * place.x + RayCorner[1].xyz * place.y + RayCorner[2].xyz;
	return output;
}

// Metres in front of the camera, no more than are looked at.
float DepthAt(float2 at)
{
	float depth = ProjectedDepth(tex2Dlod(DepthPicture, float4(at, 0.0, 0.0)).r, float2(RayCorner[0].w, RayCorner[1].w));
	return min(RayCorner[1].w / min(depth - RayCorner[0].w, -1.0e-6), RayCorner[2].w);
}

// How much of the view the haze up to this distance takes.
float HazeTo(float distance)
{
	return 1.0 - AirClarity(distance) * exp(-distance * RayCorner[3].w);
}

float SunOn(float3 world)
{
	float3 sun = SunSpace(world);
	float depth = saturate(sun.z * SunData[3].x + SunData[3].y);
	float2 farUv = sun.xy * SunData[5].xy + SunData[5].zw;
	float2 levelUv = sun.xy * SunData[6].xy + SunData[6].zw;
	float result = 1.0;
	if (SunReach(farUv) < SUN_FAR_EDGE)
		result = SunTap(SunFarMap, farUv, depth);
	else if (SunReach(levelUv) < 1.0)
		result = SunTap(SunLevelMap, levelUv, depth);
	return result;
}

#define RAY_STEPS 18

// x: haze in the sun, y: haze in a shadow, z: metres
float4 MarchPixel(ScreenVertex input) : COLOR0
{
	float reach = DepthAt(input.at);
	// Each pixel begins at another point of the first step; the smoothing makes one picture of it.
	float2 pixel = floor(input.at / RaySize.xy);
	float shift = frac(52.9829189 * frac(dot(pixel, float2(0.06711056, 0.00583715))));
	float inSun = 0.0, inShadow = 0.0;
	float start = 0.0, before = 0.0;
	for (int i = 1; i <= RAY_STEPS; ++i)
	{
		float part = float(i) / RAY_STEPS;
		float end = reach * part * sqrt(part);      // closer together near the camera
		float haze = HazeTo(end);
		float share = max(haze - before, 0.0);
		float sun = SunOn(RayCorner[3].xyz + input.way * lerp(start, end, shift));
		inSun += share * sun;
		inShadow += share * (1.0 - sun);
		before = haze;
		start = end;
	}
	return float4(inSun, inShadow, reach, 1.0);
}

// Seven points of the small picture in a row, those at another depth left out.
float4 SmoothPixel(ScreenVertex input) : COLOR0
{
	float4 middle = tex2Dlod(SmallPicture, float4(input.at, 0.0, 0.0));
	float2 sum = middle.xy;
	float weights = 1.0;
	float close = 1.0 / (0.04 * middle.z + 0.3);
	for (int i = 1; i <= 3; ++i)
	{
		float share = exp(-0.18 * i * i);
		for (int side = -1; side <= 1; side += 2)
		{
			float4 other = tex2Dlod(SmallPicture, float4(input.at + RayStep.xy * i * side, 0.0, 0.0));
			float weight = share * saturate(1.0 - abs(other.z - middle.z) * close);
			sum += other.xy * weight;
			weights += weight;
		}
	}
	return float4(sum / weights, middle.z, 1.0);
}

// Water drops and dust throw light forward: 1 towards the sun, 0 away from it. The narrow part is that of Henyey and Greenstein for 0.6; the wide
// one stands for the light that is thrown more than once.
float Towards(float cosine)
{
	float narrow = 0.064 / pow(1.36 - 1.2 * cosine, 1.5);
	float wide = 0.5 + 0.5 * cosine;
	return saturate(0.65 * narrow + 0.35 * wide * wide);
}

float4 ApplyPixel(ScreenVertex input) : COLOR0
{
	float reach = DepthAt(input.at);
	// The four nearest points of the small picture, those at this depth before the others.
	float2 place = input.at / RaySize.zw - 0.5;
	float2 cell = floor(place);
	float2 part = place - cell;
	float close = 1.0 / (0.05 * reach + 0.3);
	float2 sum = 0.0;
	float weights = 0.0;
	for (int y = 0; y < 2; ++y)
	{
		for (int x = 0; x < 2; ++x)
		{
			float4 small = tex2Dlod(SmallPicture, float4((cell + float2(x, y) + 0.5) * RaySize.zw, 0.0, 0.0));
			float2 near2 = lerp(1.0 - part, part, float2(x, y));
			float weight = near2.x * near2.y * (saturate(1.0 - abs(small.z - reach) * close) + 0.002) + 1.0e-5;
			sum += small.xy * weight;
			weights += weight;
		}
	}
	float2 haze = sum / weights;
	float3 way = normalize(input.way);
	float towards = Towards(dot(way, RaySun.xyz));
	// The fog of the level has the colour of lit air already. So the light is laid over it, not added: more of it towards the sun, where it is
	// also brighter, and less than the fog where the sun does not get.
	float lit = saturate(haze.x * (0.06 + 0.75 * towards) * RaySun.w);
	float dim = haze.y * (0.4 + 0.6 * towards) * RayLight.w;
	// The haze thins out upwards. By the direction alone, so that a hill deep in the fog stays one with the sky behind it.
	float share = lerp(1.0, 0.2, saturate(way.y * 1.5));
	float4 light = float4(RayLight.rgb * (1.0 + 1.2 * towards) * lit, saturate(lit + dim)) * share;
	clip(dot(light, 1.0) - 0.004);              // nothing is mixed into the picture where nothing changes
	return light;
}

#define SCREEN_STATES \
	ZEnable = FALSE; \
	ZWriteEnable = FALSE; \
	AlphaTestEnable = FALSE; \
	StencilEnable = FALSE; \
	FogEnable = FALSE; \
	ScissorTestEnable = FALSE; \
	CullMode = NONE;

technique SunRaysMarch
{
	pass March
	{
		SCREEN_STATES
		AlphaBlendEnable = FALSE;
		VertexShader = compile vs_3_0 WholeScreen();
		PixelShader = compile ps_3_0 MarchPixel();
	}
}

technique SunRaysSmooth
{
	pass Smooth
	{
		SCREEN_STATES
		AlphaBlendEnable = FALSE;
		VertexShader = compile vs_3_0 WholeScreen();
		PixelShader = compile ps_3_0 SmoothPixel();
	}
}

technique SunRaysApply
{
	pass Apply
	{
		SCREEN_STATES
		AlphaBlendEnable = TRUE;
		SrcBlend = ONE;
		DestBlend = INVSRCALPHA;
		VertexShader = compile vs_3_0 WholeScreen();
		PixelShader = compile ps_3_0 ApplyPixel();
	}
}
