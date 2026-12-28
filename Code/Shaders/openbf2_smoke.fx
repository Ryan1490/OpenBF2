// OpenBF2 engine shaders: smoke that fills the room it is in, seen through by a march along each ray. docs/smoke-volume.md
//
// A volume texture has, for each quarter of a metre, how far smoke has to go to get there around the walls. Smoke is where that is less than its front has come. The same numbers say
// on the server what a bot sees (Code/BF2/Game/Smoke/SmokeVolume.cpp, thickAt): what is added here, billows and light, makes it neither larger nor thinner on the whole.

// Direct3D 12 alone uses this file: elsewhere sprites stand for the smoke. So it need not be short, nor be read by the old compiler (Code/Tests/engine_shaders.py, WINDOWS_ONLY).
#undef OPENBF2_SHORT_SHADERS
#include "shaders/openbf2_scenedepth.fxh"
#include "shaders/openbf2_sunshadows.fxh"

// The camera's right and up at the edge of the picture, forward, and the eye. In w: the two numbers that turn the depth buffer into metres, how far to look; seconds
float4 SmokeCorner[4] : SmokeCorner;
float4 SmokeSize : SmokeSize;           // the size of a pixel: of the picture drawn to, and of the small one that is read
float4 SmokeBox : SmokeBox;             // the corner of the first cell; metres that one sees into it
float4 SmokeCells : SmokeCells;         // 1 / metres of the whole box; metres of way to the value 1
float4 SmokeNow : SmokeNow;             // metres of way that it has come; 1 / metres of its edge; how thick it is; how many holes
float4 SmokeColour : SmokeColour;       // w: how many lamps
float4 SmokeSun : SmokeSun;             // what smoke gets in the sun
float4 SmokeShade : SmokeShade;         // and in the shade; w: how dark its shadow on the ground is
float4 SmokeSunWay : SmokeSunWay;       // the way to the sun; w: 1 while its maps of shadows are drawn
#define SMOKE_HOLES 12
float4 SmokeHoleA[SMOKE_HOLES] : SmokeHoleA;    // w: metres
float4 SmokeHoleB[SMOKE_HOLES] : SmokeHoleB;    // w: 1 open, 0 closed again
#define SMOKE_LAMPS 8
float4 SmokeLamp[SMOKE_LAMPS] : SmokeLamp;      // w: 1 / metres that it reaches
float4 SmokeLampLight[SMOKE_LAMPS] : SmokeLampLight;

#define SMOKE_MAP(NAME, KIND, SOURCE, FILTER, ADDRESS) \
	texture SOURCE : SOURCE; \
	KIND NAME = sampler_state \
	{ \
		Texture = (SOURCE); \
		MinFilter = FILTER; \
		MagFilter = FILTER; \
		MipFilter = NONE; \
		AddressU = ADDRESS; \
		AddressV = ADDRESS; \
		AddressW = ADDRESS; \
	};

SMOKE_MAP(DepthPicture, sampler, SceneDepth, POINT, CLAMP)
SMOKE_MAP(SmallPicture, sampler, SmokePicture, POINT, CLAMP)
SMOKE_MAP(WayCells, sampler3D, SmokeWays, LINEAR, CLAMP)        // b: way, g: 1 where it gets to, r: sky
SMOKE_MAP(Billows, sampler3D, SmokeBillows, LINEAR, WRAP)       // every value equally often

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
	output.at = place * float2(0.5, -0.5) + 0.5 + 0.5 * SmokeSize.xy;
	output.way = SmokeCorner[0].xyz * place.x + SmokeCorner[1].xyz * place.y + SmokeCorner[2].xyz;
	return output;
}

float DepthAt(float2 at)
{
	float depth = ProjectedDepth(tex2Dlod(DepthPicture, float4(at, 0.0, 0.0)).r, float2(SmokeCorner[0].w, SmokeCorner[1].w));
	return min(SmokeCorner[1].w / min(depth - SmokeCorner[0].w, -1.0e-6), SmokeCorner[2].w);
}

// Metres that the billows push the front to and fro, as much one way as the other.
float Billow(float3 world)
{
	float3 drift = float3(0.05, 0.11, -0.04) * SmokeCorner[3].w;
	float large = tex3Dlod(Billows, float4((world - drift * 2.0) / 5.5, 0.0)).r - 0.5;
	float small = tex3Dlod(Billows, float4((world + drift * float3(1.3, -2.0, 1.1)) / 1.9, 0.0)).r - 0.5;
	return 1.5 * large + 0.6 * small;
}

// How thick it is there, 0 to 1 or a little more, and how much of the sky that place has.
float Thick(float3 world, float billow, out float sky)
{
	float3 cell = (world - SmokeBox.xyz) * SmokeCells.xyz;
	float4 texel = tex3Dlod(WayCells, float4(cell, 0.0));
	sky = texel.r;
	float3 off = abs(cell - 0.5);
	float inside = smoothstep(0.35, 0.65, texel.g) * step(max(off.x, max(off.y, off.z)), 0.4999);
	float thick = smoothstep(0.0, 1.0, (SmokeNow.x - texel.b * SmokeCells.w + billow) * SmokeNow.y) * inside * SmokeNow.z;
	[loop] for (int i = 0; i < int(SmokeNow.w); ++i)
	{
		float3 along = SmokeHoleB[i].xyz - SmokeHoleA[i].xyz, from = world - SmokeHoleA[i].xyz;
		float  part = saturate(dot(from, along) / max(dot(along, along), 1.0e-4));
		float  away = length(from - along * part);
		thick *= 1.0 - SmokeHoleB[i].w * (1.0 - smoothstep(0.6 * SmokeHoleA[i].w, SmokeHoleA[i].w, away + 0.25 * billow));
	}
	return thick;
}

// Where a ray is in the box: metres of `way`, which need not be one metre long.
float2 InBox(float3 from, float3 way)
{
	float3 slope = 1.0 / (abs(way) < 1.0e-5 ? 1.0e-5 : way);
	float3 a = (SmokeBox.xyz - from) * slope, b = (SmokeBox.xyz + 1.0 / SmokeCells.xyz - from) * slope;
	float3 near = min(a, b), far = max(a, b);
	return float2(max(near.x, max(near.y, near.z)), min(far.x, min(far.y, far.z)));
}

float SunOn(float3 world)
{
	float3 sun = SunSpace(world);
	float depth = saturate(sun.z * SunData[3].x + SunData[3].y);
	float2 nearUv = sun.xy * SunData[4].xy + SunData[4].zw, farUv = sun.xy * SunData[5].xy + SunData[5].zw, levelUv = sun.xy * SunData[6].xy + SunData[6].zw;
	float result = 1.0;
	if (SunReach(nearUv) < SUN_NEAR_EDGE)
		result = SunTap(SunNearMap, nearUv, depth);
	else if (SunReach(farUv) < SUN_FAR_EDGE)
		result = SunTap(SunFarMap, farUv, depth);
	else if (SunReach(levelUv) < 1.0)
		result = SunTap(SunLevelMap, levelUv, depth);
	return result;
}

#define SMOKE_STEPS 48

// rgb: the light of the smoke; a: what of the picture behind it is left
float4 MarchPixel(ScreenVertex input) : COLOR0
{
	float  reach = DepthAt(input.at);
	float3 eye = SmokeCorner[3].xyz;
	float  loss = 3.0 / SmokeBox.w;                             // per metre: a twentieth is left after that many metres
	float2 pixel = floor(input.at / SmokeSize.xy);
	float  shift = frac(52.9829189 * frac(dot(pixel, float2(0.06711056, 0.00583715))));
	float  slant = length(input.way);
	float2 span = InBox(eye, input.way);
	span = float2(max(span.x, 0.05), min(span.y, reach));

	float3 light = 0.0;
	float  left = 1.0, haze = 0.0;
	[branch] if (span.y > span.x)
	{
		float  size = max((span.y - span.x) / SMOKE_STEPS, 0.10);
		float  metres = size * slant;
		float3 sunWay = SmokeSunWay.xyz;
		float  towards = dot(input.way, sunWay) / slant;
		// Smoke throws light forward: the edges shine where the sun is behind them.
		float  thrown = 0.72 + 1.5 * 0.064 / pow(max(1.36 - 1.2 * towards, 0.01), 1.5) * 3.0;
		float  sky, other;
		[loop] for (int i = 0; i < SMOKE_STEPS; ++i)
		{
			float at = span.x + (i + shift) * size;
			if (at >= span.y || left < 0.012)
				break;
			float3 world = eye + input.way * at;
			float  billow = Billow(world), thick = Thick(world, billow, sky);
			if (thick < 0.004)
				continue;
			float taken = 1.0 - exp(-thick * loss * metres);
			// What of the sun comes through the smoke itself, and past everything else.
			float before = 0.45 * Thick(world + sunWay * 0.30, billow, other) + 0.8 * Thick(world + sunWay * 0.95, billow, other)
			             + 1.3 * Thick(world + sunWay * 2.0, 0.0, other) + 2.2 * Thick(world + sunWay * 3.8, 0.0, other);
			float direct = exp(-before * loss * 0.55);
			direct = 0.85 * direct + 0.15 * exp(-before * loss * 0.12);        // light that is thrown more than once
			if (SmokeSunWay.w > 0.5) direct *= SunOn(world);
			// And of the sky, from above.
			float above = 0.7 * Thick(world + float3(0.0, 0.8, 0.0), billow, other) + 1.6 * Thick(world + float3(0.0, 2.3, 0.0), 0.0, other);
			float open = lerp(0.30, 1.0, exp(-above * loss * 0.35)) * lerp(0.22, 1.0, sky);
			float3 gets = SmokeShade.rgb * open + max(SmokeSun.rgb - SmokeShade.rgb, 0.0) * direct * thrown;
			[loop] for (int k = 0; k < int(SmokeColour.w); ++k)
			{
				float3 to = SmokeLamp[k].xyz - world;
				float  far = length(to), near = saturate(1.0 - far * SmokeLamp[k].w);
				gets += SmokeLampLight[k].rgb * near * near * exp(-far * loss * 0.30 * saturate(thick));
			}
			light += left * taken * gets;
			haze += left * taken * at * slant;
			left *= 1.0 - taken;
		}
	}
	// The distance has its own haze before it.
	float gone = 1.0 - left;
	float clarity = gone > 0.001 ? AirClarity(haze / gone) : 1.0;
	light = lerp(FogColor.rgb * gone, light * SmokeColour.rgb, clarity);
	left = left < 0.02 ? 0.0 : left;

	// Its shadow on what is behind it.
	[branch] if (SmokeShade.w > 0.0 && left > 0.0 && reach < SmokeCorner[2].w * 0.99)
	{
		float3 ground = eye + input.way * (reach - 0.03);
		float2 through = InBox(ground, SmokeSunWay.xyz);
		through.x = max(through.x, 0.15);
		[branch] if (through.y > through.x)
		{
			float part = (through.y - through.x) / 10.0, sum = 0.0, unused;
			[loop] for (int s = 0; s < 10; ++s)
				sum += Thick(ground + SmokeSunWay.xyz * (through.x + (s + shift) * part), 0.0, unused);
			float dark = 1.0 - exp(-sum * part * loss * 0.5);
			[branch] if (dark > 0.01)
			{
				if (SmokeSunWay.w > 0.5) dark *= SunOn(ground);
				left *= 1.0 - SmokeShade.w * dark;
			}
		}
	}
	return float4(light, left);
}

// Of the four small points about a pixel, those that lie as deep as it does.
float4 ApplyPixel(ScreenVertex input) : COLOR0
{
	float  mine = DepthAt(input.at);
	float2 place = input.at / SmokeSize.zw - 0.5, first = floor(place), part = place - first;
	float4 sum = 0.0;
	float  weights = 0.0;
	for (int y = -1; y <= 2; ++y)
		for (int x = -1; x <= 2; ++x)
		{
			float2 at = (first + float2(x, y) + 0.5) * SmokeSize.zw;
			float2 off = abs(float2(x, y) - part);
			float  close = saturate(1.0 - abs(DepthAt(at) - mine) / (0.08 * mine + 0.15));
			float  weight = saturate(1.0 - off.x * 0.5) * saturate(1.0 - off.y * 0.5) * (close + 0.0005);
			sum += tex2Dlod(SmallPicture, float4(at, 0.0, 0.0)) * weight;
			weights += weight;
		}
	return sum / weights;
}

technique SmokeMarch
{
	pass p0
	{
		CullMode = NONE;
		ZEnable = FALSE;
		ZWriteEnable = FALSE;
		AlphaTestEnable = FALSE;
		AlphaBlendEnable = TRUE;
		SrcBlend = ONE;
		DestBlend = SRCALPHA;
		SeparateAlphaBlendEnable = TRUE;
		SrcBlendAlpha = ZERO;
		DestBlendAlpha = SRCALPHA;
		VertexShader = compile vs_3_0 WholeScreen();
		PixelShader = compile ps_3_0 MarchPixel();
	}
}

technique SmokeApply
{
	pass p0
	{
		CullMode = NONE;
		ZEnable = FALSE;
		ZWriteEnable = FALSE;
		AlphaTestEnable = FALSE;
		AlphaBlendEnable = TRUE;
		SrcBlend = ONE;
		DestBlend = SRCALPHA;
		SeparateAlphaBlendEnable = FALSE;
		ColorWriteEnable = RED | GREEN | BLUE;
		VertexShader = compile vs_3_0 WholeScreen();
		PixelShader = compile ps_3_0 ApplyPixel();
	}
}
