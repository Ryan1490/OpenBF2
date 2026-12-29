// OpenBF2 engine shaders: the sea, lakes and rivers. docs/engine-shaders.md
//
// The seven RaShaderWater*.fx choose: USE_LIGHTMAP on the level itself, USE_SHADOWS where things cast theirs on it, USE_3DTEXTURE for
// waves out of one volume instead of two pictures. The names in the lists are those that the engine fills.

#include "shaders/RaDefines.fx"        // the engine answers with its settings, see openbf2_common.fxh
#include "shaders/openbf2_common.fxh"
#include "shaders/openbf2_sunshadows.fxh"

// The mods with a logarithmic depth have the later kind of water: two sets of waves, and more of the sky the flatter one looks.
#define WATER_BROAD 0.27                // the second set: broader and turned, so that they are not seen to repeat
#define WATER_BROAD_STRENGTH 0.6
#define WATER_SKY 0.4                   // of the sky in it, half way between looking down and along it
#define WATER_SHADE 0.25                // what a shadow takes of that
#define WATER_CLEAR 30.0                // how fast it closes as one looks along it

struct Light
{
	float3 pos;
	float3 dir;
	float4 color;
	float4 specularColor;
	float attenuation;
};

Light Lights[1];
float4x4 World;
float4x4 ViewProjection;
float4 LightMapOffset;
float WaterHeight;
float4 WaterScroll;
float WaterCycleTime;
float4 WaterColor;
float4 WorldSpaceCamPos;
float4 SpecularColor;
float SpecularPower;
float4 PointColor;

string GlobalParameters[] =
{
	"WorldSpaceCamPos",
	"FogRange",
	"FogColor",
	"WaterCycleTime",
	"WaterScroll",
	#if defined(USE_3DTEXTURE)
		"WaterMap",
	#else
		"WaterMapFrame0",
		"WaterMapFrame1",
	#endif
	"WaterHeight",
	"WaterColor",
};

string InstanceParameters[] =
{
	"ViewProjection",
	"CubeMap",
	"LightMap",
	"LightMapOffset",
	"SpecularColor",
	"SpecularPower",
	"PointColor",
	"Lights",
	"World",
};

string reqVertexElement[] =
{
	"Position",
	"TLightMap2D",
};

#define WATER_MAP(KIND, NAME, SOURCE, ADDRESS) \
	texture SOURCE; \
	KIND NAME = sampler_state \
	{ \
		Texture = (SOURCE); \
		MinFilter = LINEAR; \
		MagFilter = LINEAR; \
		MipFilter = LINEAR; \
		AddressU = ADDRESS; \
		AddressV = ADDRESS; \
		AddressW = ADDRESS; \
	};

WATER_MAP(samplerCUBE, SkySampler, CubeMap, WRAP)
#if defined(USE_3DTEXTURE)
	WATER_MAP(sampler, WaveSampler, WaterMap, WRAP)
#else
	WATER_MAP(sampler, WaveSampler0, WaterMapFrame0, WRAP)
	WATER_MAP(sampler, WaveSampler1, WaterMapFrame1, WRAP)
#endif
WATER_MAP(sampler, LightmapSampler, LightMap, CLAMP)

struct VertexIn
{
	float4 position : POSITION0;
	float2 lightmap : TEXCOORD1;
};

struct Water
{
	float4 clip : POSITION;
	float4 position : TEXCOORD0;                // world space; w: depth
	float3 wave : TEXCOORD1;
	float2 lightmap : TEXCOORD2;
};

Water WaterVertex(VertexIn input)
{
	Water output = (Water)0;
	float4 world = mul(input.position, World);
	output.clip = mul(world, ViewProjection);
	output.position = float4(world.xyz, output.clip.w + 1.0);
	#if defined(USE_3DTEXTURE)
		output.wave.xy = world.xz / float2(29.13, 31.81) + WaterScroll.xy * WaterCycleTime;
		output.wave.z = WaterCycleTime * 10.0 + dot(output.wave.xy, float2(0.7, 1.13));
	#else
		output.wave.xy = world.xz / float2(99.13, 71.81);
	#endif
	output.lightmap = input.lightmap * LightMapOffset.xy + LightMapOffset.zw;
	return output;
}

// As the textures hold it: about as long as a normal is.
float3 Wave(float3 at)
{
	#if defined(USE_3DTEXTURE)
		return tex3D(WaveSampler, at).xyz * 2.0 - 1.0;
	#else
		return lerp(tex2D(WaveSampler0, at.xy).xyz, tex2D(WaveSampler1, at.xy).xyz, WaterCycleTime) * 2.0 - 1.0;
	#endif
}

PixelOut WaterPixel(Water input)
{
	PixelOut output = (PixelOut)0;
	float3 world = input.position.xyz;
	#if defined(USE_LIGHTMAP)
		float4 baked = tex2D(LightmapSampler, input.lightmap);      // r: how deep, g: the sun
	#else
		float4 baked = PointColor;
	#endif
	float sun = baked.g;
	#if defined(USE_SHADOWS)
		if (SunData[3].w > 0.0)
		{
			float known;
			float mapped = SunMapped(SunSpace(world), known);
			sun *= lerp(1.0, SunCurved(mapped), known);
		}
	#endif

	float3 normal = Wave(input.wave);
	#if OPENBF2_LOG_DEPTH
		normal = normalize(normal);
		float2 turned = input.wave.xy * WATER_BROAD;
		turned = float2(turned.x * 0.5 + turned.y * 0.866, turned.y * 0.5 - turned.x * 0.866) + float2(0.37, 0.71);
		float3 broad = normalize(Wave(float3(turned, input.wave.z * 0.8 + 0.37)));
		normal = normalize(float3(normal.x + broad.x * WATER_BROAD_STRENGTH, normal.y * broad.y, normal.z + broad.z * WATER_BROAD_STRENGTH));
	#endif
	DropPlace drops = PlaceDrops(world);
	if (WeatherShows())
	{
		// Wind raises it, and rain covers it with rings: a grey roughness from afar.
		normal.xz *= 1.0 + min(length(WeatherData[4].yz), 20.0) * 0.05;
		float rings = RingsShow(drops);
		if (rings > 0.0)
			normal.xz += Rings(drops) * (0.5 * rings);
		normal = normalize(normal);
	}

	float3 toEye = WorldSpaceCamPos.xyz - world;
	float3 view = normalize(toEye);
	float3 mirrored = normalize(reflect(-view, normal));
	float3 sky = texCUBE(SkySampler, mirrored).rgb;
	float through = 1.0;                                        // the mist over the water
	if (WeatherShows())
	{
		// The picture of the sky that the level brings knows its shores, and nothing of the weather.
		sky = lerp(sky, SkyMirrored(float3(mirrored.x, abs(mirrored.y), mirrored.z), world), saturate(WeatherData[7].x * 1.2));
		sky = lerp(sky, WeatherData[5].rgb, 0.35 * min(1.0, WeatherData[3].x));
		#if defined(OPENBF2_COMPILER)
			// What hangs over the water is before the sky for the water too.
			if (WeatherData[22].w > 0.5)
			{
				float3 upwards = normalize(float3(mirrored.x, max(abs(mirrored.y), 0.1), mirrored.z));
				float4 mist = MistAlong(world, world + upwards * 1500.0, upwards);
				sky = sky * mist.a + mist.rgb;
				through = mist.a;
			}
		#endif
	}

	float clouds = CloudsOver(world);                           // where they close, nothing has a shadow
	float shade = (saturate(sun + 1.0 - WATER_SHADE) - 1.0) * clouds;
	float glint = pow(saturate(dot(normalize(-Lights[0].dir), mirrored)), SpecularPower);
	#if OPENBF2_LOG_DEPTH
		// Its own colour as one looks down, the sky as one looks along it.
		float away = pow(1.0 - saturate(dot(normal, view)), 5.0);
		float mirror = max(saturate(lerp(WATER_SKY * 0.5, 1.0, 0.02 + 0.98 * away) + shade), WATER_SKY - WATER_SHADE);
		float closed = 1.5 - pow(abs(dot(normal, view)), WATER_CLEAR);
	#elif defined(USE_3DTEXTURE)
		float mirror = WATER_SKY + shade;
		#if defined(OPENBF2_WATER_EDGES)
			float edge = 2.0 - saturate(view.y);
			float closed = pow(edge, 1.5);
			mirror = saturate(mirror * edge * 0.9);
		#elif defined(USE_LIGHTMAP)
			float closed = 1.0;
		#else
			float closed = 1.5 - pow(abs(view.y), WATER_CLEAR);
		#endif
	#else
		float mirror = (lerp(1.0, baked.g, clouds) + WaterScroll.z) * 0.5;
		float closed = 1.0;
		glint = 0.0;
	#endif
	float3 color = lerp(WaterColor.rgb, sky, mirror);
	color += SpecularColor.rgb * (glint * SpecularColor.a * sun * through * BesideCamera(clouds));
	#if OPENBF2_LAMPS
		// Lamps, flashes and fires: a road of light towards each of them that the waves break up, and a little of it in the water itself.
		color += bf2_lamps(world, normalize(normal), view, WaterColor.rgb * 0.7 + 0.03, 1.0, 70.0, LAMPS_OF_MAPPED) * through;
	#endif
	color += Lightning(float3(0.0, 1.0, 0.0)) * 0.25;
	#if OPENBF2_THERMAL
		if (ThermalSight())
			color = float3(lerp(0.3, 0.1, normal.x), 1.0, 0.0);
	#endif
	output.color = float4(ThroughAir(color, AirDepth(toEye, input.position.w), world), saturate(baked.r * closed + WaterColor.w));
	WRITE_DEPTH(output, input.position.w);
	return output;
}

technique defaultShader
{
	pass Pass0
	{
		CullMode = NONE;
		AlphaTestEnable = TRUE;
		AlphaRef = 1;
		AlphaBlendEnable = TRUE;
		SrcBlend = SRCALPHA;
		DestBlend = INVSRCALPHA;
		VertexShader = compile vs_3_0 WaterVertex();
		PixelShader = compile ps_3_0 WaterPixel();
	}
}
