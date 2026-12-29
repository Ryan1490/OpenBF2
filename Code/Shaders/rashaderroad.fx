// OpenBF2 engine shaders: roads that a level places as meshes. docs/engine-shaders.md
//
// RaShaderRoadDetail.fx has a second texture (USE_DETAIL), RaShaderRoadDetailNoBlend.fx no edge of its own (NO_BLEND). They are lit by
// what the first pass of the ground wrote. The names in the lists are those that the engine fills.

#include "shaders/RaDefines.fx"        // the engine answers with its settings, see openbf2_common.fxh
#include "shaders/openbf2_common.fxh"
#include "shaders/openbf2_sunshadows.fxh"
#include "shaders/openbf2_roads.fxh"

float4x4 World;
float4x4 ViewProjection;
float3 TerrainSunColor;
float2 RoadFadeOut;
float4 WorldSpaceCamPos;
float4 PosUnpack;
float TexUnpack;
float4 Transparency = 1.0;

string GlobalParameters[] =
{
	"FogRange",
	"FogColor",
	"ViewProjection",
	"TerrainSunColor",
	"RoadFadeOut",
	"WorldSpaceCamPos",
};

string TemplateParameters[] =
{
	"DiffuseMap",
	#if defined(USE_DETAIL)
		"DetailMap",
	#endif
};

string InstanceParameters[] =
{
	"World",
	"Transparency",
	"LightMap",
	"PosUnpack",
	"TexUnpack",
};

string reqVertexElement[] =
{
	"PositionPacked",
	"TBasePacked2D",
	#if defined(USE_DETAIL)
		"TDetailPacked2D",
	#endif
};

#define ROAD_MAP(NAME, SOURCE) \
	texture SOURCE; \
	sampler NAME = sampler_state \
	{ \
		Texture = (SOURCE); \
		MinFilter = FILTER_STM_DIFF_MIN; \
		MagFilter = FILTER_STM_DIFF_MAG; \
		MipFilter = LINEAR; \
		MaxAnisotropy = 16; \
		AddressU = WRAP; \
		AddressV = WRAP; \
	};

ROAD_MAP(LightSampler, LightMap)
ROAD_MAP(BaseSampler, DiffuseMap)
#if defined(USE_DETAIL)
	ROAD_MAP(DetailSampler, DetailMap)
#endif

struct VertexIn
{
	float4 position : POSITION0;
	float2 base : TEXCOORD0;
	#if defined(USE_DETAIL)
		float2 detail : TEXCOORD1;
	#endif
};

struct Road
{
	float4 clip : POSITION;
	float4 world : TEXCOORD0;                   // w: depth
	float4 uv : TEXCOORD1;
	float4 light : TEXCOORD2;
};

Road RoadVertex(VertexIn input)
{
	Road output = (Road)0;
	float4 world = mul(input.position * PosUnpack, World);
	world.y += 0.01;
	output.clip = mul(world, ViewProjection);
	output.world = float4(world.xyz, output.clip.w + 1.0);
	output.uv.xy = input.base * TexUnpack;
	#if defined(USE_DETAIL)
		output.uv.zw = input.detail * TexUnpack;
	#endif
	output.light = float4((output.clip.x + output.clip.w) * 0.5, (output.clip.w - output.clip.y) * 0.5, output.clip.zw);
	return output;
}

PixelOut RoadPixel(Road input)
{
	PixelOut output = (PixelOut)0;
	float3 world = input.world.xyz, toEye = WorldSpaceCamPos.xyz - world;
	float4 paint = tex2D(BaseSampler, input.uv.xy);
	float3 broad = tex2Dbias(BaseSampler, float4(input.uv.xy, 0.0, 5.0)).rgb;
	#if defined(USE_DETAIL)
		paint *= tex2D(DetailSampler, input.uv.zw);
		broad *= tex2Dbias(DetailSampler, float4(input.uv.zw, 0.0, 5.0)).rgb;
	#endif
	float grain = RoadGrain(paint.rgb, broad);
	float4 light = tex2Dproj(LightSampler, input.light);
	#if OPENBF2_THERMAL
		if (ThermalSight())
			light.a = 1.0;                      // no shadows
	#endif

	float3 normal = RoadNormal(world);
	float3 bent = BentBy(dot(paint.rgb, 0.008), world, normal);
	float3 color = RoadIn(paint.rgb * 2.0, light, TerrainSunColor * 2.0, world, WorldSpaceCamPos.xyz, PlaceDrops(world), normal, bent, grain LAMPS_FILTER(BaseSampler));
	#if OPENBF2_THERMAL
		if (ThermalSight())
			color.g = clamp(color.g, 0.0, 0.5);
	#endif
	float alpha = saturate(1.0 - saturate(length(toEye) * RoadFadeOut.x - RoadFadeOut.y));
	#if !defined(NO_BLEND)
		alpha *= paint.a;
	#endif
	output.color = float4(ThroughAir(color, AirDepth(toEye, input.world.w), world), alpha);
	WRITE_DEPTH(output, input.world.w);
	return output;
}

technique defaultTechnique
{
	pass Pass0
	{
		CullMode = CCW;
		ZEnable = TRUE;
		ZWriteEnable = FALSE;
		AlphaTestEnable = FALSE;
		AlphaBlendEnable = TRUE;
		SrcBlend = SRCALPHA;
		DestBlend = INVSRCALPHA;
		VertexShader = compile vs_3_0 RoadVertex();
		PixelShader = compile ps_3_0 RoadPixel();
	}
}
