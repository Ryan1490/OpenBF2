// OpenBF2 engine shaders: vehicles, weapons and other bundled meshes. docs/engine-shaders.md
//
// The engine generates one effect per combination of the switches below (RaShaderBM.mfx) and includes this
// file from it. Names of parameters, switches and vertex elements are that generator's.

#include "shaders/RaDefines.fx"        // the engine answers with its settings, see openbf2_common.fxh
#include "shaders/openbf2_common.fxh"
#include "shaders/openbf2_sunshadows.fxh"

#define HAS_GI (_HASGIMAP_ && !_POINTLIGHT_)
#define HAS_REFLECTION (_HASENVMAP_ && !_HASGIMAP_ && !_POINTLIGHT_)
#define HAS_HEMI (_USEHEMIMAP_ && !_POINTLIGHT_)
#define SHINES (_HASCOLORMAPGLOSS_ || _HASNORMALMAP_)

// ---- parameters ---------------------------------------------------------------------------------------

struct Light
{
	float3 pos;
	float3 dir;
	float4 color;
	float4 specularColor;
	float attenuation;
};

Light Lights[1];                                // world space

float4x4 ViewProjection;
float4 WorldSpaceCamPos;
float4x4 ShadowTrapMat;                         // its first number is 1 in first person
float4 Soaked;                                  // the water and the snow on it, the rain that reaches it, and 1 in first person: finer drops
float4 Transparency = 1.0;
bool AlphaTest = false;
int AlphaTestRef = 0;
bool AlphaBlendEnable = false;
bool DepthWrite = true;

float4 PosUnpack;
float TexUnpack;
float2 NormalUnpack;
float4x3 GeomBones[26];
struct
{
	float4x4 uvMatrix[7] : UVMatrix;
} UserData;

float4 HemiMapConstants;                        // corner in xy, size, blend bias
float4 HemiMapSkyColor;
float InvHemiHeightScale = 100;
float HeightOverTerrain = 0;

float SpecularPower;
float4 StaticGloss;

#define SURFACE_MAP(NAME, SOURCE, ADDRESS) \
	texture SOURCE; \
	sampler NAME = sampler_state \
	{ \
		Texture = (SOURCE); \
		MinFilter = FILTER_BM_DIFF_MIN; \
		MagFilter = FILTER_BM_DIFF_MAG; \
		MipFilter = LINEAR; \
		MaxAnisotropy = 16; \
		AddressU = ADDRESS; \
		AddressV = ADDRESS; \
	};

SURFACE_MAP(DiffuseSampler, DiffuseMap, CLAMP)
SURFACE_MAP(NormalSampler, NormalMap, CLAMP)
SURFACE_MAP(GISampler, GIMap, CLAMP)
SURFACE_MAP(HemiSampler, HemiMap, CLAMP)

texture CubeMap;
samplerCUBE ReflectionSampler = sampler_state
{
	Texture = (CubeMap);
	MinFilter = LINEAR;
	MagFilter = LINEAR;
	MipFilter = LINEAR;
	AddressU = WRAP;
	AddressV = WRAP;
	AddressW = WRAP;
};

// ---- vertices -----------------------------------------------------------------------------------------

struct VertexIn
{
	float4 position : POSITION;
	float3 normal : NORMAL;
	float4 bones : BLENDINDICES;                // x: the part, z: the side of the tangent frame, w: the moving texture
	float2 uv : TEXCOORD0;
	float2 uvCentre : TEXCOORD1;
	float3 tangent : TANGENT;
};

struct Surface
{
	float4 clip : POSITION;
	float4 position : TEXCOORD0;                // world space; w: depth
	float3 tangent : TEXCOORD1;
	float3 binormal : TEXCOORD2;
	float3 normal : TEXCOORD3;
	float2 uv : TEXCOORD4;
	float3 sun : TEXCOORD5;                     // SunSpace; in a cockpit the direction of its light
	float3 place : TEXCOORD6;                   // on the part, in metres
};

Surface SurfaceVertex(VertexIn input)
{
	Surface output = (Surface)0;
	int4 bones = D3DCOLORtoUBYTE4(input.bones);
	float4x3 part = GeomBones[bones.x];
	float3 position = mul(input.position * PosUnpack, part);
	output.clip = mul(float4(position, 1.0), ViewProjection);
	output.position = float4(position, output.clip.w + 1.0);
	output.place = input.position.xyz * PosUnpack.xyz;

	float3x3 frame = TangentFrame(input.tangent * NormalUnpack.x + NormalUnpack.y,
	                              input.normal * NormalUnpack.x + NormalUnpack.y, 1.0 - 2.0 * bones.z);
	frame = mul(frame, (float3x3)part);
	output.tangent = frame[0];
	output.binormal = frame[1];
	output.normal = frame[2];

	output.uv = input.uv * TexUnpack;
	#if _HASUVANIMATION_
		output.uv += mul(float3(input.uvCentre * TexUnpack, 1.0), (float3x3)UserData.uvMatrix[bones.w]).xy;
	#endif
	#if _HASCOCKPIT_
		output.sun = mul(-Lights[0].dir, (float3x3)part);
	#elif !_POINTLIGHT_
		output.sun = SunSpace(position);
	#endif
	return output;
}

// ---- pixels -------------------------------------------------------------------------------------------

// Light from the ground below and the sky above. `dayLeft` of the clear day in the ground's.
float3 Surroundings(float3 position, float3 normal, float3 dayLeft)
{
	float2 uv = ((position + HemiMapConstants.z * 0.5 + normal).xz - HemiMapConstants.xy) / HemiMapConstants.z;
	float3 ground = tex2D(HemiSampler, float2(uv.x, 1.0 - uv.y)).rgb;
	float height = (position.y - GeomBones[0][3][1]) * InvHemiHeightScale;
	float up = clamp(height * 2.0 - 1.0 + HeightOverTerrain, (HeightOverTerrain - 1.0) * 2.0, 0.8);
	return lerp(ground * dayLeft, HemiMapSkyColor.rgb * SkyFrom(normal), saturate((normal.y + up) * 0.5 + 0.5));
}

// The paint of the snow that lies on it, for the light of the open sky and most of the sun.
float3 SnowOnIt()
{
	#if HAS_HEMI
		float3 sky = HemiMapSkyColor.rgb;
	#else
		float3 sky = Lights[0].color.w;
	#endif
	return SnowPaint(sky + 0.6 * Lights[0].color.rgb, 0.87, Lights[0].color.rgb * (0.6 * BUILT_SNOW_SUN));
}

PixelOut SurfacePixel(Surface input)
{
	PixelOut output = (PixelOut)0;
	float3 position = input.position.xyz;
	float3 toEye = WorldSpaceCamPos.xyz - position;
	float3 view = normalize(toEye);
	float4 paint = tex2D(DiffuseSampler, input.uv);

	float3 normal = normalize(input.normal);
	float normalLength = 1.0;
	float gloss = StaticGloss.x;
	#if _HASNORMALMAP_
		float4 stored = tex2D(NormalSampler, input.uv);
		float3x3 frame = float3x3(normalize(input.tangent), normalize(input.binormal), normal);
		normal = normalize(mul(UnpackNormal(stored.xyz, normalLength), frame));
		#if !_HASSTATICGLOSS_
			gloss = stored.a;
		#endif
	#endif
	#if _HASCOLORMAPGLOSS_
		gloss = paint.a;
	#endif
	float film = 0.0;
	#if !_POINTLIGHT_ && !_HASCOCKPIT_
		DropPlace drops = PlaceDrops(input.place * (1.0 + 1.6 * Soaked.w));
		if (WeatherShows() && Soaked.x + Soaked.y > 0.001)
			film = Weathered(paint.rgb, normal, gloss, normalize(input.normal), drops, Soaked.x,
			                     Soaked.y, Soaked.z, 0.0, SnowOnIt());
	#endif

	float3 color;
	#if _POINTLIGHT_
		// A lamp, added over the lit surface.
		float3 toLight = Lights[0].pos - position;
		float3 light = normalize(toLight);
		float3 strength = Lights[0].color.rgb * PointFalloff(toLight, Lights[0].attenuation);
		color = paint.rgb * strength * saturate(dot(normal, light));
		#if !_HASCOLORMAPGLOSS_
			color *= paint.a;
		#endif
		#if SHINES
			color += strength * (Highlight(normal, normalLength, light, view, SpecularPower) * gloss);
		#endif
		color *= LightThroughAir(AirDepth(toEye, input.position.w), position);
	#else
		float clouds = CloudsOver(position);
		#if _HASCOCKPIT_
			float3 light = normalize(input.sun);    // a closed cockpit has a light of its own, which turns with it
			float sun = 1.0;
		#else
			float3 light = normalize(-Lights[0].dir);
			float sun;
			if (ShadowTrapMat[0][0] > 0.5)
				sun = SunAround(SunSpace(WorldSpaceCamPos.xyz));
			else
				sun = SunVisibility(input.sun);
			sun *= BesideCamera(clouds);
		#endif
		#if HAS_HEMI
			float3 around = Surroundings(position, normal, DayLeft(clouds));
		#else
			float3 around = Lights[0].color.w;
		#endif
		#if OPENBF2_LAMPS
			around = bf2_lampsRound(position, normal, view, around, LAMPS_IN_IT_ALREADY, DiffuseSampler);
		#endif
		if (WeatherData[8].w > 0.0)
			around += Lightning(normal) * OpenSky(position);
		#if HAS_REFLECTION
			float3 mirrored = texCUBE(ReflectionSampler, reflect(-view, normal)).rgb;
			paint.rgb = lerp(paint.rgb, mirrored, saturate(gloss * 0.25 * (1.0 + 2.0 * Grazing(normal, view))));
		#endif

		color = paint.rgb * (around + Lights[0].color.rgb * (FacingLight(dot(normal, light)) * sun));
		#if SHINES
			color += Lights[0].specularColor.rgb * sun * (Highlight(normal, normalLength, light, view, SpecularPower) * gloss);
		#endif
		if (film > 0.0)
			color += SkyOnWater(normal, view, film);
		#if OPENBF2_LAMPS && SHINES
			color += bf2_lamps(position, normal, view, paint.rgb, gloss, SpecularPower, LAMPS_OF_MOVERS);
		#elif OPENBF2_LAMPS
			color += bf2_lamps(position, normal, view, paint.rgb, 0.0, 1.0, LAMPS_OF_MOVERS);
		#endif
		#if HAS_GI
			float4 occlusion = tex2D(GISampler, input.uv);
			#if OPENBF2_THERMAL
				if (occlusion.a >= 0.01)        // below, the map holds heat, not light
			#endif
					color *= occlusion.rgb;
		#endif
		#if OPENBF2_THERMAL
			if (ThermalSight())
			{
				float cold = lerp(0.43, 0.17, paint.b);
				#if HAS_GI
					float heat = occlusion.a < 0.01 && occlusion.g >= 0.01 ? occlusion.g : cold;
				#else
					float heat = lerp(0.64, 0.3, paint.b);
				#endif
				color = float3(heat, 1.0, 0.0);
			}
		#endif
		color = ThroughAir(color, AirDepth(toEye, input.position.w), position);
	#endif

	#if _HASDOT3ALPHATEST_
		float alpha = dot(paint.rgb, 1.0);
	#elif _HASCOLORMAPGLOSS_
		float alpha = 1.0;
	#else
		float alpha = paint.a;
	#endif
	output.color = float4(color, alpha * Transparency.a);
	WRITE_DEPTH(output, input.position.w);
	return output;
}

technique BundledMeshSurface
{
	pass Pass0
	{
		AlphaTestEnable = (AlphaTest);
		AlphaRef = (AlphaTestRef);
		SrcBlend = SRCALPHA;
		#if _POINTLIGHT_
			AlphaBlendEnable = TRUE;
			DestBlend = ONE;
		#else
			AlphaBlendEnable = (AlphaBlendEnable);
			DestBlend = INVSRCALPHA;
			ZWriteEnable = (DepthWrite);
		#endif
		VertexShader = compile vs_3_0 SurfaceVertex();
		PixelShader = compile ps_3_0 SurfacePixel();
	}
}
