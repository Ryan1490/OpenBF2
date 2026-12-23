// OpenBF2 engine shaders: grass and what else covers the ground. docs/engine-shaders.md
//
// It is lit as the ground under it is, from the same two textures, or from the same numbers in its vertices (the ..._simple ones).
// The semantics, the vertices and the names of the techniques are the engine's (Geom/UndergrowthSystem*.cpp): how many lamps, and _ds
// where it stands in the shadows of what is near.

#include "shaders/openbf2_common.fxh"
#include "shaders/openbf2_sunshadows.fxh"

float4x4 ViewProj : WorldViewProjection;
float4 PosOffsetAndScale : PosOffsetAndScale;   // of the patch
float4 GroundTexture : TerrainTexCoordScaleAndOffset;
float3 CameraPos : CameraPos;
float4 FadeAndHeight : FadeAndHeightScaleOffset;
float4 SwayOffsets[16] : SwayOffset;
float4 SunColor : SunColor;
float4 GIColor : GIColor;
float4 LampPlaces[4] : PointLightPosAtten;
float4 LampColors[4] : PointLightColor;
int AlphaRefValue : AlphaRef;
float4 TransparencyX8 : TRANSPARENCY_X8;

#define GRASS_MAP(NAME, SOURCE, LAYER) \
	texture SOURCE : LAYER; \
	sampler NAME = sampler_state \
	{ \
		Texture = (SOURCE); \
		MinFilter = LINEAR; \
		MagFilter = LINEAR; \
		MipFilter = LINEAR; \
		AddressU = CLAMP; \
		AddressV = CLAMP; \
	};

GRASS_MAP(BladeSampler, Tex0, TEXLAYER0)
GRASS_MAP(ColorSampler, Tex1, TEXLAYER1)            // the ground's colours
GRASS_MAP(LightmapSampler, Tex2, TEXLAYER2)         // and its lightmap

// ---- vertices -----------------------------------------------------------------------------------------

struct VertexIn
{
	float4 position : POSITION;                 // w: the height of its foot
	float2 uv : TEXCOORD0;
	float4 packed : COLOR;                      // y: how much it sways, z: with which wave, w: how little of the ground's colour it takes
};

struct SimpleVertexIn
{
	float4 position : POSITION;
	float2 uv : TEXCOORD0;
	float4 packed : COLOR;
	float4 color : COLOR1;                      // the ground's
	float4 lightmap : COLOR2;
};

struct Grass
{
	float4 clip : POSITION;
	float4 position : TEXCOORD0;                // world space; w: depth
	float4 uv : TEXCOORD1;                      // zw: of the ground's textures
	float2 own : TEXCOORD2;                     // how little of the ground's colour it takes; how high above its foot, in metres
	float3 color : TEXCOORD3;
	float3 lightmap : TEXCOORD4;
};

float3 PlaceGrass(float4 packedPosition, float4 packed, out float high)
{
	float4 position = packedPosition / 32767.0 * PosOffsetAndScale.w;
	float3 world = position.xyz;
	world.xz += SwayOffsets[packed.z * 255].xy * packed.y * 3.0;
	world += PosOffsetAndScale.xyz;
	// It grows out of the ground as one comes closer.
	float shown = saturate((FadeAndHeight.x - distance(world, CameraPos)) * FadeAndHeight.y);
	high = position.y * shown;
	if (WeatherShows())
	{
		// Snow buries it, but for a tuft here and there.
		float thin = sin(world.x * 0.43 + 1.7 * sin(world.z * 0.27)) * sin(world.z * 0.37 + 1.5 * sin(world.x * 0.21));
		high -= min(position.y, 0.45) * smoothstep(0.1, 0.75, WeatherData[3].w) * lerp(1.15, 0.25, smoothstep(0.2, 0.5, thin));
	}
	world.y = high + PosOffsetAndScale.y + position.w;
	return world;
}

Grass GrassVertex(VertexIn input)
{
	Grass output = (Grass)0;
	float high;
	float3 world = PlaceGrass(input.position, input.packed, high);
	output.clip = mul(float4(world, 1.0), ViewProj);
	output.position = float4(world, output.clip.w + 1.0);
	output.uv = float4(input.uv / 32767.0, world.xz * GroundTexture.xy + GroundTexture.zw);
	output.own = float2(input.packed.w * 0.5, high);
	return output;
}

Grass SimpleGrassVertex(SimpleVertexIn input)
{
	Grass output = (Grass)0;
	float high;
	float3 world = PlaceGrass(input.position, input.packed, high);
	output.clip = mul(float4(world, 1.0), ViewProj);
	output.position = float4(world, output.clip.w + 1.0);
	output.uv = float4(input.uv / 32767.0, 0.0, 0.0);
	#if OPENBF2_LOG_DEPTH
		output.own = float2(input.packed.w * 0.5, high);
	#else
		output.own = float2(input.packed.w, high);
	#endif
	output.color = input.color.rgb;
	output.lightmap = input.lightmap.rgb;
	return output;
}

// ---- pixels -------------------------------------------------------------------------------------------

// The lamps of the maps were made for these. OPENBF2_GRASS_LAMPS: a mod that has its own.
#if OPENBF2_LOG_DEPTH
	#define GRASS_LAMPS 1.0
#else
	#define GRASS_LAMPS 2.0
#endif
#if !defined(OPENBF2_GRASS_LAMPS)
	#define OPENBF2_GRASS_LAMPS 1.0
#endif
// How much of a blade is there. A mod may have thicker ones, whatever the map says.
#if defined(OPENBF2_THICK_GRASS)
	#define GRASS_SHOWN(SHARE) (SHARE)
#else
	#define GRASS_SHOWN(SHARE) (TransparencyX8.a * 8.0)
#endif

PixelOut GrassIn(Grass input, float3 ground, float3 lightmap, uniform int lamps, uniform bool shadows, uniform float lampShare, float shown)
{
	PixelOut output = (PixelOut)0;
	float4 blade = tex2D(BladeSampler, input.uv.xy);
	float3 world = input.position.xyz;
	#if OPENBF2_THERMAL
		if (ThermalSight())
			ground = 1.0 / 3.0;
	#endif

	float3 added = 0.0;
	for (int i = 0; i < lamps; i++)
		added += LampColors[i].rgb * PointFalloff(world - LampPlaces[i].xyz, LampPlaces[i].w);
	added = saturate(added) * lampShare;

	// g: sun, b: sky, as in the ground's first pass.
	float sun = lightmap.g * CloudsOver(world);
	if (shadows)
		sun *= SunBesideMovers(SunSpace(world));
	float3 fromSky = (GIColor.rgb + Lightning(float3(0.0, 1.0, 0.0))) * lightmap.b + added, fromSun = SunColor.rgb * (2.0 * sun);
	float3 light = fromSky + fromSun;
	float3 paint = blade.rgb * lerp(ground, 1.0, input.own.x) * 2.0;
	if (WeatherShows())
	{
		// Snow lies between the blades first; their tips come out of it.
		float buried = saturate(1.1 - input.own.y * 5.0);
		// A map may light its grass more than its ground. The snow is the same.
		float less = 1.0 / max(OpenGround(GIColor.rgb), 0.2);
		paint = lerp(paint, WeatheredPlant(paint, world, 0.15 + 0.85 * buried, dot(blade.rgb, 0.7),
			SnowPaint(light, OpenGround(fromSky) * less, fromSun * (GROUND_SNOW_SUN * less))), OpenSkyOnce(world + float3(0.0, 0.5, 0.0)));
	}
	output.color = float4(ThroughAir(paint * light, AirDepth(world - CameraPos, input.position.w), world), blade.a * shown);
	WRITE_DEPTH(output, input.position.w);
	return output;
}

PixelOut GrassPixel(Grass input, uniform int lamps, uniform bool shadows)
{
	return GrassIn(input, tex2D(ColorSampler, input.uv.zw).rgb, tex2D(LightmapSampler, input.uv.zw).rgb, lamps, shadows, GRASS_LAMPS * OPENBF2_GRASS_LAMPS, GRASS_SHOWN(2.0));
}

PixelOut SimpleGrassPixel(Grass input, uniform int lamps, uniform bool shadows)
{
	return GrassIn(input, input.color, input.lightmap, lamps, shadows, OPENBF2_GRASS_LAMPS > 0.0 ? 1.0 : 0.0, GRASS_SHOWN(1.0));
}

// Its depth alone, before the rest.
PixelOut GrassDepthPixel(Grass input)
{
	PixelOut output = (PixelOut)0;
	output.color = tex2D(BladeSampler, input.uv.xy) * float4(1.0, 1.0, 1.0, GRASS_SHOWN(1.0));
	WRITE_DEPTH(output, input.position.w);
	return output;
}

// ---- techniques, by name --------------------------------------------------------------------------------

#if defined(OPENBF2_GRASS_ALPHA)
	#define GRASS_ALPHA OPENBF2_GRASS_ALPHA
#elif OPENBF2_LOG_DEPTH
	#define GRASS_ALPHA 127
#else
	#define GRASS_ALPHA (AlphaRefValue)
#endif

// A mod may have grass whose blades have one side only.
#if defined(OPENBF2_GRASS_BOTH_SIDES)
	#define GRASS_SIDES NONE
#else
	#define GRASS_SIDES CW
#endif

// Stream, offset by type, usage, index: the engine makes its vertices known to the card by these.
#define GRASS_VERTEX \
	int Declaration[] = \
	{ \
		{ 0, D3DDECLTYPE_SHORT4, D3DDECLUSAGE_POSITION, 0 }, \
		{ 0, D3DDECLTYPE_SHORT2, D3DDECLUSAGE_TEXCOORD, 0 }, \
		{ 0, D3DDECLTYPE_D3DCOLOR, D3DDECLUSAGE_COLOR, 0 }, \
		DECLARATION_END \
	};

#define SIMPLE_GRASS_VERTEX \
	int Declaration[] = \
	{ \
		{ 0, D3DDECLTYPE_SHORT4, D3DDECLUSAGE_POSITION, 0 }, \
		{ 0, D3DDECLTYPE_SHORT2, D3DDECLUSAGE_TEXCOORD, 0 }, \
		{ 0, D3DDECLTYPE_D3DCOLOR, D3DDECLUSAGE_COLOR, 0 }, \
		{ 0, D3DDECLTYPE_D3DCOLOR, D3DDECLUSAGE_COLOR, 1 }, \
		{ 0, D3DDECLTYPE_D3DCOLOR, D3DDECLUSAGE_COLOR, 2 }, \
		DECLARATION_END \
	};

#define GRASS_TECHNIQUE(NAME, DECLARE, VERTEX, PIXEL) \
	technique NAME < DECLARE > \
	{ \
		pass Normal \
		{ \
			CullMode = GRASS_SIDES; \
			AlphaTestEnable = TRUE; \
			AlphaRef = GRASS_ALPHA; \
			AlphaFunc = GREATER; \
			ZFunc = LESS; \
			VertexShader = compile vs_3_0 VERTEX; \
			PixelShader = compile ps_3_0 PIXEL; \
		} \
	}

GRASS_TECHNIQUE(t0_l0, GRASS_VERTEX, GrassVertex(), GrassPixel(0, false))
GRASS_TECHNIQUE(t0_l1, GRASS_VERTEX, GrassVertex(), GrassPixel(1, false))
GRASS_TECHNIQUE(t0_l2, GRASS_VERTEX, GrassVertex(), GrassPixel(2, false))
GRASS_TECHNIQUE(t0_l3, GRASS_VERTEX, GrassVertex(), GrassPixel(3, false))
GRASS_TECHNIQUE(t0_l4, GRASS_VERTEX, GrassVertex(), GrassPixel(4, false))
GRASS_TECHNIQUE(t0_l0_ds, GRASS_VERTEX, GrassVertex(), GrassPixel(0, true))
GRASS_TECHNIQUE(t0_l1_ds, GRASS_VERTEX, GrassVertex(), GrassPixel(1, true))
GRASS_TECHNIQUE(t0_l2_ds, GRASS_VERTEX, GrassVertex(), GrassPixel(2, true))
GRASS_TECHNIQUE(t0_l3_ds, GRASS_VERTEX, GrassVertex(), GrassPixel(3, true))
GRASS_TECHNIQUE(t0_l4_ds, GRASS_VERTEX, GrassVertex(), GrassPixel(4, true))
GRASS_TECHNIQUE(t0_l0_simple, SIMPLE_GRASS_VERTEX, SimpleGrassVertex(), SimpleGrassPixel(0, false))
GRASS_TECHNIQUE(t0_l1_simple, SIMPLE_GRASS_VERTEX, SimpleGrassVertex(), SimpleGrassPixel(1, false))
GRASS_TECHNIQUE(t0_l2_simple, SIMPLE_GRASS_VERTEX, SimpleGrassVertex(), SimpleGrassPixel(2, false))
GRASS_TECHNIQUE(t0_l3_simple, SIMPLE_GRASS_VERTEX, SimpleGrassVertex(), SimpleGrassPixel(3, false))
GRASS_TECHNIQUE(t0_l4_simple, SIMPLE_GRASS_VERTEX, SimpleGrassVertex(), SimpleGrassPixel(4, false))
GRASS_TECHNIQUE(t0_l0_ds_simple, SIMPLE_GRASS_VERTEX, SimpleGrassVertex(), SimpleGrassPixel(0, true))
GRASS_TECHNIQUE(t0_l1_ds_simple, SIMPLE_GRASS_VERTEX, SimpleGrassVertex(), SimpleGrassPixel(1, true))
GRASS_TECHNIQUE(t0_l2_ds_simple, SIMPLE_GRASS_VERTEX, SimpleGrassVertex(), SimpleGrassPixel(2, true))
GRASS_TECHNIQUE(t0_l3_ds_simple, SIMPLE_GRASS_VERTEX, SimpleGrassVertex(), SimpleGrassPixel(3, true))
GRASS_TECHNIQUE(t0_l4_ds_simple, SIMPLE_GRASS_VERTEX, SimpleGrassVertex(), SimpleGrassPixel(4, true))

#define GRASS_DEPTH(NAME, DECLARE, VERTEX) \
	technique NAME < DECLARE > \
	{ \
		pass Normal \
		{ \
			CullMode = GRASS_SIDES; \
			AlphaTestEnable = TRUE; \
			AlphaRef = GRASS_ALPHA; \
			AlphaFunc = GREATER; \
			ColorWriteEnable = 0; \
			ZFunc = LESS; \
			VertexShader = compile vs_3_0 VERTEX; \
			PixelShader = compile ps_3_0 GrassDepthPixel(); \
		} \
	}

GRASS_DEPTH(ZOnly, GRASS_VERTEX, GrassVertex())
GRASS_DEPTH(ZOnly_Simple, SIMPLE_GRASS_VERTEX, SimpleGrassVertex())
