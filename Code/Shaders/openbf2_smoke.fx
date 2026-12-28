// OpenBF2 engine shaders: smoke that fills the room it is in, seen through by a march along each ray. docs/smoke-volume.md
//
// A volume texture has, for each quarter of a metre, how far smoke has to go to get there around the walls. Smoke is where that is less than its front has come. The same numbers say
// on the server what a bot sees (Code/BF2/Game/Smoke/SmokeVolume.cpp, thickAt): what is added here, billows and light, makes it neither larger nor thinner on the whole.

// Where the depth buffer can be read (Direct3D 11 and 12) a ray is followed for each pixel of a picture of half the size. Elsewhere the same smoke is drawn in slices across the view,
// which the depth buffer cuts off at the walls: as thick, a little less fine.
#undef OPENBF2_SHORT_SHADERS
#include "shaders/openbf2_scenedepth.fxh"
#include "shaders/openbf2_sunshadows.fxh"

// The camera's right and up at the edge of the picture, forward, and the eye. In w: the two numbers that turn the depth buffer into metres, how far to look; seconds
float4 SmokeCorner[4] : SmokeCorner;
float4 SmokeSize : SmokeSize;           // the size of a pixel: of the picture drawn to, and of the small one that is read
float4 SmokePart : SmokePart;           // what of the picture it can be in: the middle, and half of its size
float4 SmokeBox : SmokeBox;             // the corner of the first cell; metres that one sees into it
float4 SmokeLow : SmokeLow;             // the corners of what has smoke in it now; w: how much of a metre there is to skip for one of way
float4 SmokeHigh : SmokeHigh;           // w: metres that may be skipped at once
float4 SmokeFrom : SmokeFrom;           // where it comes out; w: how much smaller its billows still are
float4 SmokeCells : SmokeCells;         // 1 / metres of the whole box; metres of way to the value 1
float4 SmokeNow : SmokeNow;             // metres of way that it has come, billows apart; 1 / metres of its edge; how thick it is; how many holes
float4 SmokeColour : SmokeColour;       // w: how many lamps
float4 SmokeSun : SmokeSun;             // what smoke gets in the sun; w: metres of a step beside the eye, less for a finer picture
float4 SmokeShade : SmokeShade;         // and in the shade; w: how dark its shadow on the ground is
float4 SmokeSunWay : SmokeSunWay;       // the way to the sun; w: 1 while its maps of shadows are drawn
#define SMOKE_HOLES 12
float4 SmokeHoleA[SMOKE_HOLES] : SmokeHoleA;    // w: metres
float4 SmokeHoleB[SMOKE_HOLES] : SmokeHoleB;    // w: 1 open, 0 closed again; and 2 for each eighth of the glow of a tracer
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
SMOKE_MAP(LightCells, sampler3D, SmokeLight, LINEAR, CLAMP)     // b: what gets there of the sun through the smoke, g: of the sky
SMOKE_MAP(Billows, sampler3D, SmokeBillows, LINEAR, WRAP)       // b: heaps, every value equally often; g, r: how much higher they are a little towards the sun, and upwards

struct ScreenVertex
{
	float4 clip : POSITION;
	float2 at : TEXCOORD0;
	float3 way : TEXCOORD1;     // one metre deep
	float  deep : TEXCOORD2;    // of a slice
};

ScreenVertex WholeScreen(float3 corner : POSITION)
{
	ScreenVertex output;
	float2 place = SmokePart.xy + corner.xy * SmokePart.zw;
	output.clip = float4(place, 0.0, 1.0);
	output.at = place * float2(0.5, -0.5) + 0.5 + 0.5 * SmokeSize.xy;
	output.way = SmokeCorner[0].xyz * place.x + SmokeCorner[1].xyz * place.y + SmokeCorner[2].xyz;
	output.deep = 1.0;
	return output;
}

float DepthAt(float2 at)
{
	float depth = ProjectedDepth(tex2Dlod(DepthPicture, float4(at, 0.0, 0.0)).r, float2(SmokeCorner[0].w, SmokeCorner[1].w));
	return min(SmokeCorner[1].w / min(depth - SmokeCorner[0].w, -1.0e-6), SmokeCorner[2].w);
}

// Metres that billows push the front to and fro, as much one way as the other; and how much more smoke there is a little towards the sun, and upwards.
#define SMOKE_MARGIN 1.5
float3 Billow(float3 world)
{
	float3 place = SmokeFrom.xyz + (world - SmokeFrom.xyz) * SmokeFrom.w;
	float  seconds = SmokeCorner[3].w;
	float3 large = tex3Dlod(Billows, float4((place - float3(0.04, 0.16, -0.05) * seconds) / 11.0, 0.0)).bgr - 0.5;
	float3 little = tex3Dlod(Billows, float4((place - float3(-0.10, 0.34, 0.07) * seconds) / 6.0, 0.0)).bgr - 0.5;
	return large * float3(1.6, 3.2, 3.2) + little * float3(1.4, 2.8, 2.8);
}

// What the holes leave of it there, and what glows in them.
float LeftByHoles(float3 world, float billow, out float glow)
{
	float left = 1.0;
	glow = 0.0;
	[loop] for (int i = 0; i < int(SmokeNow.w); ++i)
	{
		float3 along = SmokeHoleB[i].xyz - SmokeHoleA[i].xyz, from = world - SmokeHoleA[i].xyz;
		float  part = saturate(dot(from, along) / max(dot(along, along), 1.0e-4));
		float  away = length(from - along * part);
		float  bright = floor(0.5 * SmokeHoleB[i].w), open = SmokeHoleB[i].w - 2.0 * bright;
		left *= 1.0 - open * (1.0 - smoothstep(0.6 * SmokeHoleA[i].w, SmokeHoleA[i].w, away + 0.25 * billow));
		glow += 0.125 * bright * saturate(1.0 - 1.4 * away) * saturate(1.0 - 1.4 * away);
	}
	return left;
}

// Where a ray is in a box: metres of `way`, which need not be one metre long.
float2 InBox(float3 from, float3 way, float3 low, float3 high)
{
	float3 slope = 1.0 / (abs(way) < 1.0e-5 ? 1.0e-5 : way);
	float3 a = (low - from) * slope, b = (high - from) * slope;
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

// What of the sun is thrown along a ray. Smoke throws light forward: the edges shine where the sun is behind them.
float3 SunAlong(float3 way, float slant)
{
	float towards = dot(way, SmokeSunWay.xyz) / slant;
	return max(SmokeSun.rgb - SmokeShade.rgb, 0.0) * min(0.85 + 0.22 * 0.7975 / pow(max(1.2025 - 0.9 * towards, 0.01), 1.5), 1.15);
}

// How thick it is there. `over`: metres of way beyond its front.
float ThickAt(float3 world, float over, float gets, float billow, out float glow)
{
	glow = 0.0;
	// As it thins out it tears: half of it gone is half of the heaps gone, more than all of them half as thick.
	float now = SmokeNow.z < 0.999 ? lerp(SmokeNow.z, saturate(0.6667 * billow + 3.0 * SmokeNow.z - 1.0), 0.6) : SmokeNow.z;
	float thick = smoothstep(0.0, 1.0, (billow - over) * SmokeNow.y) * smoothstep(0.35, 0.65, gets) * now * (1.0 + 0.13 * billow);
	[branch] if (thick > 0.004 && SmokeNow.w > 0.5) thick *= LeftByHoles(world, billow, glow);
	return thick;
}

// The light of smoke at a place.
float3 LightAt(float3 world, float3 cell, float sky, float3 billow, float thick, float3 sun, float loss)
{
	float2 gets = tex3Dlod(LightCells, float4(cell, 0.0)).bg;
	// Every heap has its own bright and dark side. The rest is light that is thrown more than once.
	float  direct = 0.82 * gets.x * saturate(0.78 - 1.1 * billow.y) + 0.18 * sqrt(sqrt(gets.x));
	if (SmokeSunWay.w > 0.5) direct *= SunOn(world);
	float  open = (0.5 + 0.5 * gets.y) * clamp(0.90 - 0.45 * billow.z, 0.55, 1.0);
	float  ground = (1.0 - gets.y) * exp(-0.5 * max(world.y - SmokeFrom.y, 0.0));
	// In a room it is as bright as what light comes in by the door is thrown about: never black.
	float3 all = SmokeShade.rgb * open * lerp(0.5, 1.0, sqrt(sky)) + sun * direct + SmokeSun.rgb * float3(0.15, 0.13, 0.09) * ground * sky;
	[loop] for (int k = 0; k < int(SmokeColour.w); ++k)
	{
		float3 to = SmokeLamp[k].xyz - world;
		float  away = length(to), beside = saturate(1.0 - away * SmokeLamp[k].w);
		all += SmokeLampLight[k].rgb * beside * beside * exp(-away * loss * 0.30 * saturate(thick));
	}
	return all;
}

float Shift(float2 at)
{
	return frac(52.9829189 * frac(dot(floor(at / SmokeSize.xy), float2(0.06711056, 0.00583715))));
}

#define SMOKE_STEPS 64

// rgb: the light of the smoke; a: what of the picture behind it is left
float4 MarchPixel(ScreenVertex input) : COLOR0
{
	float  reach = DepthAt(input.at);
	float3 eye = SmokeCorner[3].xyz;
	float  loss = 3.0 / SmokeBox.w;                             // per metre: a twentieth is left after that many metres
	float  shift = Shift(input.at);
	float  slant = length(input.way);
	float2 span = InBox(eye, input.way, SmokeLow.xyz, SmokeHigh.xyz);
	span = float2(max(span.x, 0.05), min(span.y, reach));

	float3 light = 0.0;
	float  left = 1.0, haze = 0.0;
	[branch] if (span.y > span.x)
	{
		float3 sun = SunAlong(input.way, slant);
		float  at = span.x + shift * SmokeSun.w / slant;
		[loop] for (int i = 0; i < SMOKE_STEPS; ++i)
		{
			if (at >= span.y || left < 0.012)
				break;
			float3 world = eye + input.way * at, cell = (world - SmokeBox.xyz) * SmokeCells.xyz;
			float4 texel = tex3Dlod(WayCells, float4(cell, 0.0));
			float  metres = clamp(0.013 * at * slant, SmokeSun.w, 0.6);
			float  over = texel.b * SmokeCells.w - SmokeNow.x;
			[branch] if (over > SMOKE_MARGIN)
			{
				// Nothing here, and nothing nearer than that.
				at += clamp((over - SMOKE_MARGIN) * SmokeLow.w, metres, SmokeHigh.w) / slant;
				continue;
			}
			float3 billow = Billow(world);
			float  glow, thick = ThickAt(world, over, texel.g, billow.x, glow);
			[branch] if (thick > 0.004)
			{
				float taken = 1.0 - exp(-thick * loss * metres);
				light += left * taken * (LightAt(world, cell, texel.r, billow, thick, sun, loss) + min(glow, 1.0) * float3(1.2, 0.55, 0.18));
				haze += left * taken * at * slant;
				left *= 1.0 - taken;
			}
			at += metres / slant;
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
		float3 ground = eye + input.way * (reach - 0.03), cell = (ground - SmokeBox.xyz) * SmokeCells.xyz, off = abs(cell - 0.5);
		float  gets = tex3Dlod(LightCells, float4(cell, 0.0)).b;
		float  dark = (1.0 - gets * gets) * (1.0 - smoothstep(0.42, 0.5, max(off.x, max(off.y, off.z))));
		[branch] if (dark > 0.01)
		{
			if (SmokeSunWay.w > 0.5) dark *= SunOn(ground);
			left *= 1.0 - SmokeShade.w * dark;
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
	for (int i = 0; i < 4; ++i)
	{
		float2 side = float2(i == 1 || i == 3, i >= 2), at = (first + side + 0.5) * SmokeSize.zw, share = lerp(1.0 - part, part, side);
		float  weight = share.x * share.y * (saturate(1.0 - abs(DepthAt(at) - mine) / (0.08 * mine + 0.15)) + 0.0005);
		sum += tex2Dlod(SmallPicture, float4(at, 0.0, 0.0)) * weight;
		weights += weight;
	}
	return sum / max(weights, 1.0e-6);
}

float4 SmokeSlices : SmokeSlices;       // metres from one slice to the next; what turns metres into the depth buffer

// `corner.z`: metres before the eye.
ScreenVertex Slice(float3 corner : POSITION)
{
	ScreenVertex output;
	float2 place = SmokePart.xy + corner.xy * SmokePart.zw;
	output.clip = float4(place * corner.z, SmokeSlices.y * corner.z + SmokeSlices.z, corner.z);
	output.at = float2(place * float2(0.5, -0.5) + 0.5);
	output.way = SmokeCorner[0].xyz * place.x + SmokeCorner[1].xyz * place.y + SmokeCorner[2].xyz;
	output.deep = corner.z;
	return output;
}

float4 SlicePixel(ScreenVertex input) : COLOR0
{
	float  slant = length(input.way), at = max(input.deep + (Shift(input.at) - 0.5) * SmokeSlices.x, 0.05), loss = 3.0 / SmokeBox.w;
	float3 world = SmokeCorner[3].xyz + input.way * at, cell = (world - SmokeBox.xyz) * SmokeCells.xyz;
	float4 texel = tex3Dlod(WayCells, float4(cell, 0.0));
	float  over = texel.b * SmokeCells.w - SmokeNow.x;
	float3 off = abs(cell - 0.5);
	clip(min(SMOKE_MARGIN - over, 0.4999 - max(off.x, max(off.y, off.z))));
	float3 billow = Billow(world);
	float  glow, thick = ThickAt(world, over, texel.g, billow.x, glow), taken = 1.0 - exp(-thick * loss * SmokeSlices.x * slant);
	clip(taken - 0.002);
	float3 light = LightAt(world, cell, texel.r, billow, thick, SunAlong(input.way, slant), loss) * SmokeColour.rgb + min(glow, 1.0) * float3(1.2, 0.55, 0.18);
	return float4(lerp(FogColor.rgb, light, AirClarity(at * slant)) * taken, 1.0 - taken);
}

technique SmokeSlice
{
	pass p0
	{
		CullMode = NONE;
		ZEnable = TRUE;
		ZFunc = LESSEQUAL;
		ZWriteEnable = FALSE;
		AlphaTestEnable = FALSE;
		StencilEnable = FALSE;
		FogEnable = FALSE;
		AlphaBlendEnable = TRUE;
		SrcBlend = ONE;
		DestBlend = SRCALPHA;
		SeparateAlphaBlendEnable = FALSE;
		ColorWriteEnable = RED | GREEN | BLUE;
		VertexShader = compile vs_3_0 Slice();
		PixelShader = compile ps_3_0 SlicePixel();
	}
}

technique SmokeMarch
{
	pass p0
	{
		CullMode = NONE;
		ZEnable = FALSE;
		ZWriteEnable = FALSE;
		AlphaTestEnable = FALSE;
		StencilEnable = FALSE;
		FogEnable = FALSE;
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
		StencilEnable = FALSE;
		FogEnable = FALSE;
		AlphaBlendEnable = TRUE;
		SrcBlend = ONE;
		DestBlend = SRCALPHA;
		SeparateAlphaBlendEnable = FALSE;
		ColorWriteEnable = RED | GREEN | BLUE;
		VertexShader = compile vs_3_0 WholeScreen();
		PixelShader = compile ps_3_0 ApplyPixel();
	}
}
