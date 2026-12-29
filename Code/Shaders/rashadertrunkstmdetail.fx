// OpenBF2 engine shaders: the trunks and branches of trees. docs/engine-shaders.md
//
// RaShaderTrunkSTMBase.fx has one texture (BASEDIFFUSEONLY), the ...Shadowed.fx read the maps of the sun (_HASSHADOW_), and
// RaShaderTrunkOG.fx draws those of a grove far away (OVERGROWTH). The names in the lists are those that the engine fills.

#include "shaders/RaDefines.fx"        // the engine answers with its settings, see openbf2_common.fxh
#include "shaders/openbf2_common.fxh"
#include "shaders/openbf2_sunshadows.fxh"

#if !defined(_HASSHADOW_)
	#define _HASSHADOW_ 0
#endif

// The colours of the maps were made for these.
#if OPENBF2_LOG_DEPTH
	#define TRUNK_SUN 1.0
#else
	#define TRUNK_SUN 2.0
#endif

struct Light
{
	float3 pos;
	float3 dir;
	float4 color;
	float4 specularColor;
	float attenuation;
};

Light Lights[1];                                // in the tree's own space
float4 OverGrowthAmbient;
float4x4 World;
float4x4 WorldViewProjection;
float4 ObjectSpaceCamPos;
float4 WorldSpaceCamPos;
float4 Transparency = 1.0;
bool AlphaTest = false;
float4 PosUnpack;
float2 NormalUnpack;
float TexUnpack;

string GlobalParameters[] =
{
	"FogRange",
	"FogColor",
	"WorldSpaceCamPos",
};

string InstanceParameters[] =
{
	"World",
	"WorldViewProjection",
	"Transparency",
	"ObjectSpaceCamPos",
	"Lights",
	"OverGrowthAmbient",
};

string TemplateParameters[] =
{
	"DiffuseMap",
	"PosUnpack",
	#if !defined(OVERGROWTH)
		"NormalUnpack",
		"TexUnpack",
	#endif
	#if !defined(BASEDIFFUSEONLY)
		"DetailMap",
	#endif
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
		#if !defined(BASEDIFFUSEONLY)
			"TDetailPacked2D",
		#endif
	#endif
};

#define BARK_MAP(NAME, SOURCE) \
	texture SOURCE; \
	sampler NAME = sampler_state \
	{ \
		Texture = (SOURCE); \
		MinFilter = LINEAR; \
		MagFilter = LINEAR; \
		MipFilter = LINEAR; \
		AddressU = WRAP; \
		AddressV = WRAP; \
	};

BARK_MAP(BarkSampler, DiffuseMap)
#if !defined(BASEDIFFUSEONLY)
	BARK_MAP(DetailSampler, DetailMap)
#endif

struct VertexIn
{
	float4 position : POSITION0;                // w: how much light the grove leaves to this tree
	float3 normal : NORMAL;
	float2 uv : TEXCOORD0;
	#if !defined(BASEDIFFUSEONLY)
		float2 detail : TEXCOORD1;
	#endif
};

struct Bark
{
	float4 clip : POSITION;
	float4 position : TEXCOORD0;                // world space; w: depth
	float4 uv : TEXCOORD1;                      // zw: of the detail
	float4 normal : TEXCOORD2;                  // the tree's own space; w: how much light the grove leaves
	float3 up : TEXCOORD3;                      // the normal in world space
};

Bark BarkVertex(VertexIn input)
{
	Bark output = (Bark)0;
	#if defined(OVERGROWTH)
		output.clip = mul(float4(input.position.xyz, 1.0), WorldViewProjection);
		output.position.xyz = input.position.xyz * PosUnpack.xyz + (WorldSpaceCamPos.xyz - ObjectSpaceCamPos.xyz);
		output.normal = float4(normalize(input.normal * 2.0 - 1.0), input.position.w / 32767.0);
		output.up = output.normal.xyz;
		output.uv.xy = input.uv / 32767.0;
	#else
		float4 position = float4(input.position.xyz * PosUnpack.xyz, 1.0);
		output.clip = mul(position, WorldViewProjection);
		output.position.xyz = mul(position, World).xyz;
		output.normal = float4(normalize(input.normal * NormalUnpack.x + NormalUnpack.y), 1.0);
		output.up = mul(output.normal.xyz, (float3x3)World);
		output.uv.xy = input.uv * TexUnpack;
		#if !defined(BASEDIFFUSEONLY)
			output.uv.zw = input.detail * TexUnpack;
		#endif
	#endif
	output.position.w = output.clip.w + 1.0;
	return output;
}

PixelOut BarkPixel(Bark input)
{
	PixelOut output = (PixelOut)0;
	float3 world = input.position.xyz;
	float3 normal = normalize(input.up);
	float grove = input.normal.w;
	float3 paint = tex2D(BarkSampler, input.uv.xy).rgb;
	#if !defined(BASEDIFFUSEONLY)
		paint *= tex2D(DetailSampler, input.uv.zw).rgb;
	#endif

	float sun = BesideCamera(CloudsOver(world));
	#if _HASSHADOW_
		sun *= SunBesideMovers(SunSpace(world));
	#endif
	float faces = saturate(-dot(normalize(input.normal.xyz), Lights[0].dir));
	float3 fromSun = Lights[0].color.rgb * (TRUNK_SUN * grove * grove * faces * sun);
	float3 light = OverGrowthAmbient.rgb * (grove * SkyFrom(normal)) + fromSun + Lightning(normal) * (0.5 * grove);
	#if OPENBF2_LOG_DEPTH && !defined(OVERGROWTH) || !OPENBF2_LOG_DEPTH && defined(OVERGROWTH)
		light = saturate(light);
	#endif
	#if OPENBF2_LAMPS
		light += bf2_lamps(world, normal, 0.0, 1.0, 0.0, 1.0, LAMPS_OF_MAPPED);
	#endif
	if (WeatherShows())
	{
		// Wind blows the snow against one side of a tree.
		float blown = -dot(normal.xz, WeatherData[4].yz) / (length(WeatherData[4].yz) + 1.0);
		paint = WeatheredPlant(paint, world, saturate(normal.y * 0.9 + blown * 0.35 + 0.1), dot(paint, 1.2),
			SnowPaint(2.0 * light, 0.85 * grove * SkyFrom(normal), fromSun * (2.0 * BUILT_SNOW_SUN)));
	}
	output.color.rgb = ThroughAir(paint * 2.0 * light, AirDepth(world - WorldSpaceCamPos.xyz, input.position.w), world);
	#if OPENBF2_LOG_DEPTH && !defined(OVERGROWTH)
		output.color.a = Transparency.a * 2.0;
	#elif !defined(OVERGROWTH)
		output.color.a = Transparency.r;
	#else
		output.color.a = Transparency.a;
	#endif
	WRITE_DEPTH(output, input.position.w);
	return output;
}

technique defaultTechnique
{
	pass Pass0
	{
		#if !defined(OVERGROWTH)
			AlphaTestEnable = (AlphaTest);
			AlphaRef = 127;
		#endif
		VertexShader = compile vs_3_0 BarkVertex();
		PixelShader = compile ps_3_0 BarkPixel();
	}
}
