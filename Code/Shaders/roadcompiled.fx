// OpenBF2 engine shaders: the roads of a level. docs/engine-shaders.md
//
// They lie on the ground and are lit by what its first pass wrote (terrainshader.fx). The semantics, the vertices and the numbers of
// the passes are the engine's (Geom/RoadCompiledRenderer.cpp).

#include "shaders/openbf2_common.fxh"
#include "shaders/openbf2_sunshadows.fxh"
#include "shaders/openbf2_roads.fxh"

float4x4 RoadViewProj : WorldViewProjection;
float4x4 RoadWorld : RoadWorld;
float TexBlendFactor : TexBlendFactor;
float2 FadeOut : FadeOut;
float4 LocalEye : LocalEye;
float4 SunColor : SUNCOLOR;
float4 TexProjOffset : TEXPROJOFFSET;
float4 TexProjScale : TEXPROJSCALE;

#define ROAD_MAP(NAME, SOURCE, LAYER, ADDRESS_U, ADDRESS_V, SMALLER, LARGER, BETWEEN) \
	texture SOURCE : LAYER; \
	sampler NAME = sampler_state \
	{ \
		Texture = (SOURCE); \
		MinFilter = SMALLER; \
		MagFilter = LARGER; \
		MipFilter = BETWEEN; \
		MaxAnisotropy = 16; \
		AddressU = ADDRESS_U; \
		AddressV = ADDRESS_V; \
	};

ROAD_MAP(AlongSampler, Detail0, TEXLAYER3, CLAMP, WRAP, FILTER_ROAD_DIFF_MIN, FILTER_ROAD_DIFF_MAG, LINEAR)     // a: where the road is
ROAD_MAP(BroadSampler, Detail1, TEXLAYER4, WRAP, WRAP, FILTER_ROAD_DIFF_MIN, FILTER_ROAD_DIFF_MAG, LINEAR)
// As large as the picture: what its own pixel holds, and nothing of the next one.
#if OPENBF2_LOG_DEPTH
	ROAD_MAP(LightSampler, Lighting, TEXLAYER2, CLAMP, CLAMP, FILTER_ROAD_DIFF_MIN, FILTER_ROAD_DIFF_MAG, LINEAR)
#else
	ROAD_MAP(LightSampler, Lighting, TEXLAYER2, CLAMP, CLAMP, POINT, POINT, NONE)
#endif

struct VertexIn
{
	float4 position : POSITION;
	float2 along : TEXCOORD0;
	float2 broad : TEXCOORD1;
	float alpha : TEXCOORD2;
};

struct Road
{
	float4 clip : POSITION;
	float4 position : TEXCOORD0;                // of the road's own; w: depth
	float4 uv : TEXCOORD1;
	float4 light : TEXCOORD2;
	float4 world : TEXCOORD3;                   // w: how solid
};

Road RoadVertex(VertexIn input)
{
	Road output;
	output.clip = mul(float4(input.position.xyz + float3(0.0, 0.01, 0.0), 1.0), RoadViewProj);
	output.position = float4(input.position.xyz, output.clip.w + 1.0);
	output.uv = float4(input.along, input.broad);
	output.light = output.clip * TexProjScale + TexProjOffset * output.clip.w;
	output.world = float4(mul(float4(input.position.xyz, 1.0), RoadWorld).xyz, input.alpha);
	return output;
}

PixelOut RoadPixel(Road input)
{
	PixelOut output = (PixelOut)0;
	float3 toEye = LocalEye.xyz - input.position.xyz;
	float4 along = tex2D(AlongSampler, input.uv.xy);
	float3 paint = lerp(tex2D(BroadSampler, input.uv.zw * 0.1).rgb, along.rgb, TexBlendFactor) * 2.0;
	float grain = RoadGrain(along.rgb, tex2Dbias(AlongSampler, float4(input.uv.xy, 0.0, 5.0)).rgb);
	float4 light = tex2Dproj(LightSampler, input.light);
	#if OPENBF2_THERMAL
		if (ThermalSight())
			light.a = 1.0;                      // no shadows
	#endif

	float3 world = input.world.xyz;
	float3 normal = RoadNormal(world);
	float3 bent = BentBy(dot(paint, 0.004), world, normal);
	float3 color = RoadIn(paint, light, SunColor.rgb * 2.0, world, world + mul(toEye, (float3x3)RoadWorld), PlaceDrops(world), normal, bent, grain LAMPS_FILTER(BroadSampler));
	#if OPENBF2_THERMAL
		if (ThermalSight())
			color.g = clamp(color.g, 0.0, 0.5);
	#endif
	float fade = saturate(1.0 - saturate(length(toEye) * FadeOut.x - FadeOut.y));
	output.color = float4(ThroughAir(color, AirDepth(toEye, input.position.w), world), along.a * saturate(fade * input.world.w));
	WRITE_DEPTH(output, input.position.w);
	return output;
}

// Compiled once for both passes.
VertexShader RoadVertices = compile vs_3_0 RoadVertex();
PixelShader RoadPixels = compile ps_3_0 RoadPixel();

technique roadcompiledFull
<
	int DetailLevel = DLHigh + DLNormal + DLLow + DLAbysmal;
	int Compatibility = CMPR300 + CMPNV2X;
	int Declaration[] =
	{
		{ 0, D3DDECLTYPE_FLOAT3, D3DDECLUSAGE_POSITION, 0 },
		{ 0, D3DDECLTYPE_FLOAT2, D3DDECLUSAGE_TEXCOORD, 0 },
		{ 0, D3DDECLTYPE_FLOAT2, D3DDECLUSAGE_TEXCOORD, 1 },
		{ 0, D3DDECLTYPE_FLOAT1, D3DDECLUSAGE_TEXCOORD, 2 },
		DECLARATION_END
	};
	int TechniqueStates = D3DXFX_DONOTSAVESHADERSTATE;
>
{
	pass Pass0
	{
		ZEnable = TRUE;
		ZWriteEnable = FALSE;
		AlphaBlendEnable = TRUE;
		SrcBlend = SRCALPHA;
		DestBlend = INVSRCALPHA;
		VertexShader = (RoadVertices);
		PixelShader = (RoadPixels);
	}
	pass Pass1
	{
		ZEnable = FALSE;
		DepthBias = -0.0001f;
		SlopeScaleDepthBias = -0.00001f;
		AlphaBlendEnable = FALSE;
		VertexShader = (RoadVertices);
		PixelShader = (RoadPixels);
	}
}
