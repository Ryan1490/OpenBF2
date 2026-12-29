// OpenBF2 engine shaders: the leaves of trees and bushes. docs/engine-shaders.md
//
// A plant close by is drawn on its own and moves in the wind; far away the engine draws whole groves in one piece
// (RaShaderLeafOG.fx: OVERGROWTH). RaShaderLeafShadowed.fx reads the maps of the sun, RaShaderLeafPointLight.fx adds a lamp.
// The names in the lists are those that the engine fills.

#include "shaders/RaDefines.fx"        // the engine answers with its settings, see openbf2_common.fxh
#include "shaders/openbf2_common.fxh"
#include "shaders/openbf2_sunshadows.fxh"

#if !defined(_HASSHADOW_)
	#define _HASSHADOW_ 0
#endif
#if !defined(_POINTLIGHT_)
	#define _POINTLIGHT_ 0
#endif
#if !defined(HASALPHA2MASK)
	#define HASALPHA2MASK 0
#endif

// Leaves let light through: one turned away from the sun is not dark. The colours of the maps were made for these.
#if OPENBF2_LOG_DEPTH
	#define LEAF_SUN 1.0
	#define LEAF_FACES(cosine) saturate((cosine) * 0.5 + 0.5)
#else
	#define LEAF_SUN 2.0
	#define LEAF_FACES(cosine) saturate(((cosine) + 0.6) / 1.4)
#endif

struct Light
{
	float3 pos;
	float3 dir;
	float4 color;
	float4 specularColor;
	float attenuation;
};

Light Lights[1];                                // in the plant's own space
float4 OverGrowthAmbient;
float4x4 World;
float4x4 WorldViewProjection;
float4 ObjectSpaceCamPos;
float4 WorldSpaceCamPos;
float4 Transparency = 1.0;
float4 PosUnpack;
float2 NormalUnpack;
float TexUnpack;
float GlobalTime;
float WindSpeed = 0;

string GlobalParameters[] =
{
	"GlobalTime",
	"FogRange",
	"FogColor",
	"WorldSpaceCamPos",
};

string InstanceParameters[] =
{
	"World",
	"WorldViewProjection",
	"Transparency",
	"WindSpeed",
	"Lights",
	"ObjectSpaceCamPos",
	#if !_POINTLIGHT_
		"OverGrowthAmbient",
	#endif
};

string TemplateParameters[] =
{
	"DiffuseMap",
	"PosUnpack",
	"NormalUnpack",
	"TexUnpack",
};

string reqVertexElement[] =
{
	#if defined(OVERGROWTH)
		"Position",
		"Normal",
		"TBase2D",
	#else
		"PositionPacked",
		"NormalPacked8",
		"TBasePacked2D",
	#endif
};

texture DiffuseMap;
sampler LeafSampler = sampler_state
{
	Texture = (DiffuseMap);
	MinFilter = LINEAR;
	MagFilter = LINEAR;
	MipFilter = LINEAR;
	AddressU = WRAP;
	AddressV = WRAP;
};

// ---- vertices -----------------------------------------------------------------------------------------

struct VertexIn
{
	float4 position : POSITION0;                // w: how much light the grove leaves to this plant
	float3 normal : NORMAL;
	float2 uv : TEXCOORD0;
};

struct Leaf
{
	float4 clip : POSITION;
	float4 position : TEXCOORD0;                // world space; w: depth
	float4 uv : TEXCOORD1;                      // z: how much it faces the light, w: how much light the grove leaves
	float3 normal : TEXCOORD2;                  // world space
	float3 toLamp : TEXCOORD3;
};

#define WIND_ALWAYS 5.0
#define WIND_BENDS 1024.0
#define WIND_RADIUS 2.0

Leaf LeafVertex(VertexIn input)
{
	Leaf output = (Leaf)0;
	float3 position = input.position.xyz;
	#if defined(OVERGROWTH)
		float3 normal = normalize(input.normal * 2.0 - 1.0);
		float3 place = position * PosUnpack.xyz;
		output.clip = mul(float4(position, 1.0), WorldViewProjection);
		output.position.xyz = place + (WorldSpaceCamPos.xyz - ObjectSpaceCamPos.xyz);
		output.normal = normal;
		output.uv = float4(input.uv / 32767.0, 0.0, input.position.w / 32767.0);
	#else
		float3 normal = normalize(input.normal * NormalUnpack.x + NormalUnpack.y);
		position *= PosUnpack.xyz;
		float reach = WIND_RADIUS + position.y;
		#if defined(OPENBF2_CALM_TREES)
			float bends = (WIND_RADIUS + min(position.y, 10.0)) * (WIND_RADIUS + min(position.y, 5.0));
		#else
			float bends = reach * reach;
		#endif
		position += sin(GlobalTime / reach * (WindSpeed + WIND_ALWAYS)) * bends / WIND_BENDS;
		float3 place = position;
		output.clip = mul(float4(position, 1.0), WorldViewProjection);
		output.position.xyz = mul(float4(position, 1.0), World).xyz;
		output.normal = mul(normal, (float3x3)World);
		output.uv = float4(input.uv * TexUnpack, 0.0, 1.0);
	#endif
	output.position.w = output.clip.w + 1.0;
	#if _POINTLIGHT_
		output.toLamp = Lights[0].pos - place;
		output.uv.z = LEAF_FACES(dot(normal, normalize(output.toLamp)));
	#else
		output.uv.z = LEAF_FACES(-dot(normal, Lights[0].dir));
	#endif
	return output;
}

// ---- pixels -------------------------------------------------------------------------------------------

PixelOut LeafPixel(Leaf input)
{
	PixelOut output = (PixelOut)0;
	float4 leaf = tex2D(LeafSampler, input.uv.xy);
	float alpha = leaf.a * Transparency.r * 2.0;
	#if defined(OVERGROWTH) && HASALPHA2MASK
		alpha *= 2.0 * leaf.a;
	#endif
	float3 world = input.position.xyz;
	float distance = AirDepth(world - WorldSpaceCamPos.xyz, input.position.w);

	#if _POINTLIGHT_
		#if OPENBF2_LOG_DEPTH
			float strength = input.uv.z;
		#elif _HASSHADOW_
			float strength = 2.0;
		#else
			float strength = 4.0;
		#endif
		#if defined(OPENBF2_FAINT_LAMPS)
			strength *= 0.125 * PointFalloff(input.toLamp, 0.1 * Lights[0].attenuation);
		#else
			strength *= PointFalloff(input.toLamp, Lights[0].attenuation);
		#endif
		strength *= LightThroughAir(distance, world);
		output.color = float4(leaf.rgb * Lights[0].color.rgb * strength, alpha);
	#else
		float grove = input.uv.w;
		float3 normal = normalize(input.normal);
		float sun = BesideCamera(CloudsOver(world));
		#if _HASSHADOW_
			sun *= SunBesideMovers(SunSpace(world));
		#endif
		float3 fromSun = Lights[0].color.rgb * (LEAF_SUN * grove * grove * input.uv.z * sun);
		float3 light = OverGrowthAmbient.rgb * (grove * SkyFrom(normal)) + fromSun + Lightning(normal) * grove;
		float3 paint = leaf.rgb;
		#if OPENBF2_LAMPS
			light += bf2_lamps(world, 0.0, 0.0, 2.0, 0.0, 1.0, LAMPS_OF_MAPPED);
		#endif
		if (WeatherShows())
			paint = WeatheredPlant(paint, world, saturate(normal.y * 0.6 + 0.4), dot(leaf.rgb, 0.8), SnowPaint(light, 0.85 * grove * SkyFrom(normal), fromSun * BUILT_SNOW_SUN));
		output.color = float4(ThroughAir(paint * light, distance, world), alpha);
	#endif
	WRITE_DEPTH(output, input.position.w);
	return output;
}

technique defaultTechnique
{
	pass Pass0
	{
		CullMode = NONE;
		AlphaTestEnable = TRUE;
		AlphaRef = 127;
		#if _POINTLIGHT_
			AlphaBlendEnable = TRUE;
			SrcBlend = ONE;
			DestBlend = ONE;
		#else
			AlphaBlendEnable = FALSE;
			SrcBlend = SRCALPHA;
			DestBlend = INVSRCALPHA;
		#endif
		VertexShader = compile vs_3_0 LeafVertex();
		PixelShader = compile ps_3_0 LeafPixel();
	}
}
