// OpenBF2 engine shaders: smoke that fills the room it is in. docs/smoke-volume.md
//
// A volume texture has, for each quarter of a metre, how far smoke has to go to get there around the walls. Smoke is where that is less than its front has come. The same numbers say
// on the server what a bot sees (Code/BF2/Game/Smoke/SmokeVolume.cpp, thickAt). From them SmokeFill and SmokeLit make a block of cells of the smoke's own, some thirty times a second: how much
// there is in each, and what light gets there. What it looks like is in openbf2_smokelook.fxh.
//
// Where the depth buffer can be read (Direct3D 11 and 12) a ray is followed through that block for each pixel of a small picture. Elsewhere the same rays are cut into layers, each in a tile
// of its own of one picture, which are then drawn where they are: the depth buffer cuts them off at the walls. As thick, a little less fine.
#undef OPENBF2_SHORT_SHADERS
#include "shaders/openbf2_scenedepth.fxh"
#include "shaders/openbf2_sunshadows.fxh"

// The camera's right and up at the edge of the picture, forward, and the eye. In w: the two numbers that turn the depth buffer into metres, how far to look
float4 SmokeCorner[4] : SmokeCorner;
float4 SmokeSize : SmokeSize;           // the size of a pixel: of the picture drawn to, and of the small one that is read
float4 SmokePart : SmokePart;           // what of the picture it can be in: the middle, and half of its size
float4 SmokeBox : SmokeBox;             // the corner of the first cell of the volume
float4 SmokeCells : SmokeCells;         // 1 / metres of the whole volume; metres of way to the value 1
float4 SmokeNow : SmokeNow;             // metres of way that it has come; 1 / metres of its edge; what whole smoke takes away per metre; 1, on its way to 0 while it thins out
float4 SmokeAll : SmokeAll;             // the corner of the block, in the world
float4 SmokeAllSize : SmokeAllSize;     // metres of it
float4 SmokeLow : SmokeLow;             // the corners of what has smoke in it now
float4 SmokeHigh : SmokeHigh;
float4 SmokeFrom : SmokeFrom;           // where it comes out; w: seconds
float4 SmokeWind : SmokeWind;           // along x and z, metres a second; how thick it is where the eye is; how fast it rolls upwards: hardly at all where it is heavy
float4 SmokeStep : SmokeStep;           // metres of a step, 1 / steps at the most; how many holes; how many tracers glow
float4 SmokeColour : SmokeColour;       // w: how many lamps
float4 SmokeSun : SmokeSun;             // what an effect gets in the sun
float4 SmokeShade : SmokeShade;         // and in the shade; w: how dark its shadow on the ground is
float4 SmokeSunWay : SmokeSunWay;       // the way to the sun; w: 1 while its maps of shadows are drawn
#define SMOKE_HOLES_MOST 12
float4 SmokeHoleA[SMOKE_HOLES_MOST] : SmokeHoleA;       // w: metres
float4 SmokeHoleB[SMOKE_HOLES_MOST] : SmokeHoleB;       // w: 1 open, 0 closed again
#define SMOKE_GLOWS 4
float4 SmokeGlowA[SMOKE_GLOWS] : SmokeGlowA;            // where a tracer has just gone through; w: how bright
float4 SmokeGlowB[SMOKE_GLOWS] : SmokeGlowB;
#define SMOKE_LAMPS_MOST 8
float4 SmokeLamp[SMOKE_LAMPS_MOST] : SmokeLamp;         // w: 1 / metres that it reaches
float4 SmokeLampLight[SMOKE_LAMPS_MOST] : SmokeLampLight;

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
SMOKE_MAP(LayerCells, sampler, SmokeLayers, LINEAR, CLAMP)
SMOKE_MAP(WayCells, sampler3D, SmokeWays, LINEAR, CLAMP)        // b: way, g: 1 where it gets to, r: sky
SMOKE_MAP(BlockCells, sampler, SmokeBlock, LINEAR, CLAMP)       // the block that one of the passes before has made
SMOKE_MAP(Noise, sampler3D, SmokeNoise, LINEAR, WRAP)           // Code/BF2/RendDX9/SmokeNoise.h: b: heaps, g: wisps, r: something soft, every value equally often

// What holes leave of it there: those of explosions, of rounds and of the wash of a helicopter.
float LeftByHoles(float3 world)
{
	float left = 1.0;
	[loop] for (int i = 0; i < int(SmokeStep.z); ++i)
	{
		float3 along = SmokeHoleB[i].xyz - SmokeHoleA[i].xyz, from = world - SmokeHoleA[i].xyz;
		float  away = length(from - along * saturate(dot(from, along) / max(dot(along, along), 1.0e-4)));
		left *= 1.0 - SmokeHoleB[i].w * (1.0 - smoothstep(0.6 * SmokeHoleA[i].w, SmokeHoleA[i].w, away));
	}
	return left;
}

// Lamps, flashes and fires, and what a tracer leaves behind for a moment.
float3 LampsAt(float3 world, float thick)
{
	float3 all = 0.0;
	[loop] for (int k = 0; k < int(SmokeColour.w); ++k)
	{
		float3 to = SmokeLamp[k].xyz - world;
		float  away = length(to), beside = saturate(1.0 - away * SmokeLamp[k].w);
		all += SmokeLampLight[k].rgb * beside * beside * exp(-0.30 * away * SmokeNow.z * thick);
	}
	[loop] for (int g = 0; g < int(SmokeStep.w); ++g)
	{
		float3 along = SmokeGlowB[g].xyz - SmokeGlowA[g].xyz, from = world - SmokeGlowA[g].xyz;
		float  beside = saturate(1.0 - 1.4 * length(from - along * saturate(dot(from, along) / max(dot(along, along), 1.0e-4))));
		all += SmokeGlowA[g].w * beside * beside * float3(0.60, 0.27, 0.09);
	}
	return all;
}

#define SMOKE_STEPS 96
#define SMOKE_NOISE(place) tex3Dlod(Noise, float4(place, 0.0))
#define SMOKE_WAYS(cell) tex3Dlod(WayCells, float4(cell, 0.0))
#define SMOKE_BLOCK(at) tex2Dlod(BlockCells, float4(at, 0.0, 0.0))
#define SMOKE_HOLES(world) LeftByHoles(world)
#define SMOKE_LAMPS(world, thick) LampsAt(world, thick)
#include "shaders/openbf2_smokelook.fxh"

struct ScreenVertex
{
	float4 clip : POSITION;
	float2 at : TEXCOORD0;
	float3 way : TEXCOORD1;     // one metre deep
};

ScreenVertex WholeScreen(float3 corner : POSITION)
{
	ScreenVertex output;
	float2 place = SmokePart.xy + corner.xy * SmokePart.zw;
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

float Dither(float2 pixel) { return frac(52.9829189 * frac(dot(floor(pixel), float2(0.06711056, 0.00583715)))); }
float Shift(float2 at) { return Dither(at / SmokeSize.xy); }

float4 FillPixel(ScreenVertex input) : COLOR0
{
	return SmokeFill(input.at);
}

float4 LitPixel(ScreenVertex input) : COLOR0
{
	float sun = 1.0;
	if (SmokeSunWay.w > 0.5) sun = SunOn(SmokeAll.xyz + SmokeCellAt(input.at) * SmokeAllSize.xyz);
	return SmokeLit(input.at, sun);
}

// rgb: the light of the smoke; a: what of the picture behind it is left
float4 MarchPixel(ScreenVertex input) : COLOR0
{
	float  reach = DepthAt(input.at), haze;
	float4 smoke = SmokeAlong(SmokeCorner[3].xyz, input.way, reach, Shift(input.at), haze);
	// The distance has its own haze before it.
	float  gone = 1.0 - smoke.a, clarity = gone > 0.001 ? AirClarity(haze / gone) : 1.0, left = smoke.a < 0.02 ? 0.0 : smoke.a;
	float3 light = lerp(FogColor.rgb * gone, smoke.rgb * SmokeColour.rgb, clarity);
	// Its shadow on what is behind it.
	[branch] if (left > 0.0 && reach < SmokeCorner[2].w * 0.99)
	{
		float3 ground = SmokeCorner[3].xyz + input.way * (reach - 0.03);
		float  dark = SmokeShadow(ground);
		[branch] if (dark > 0.01)
		{
			if (SmokeSunWay.w > 0.5) dark *= SunOn(ground);
			left *= 1.0 - SmokeShade.w * dark;
		}
	}
	return float4(light, left);
}

// How much of what is `other` metres away counts for a pixel that is `mine` away.
float AsDeep(float other, float mine)
{
	return saturate(1.0 - abs(other - mine) / (0.08 * mine + 0.15)) + 0.0005;
}

// Nine small points: what the steps of a ray leave to chance is gone then.
float4 SmoothPixel(ScreenVertex input) : COLOR0
{
	float  mine = DepthAt(input.at), weights = 0.0;
	float4 sum = 0.0;
	for (int i = 0; i < 9; ++i)
	{
		float2 at = input.at + float2(i % 3 - 1, i / 3 - 1) * SmokeSize.zw;
		float  weight = AsDeep(DepthAt(at), mine);
		sum += tex2Dlod(SmallPicture, float4(at, 0.0, 0.0)) * weight;
		weights += weight;
	}
	return sum / weights;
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
		float  weight = share.x * share.y * AsDeep(DepthAt(at), mine);
		sum += tex2Dlod(SmallPicture, float4(at, 0.0, 0.0)) * weight;
		weights += weight;
	}
	return sum / max(weights, 1.0e-6);
}

// ---- layers: Direct3D 9

#define SMOKE_TILES 4.0                 // a side of their picture
#define SMOKE_NEAR 4.0                  // metres: layers are as thin as they are near, and no thinner than this far away
float4 SmokeSlices : SmokeSlices;       // how much thicker each layer is than the one before it, as its logarithm; what turns metres into the depth buffer; metres to the nearest, and SMOKE_NEAR
float4 SmokeTile : SmokeTile;           // how much of a tile is used; 1 / pixels of that

struct LayerVertex
{
	float4 clip : POSITION;
	float4 at : TEXCOORD0;      // in the picture of all layers; pixels of the scene
	float3 way : TEXCOORD1;     // one metre deep
	float2 deep : TEXCOORD2;    // where it begins, and how thick it is
	float4 edge : TEXCOORD3;    // of what is used of the tile
};

// `corner.z`: the number of the layer.
LayerVertex LayerOf(float3 corner)
{
	LayerVertex output;
	float2 tile = float2(fmod(corner.z + 0.1, SMOKE_TILES) - 0.1, floor((corner.z + 0.1) / SMOKE_TILES)), within = corner.xy * float2(0.5, -0.5) + 0.5;
	float2 place = SmokePart.xy + (corner.xy + float2(1.0, -1.0) * SmokeTile.zw) * SmokePart.zw;        // of the middle of a pixel
	tile = floor(tile + 0.5);
	output.at = float4((tile + within * SmokeTile.xy) / SMOKE_TILES, 0.0, 0.0);
	output.edge = float4(tile / SMOKE_TILES + 0.5 * SmokeSize.xy, (tile + SmokeTile.xy) / SMOKE_TILES - 0.5 * SmokeSize.xy);
	output.way = SmokeCorner[0].xyz * place.x + SmokeCorner[1].xyz * place.y + SmokeCorner[2].xyz;
	output.deep.x = SmokeSlices.w * exp2(corner.z * SmokeSlices.x) - SMOKE_NEAR;
	output.deep.y = SmokeSlices.w * exp2((corner.z + 1.0) * SmokeSlices.x) - SMOKE_NEAR - output.deep.x;
	output.clip = float4(output.at.xy * float2(2.0, -2.0) + float2(-1.0, 1.0), 0.0, 1.0);
	output.at.xy += 0.5 * SmokeSize.xy;
	return output;
}

LayerVertex Tile(float3 corner : POSITION) { return LayerOf(corner); }

// Where it is in the world.
LayerVertex Slice(float3 corner : POSITION)
{
	LayerVertex output = LayerOf(corner);
	float2 place = SmokePart.xy + corner.xy * SmokePart.zw;
	output.at = float4(output.at.xy - 0.5 * SmokeSize.xy, (place * float2(0.5, -0.5) + 0.5) / SmokeSize.zw);
	output.clip = float4(place, 0.0, 1.0);
	return output;
}

float4 LayerPixel(LayerVertex input) : COLOR0
{
	float4 smoke = SmokeLayer(SmokeCorner[3].xyz, input.way, input.deep.x, input.deep.y, Shift(input.at.xy));
	return float4(lerp(FogColor.rgb * (1.0 - smoke.a), smoke.rgb * SmokeColour.rgb, AirClarity((input.deep.x + 0.5 * input.deep.y) * length(input.way))), smoke.a);
}

float4 SoftPixel(LayerVertex input) : COLOR0
{
	float4 sum = 0.0;
	for (int i = 0; i < 9; ++i)
		sum += tex2Dlod(SmallPicture, float4(clamp(input.at.xy + float2(i % 3 - 1, i / 3 - 1) * SmokeSize.xy, input.edge.xy, input.edge.zw), 0.0, 0.0));
	return sum / 9.0;
}

struct SliceOut
{
	float4 color : COLOR0;
	float  depth : DEPTH;
};

// The ground cuts a layer off softly: somewhere in the nearer half of it, for each pixel somewhere else. There is no smoke in a layer beyond the ground anyway, but there is behind a wall.
SliceOut SlicePixel(LayerVertex input)
{
	SliceOut output;
	output.color = tex2Dlod(LayerCells, float4(clamp(input.at.xy, input.edge.xy, input.edge.zw), 0.0, 0.0));
	clip(0.997 - output.color.a);
	float deep = input.deep.x + 0.5 * input.deep.y * Dither(input.at.zw);
	#if OPENBF2_DEPTH == 1
		output.depth = SurfaceDepth(deep + 1.0);
	#else
		output.depth = SmokeSlices.y + SmokeSlices.z / deep;
	#endif
	return output;
}

#define SMOKE_PASS(NAME, PIXEL) SMOKE_PASS_OF(NAME, WholeScreen, PIXEL)
#define SMOKE_PASS_OF(NAME, VERTEX, PIXEL) \
	technique NAME \
	{ \
		pass p0 \
		{ \
			CullMode = NONE; \
			ZEnable = FALSE; \
			ZWriteEnable = FALSE; \
			AlphaTestEnable = FALSE; \
			StencilEnable = FALSE; \
			FogEnable = FALSE; \
			AlphaBlendEnable = FALSE; \
			ColorWriteEnable = RED | GREEN | BLUE | ALPHA; \
			VertexShader = compile vs_3_0 VERTEX(); \
			PixelShader = compile ps_3_0 PIXEL(); \
		} \
	}

SMOKE_PASS(FillBlock, FillPixel)
SMOKE_PASS(LightBlock, LitPixel)
SMOKE_PASS(SmokeSmooth, SmoothPixel)
SMOKE_PASS_OF(SmokeTiles, Tile, LayerPixel)
SMOKE_PASS_OF(SmokeSoft, Tile, SoftPixel)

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
