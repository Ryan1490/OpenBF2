// OpenBF2 engine shaders: soldiers and other skinned meshes. docs/engine-shaders.md
//
// The engine generates one effect per combination of the switches below (RaShaderSM.mfx) and includes this
// file from it. Names of parameters, switches and vertex elements are that generator's.

#include "shaders/RaDefines.fx"        // the engine answers with its settings, see openbf2_common.fxh
#include "shaders/openbf2_common.fxh"
#include "shaders/openbf2_sunshadows.fxh"

#define HAS_HEMI (_USEHEMIMAP_ && !_POINTLIGHT_)

// ---- parameters ---------------------------------------------------------------------------------------

struct Light
{
	float3 pos;
	float3 dir;
	float4 color;
	float4 specularColor;
	float attenuation;
};

Light Lights[1];                                // in the mesh's own space

float4x4 World;
float4x4 WorldViewProjection;
float4 ObjectSpaceCamPos;
float4x4 ShadowTrapMat;                         // its first number is 1 in first person
float4 Soaked;                                  // the water and the snow on it, the rain that reaches it, and 1 in first person: finer drops
float4 Transparency = 1.0;
bool AlphaTest = false;
int AlphaTestRef = 0;

float4x3 MatBones[26];

float4 HemiMapConstants;                        // corner in xy, size, blend bias
float4 HemiMapSkyColor;
float HeightOverTerrain = 0;
float SpecularPower;

#define SURFACE_MAP(NAME, SOURCE) \
	texture SOURCE; \
	sampler NAME = sampler_state \
	{ \
		Texture = (SOURCE); \
		MinFilter = LINEAR; \
		MagFilter = LINEAR; \
		MipFilter = LINEAR; \
		AddressU = CLAMP; \
		AddressV = CLAMP; \
	};

SURFACE_MAP(DiffuseSampler, DiffuseMap)
SURFACE_MAP(NormalSampler, NormalMap)
SURFACE_MAP(HemiSampler, HemiMap)

// ---- vertices -----------------------------------------------------------------------------------------

struct VertexIn
{
	float4 position : POSITION;
	float3 normal : NORMAL;
	float weight : BLENDWEIGHT;                 // of the first bone; the second has the rest
	float4 bones : BLENDINDICES;                // x, y: the bones, z: the side of the tangent frame
	float2 uv : TEXCOORD0;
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
	float3 sun : TEXCOORD5;
};

Surface SurfaceVertex(VertexIn input)
{
	Surface output = (Surface)0;
	int4 bones = D3DCOLORtoUBYTE4(input.bones);
	float4x3 skin = MatBones[bones.x] * input.weight + MatBones[bones.y] * (1.0 - input.weight);
	float4 posed = float4(mul(input.position, skin), 1.0);
	float3 position = mul(posed, World).xyz;
	output.clip = mul(posed, WorldViewProjection);
	output.position = float4(position, output.clip.w + 1.0);

	float3x3 turn = mul((float3x3)MatBones[bones.x], (float3x3)World);
	#if _OBJSPACENORMALMAP_
		output.tangent = turn[0];
		output.binormal = turn[1];
		output.normal = turn[2];
	#else
		float3x3 frame = mul(TangentFrame(input.tangent, input.normal, 1.0 - 2.0 * bones.z), turn);
		output.tangent = frame[0];
		output.binormal = frame[1];
		output.normal = frame[2];
	#endif
	output.uv = input.uv;
	#if !_POINTLIGHT_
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
	float height = position.y - World[3][1] - 0.5;
	float up = clamp(height + HeightOverTerrain, (HeightOverTerrain - 1.0) * 2.0, 0.8);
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
	float3 eye = mul(float4(ObjectSpaceCamPos.xyz, 1.0), World).xyz;
	float3 toEye = eye - position;
	float3 view = normalize(toEye);
	float4 paint = tex2D(DiffuseSampler, input.uv);

	float3 smooth = normalize(input.normal);
	float3 normal = smooth;
	float normalLength = 1.0;
	float gloss = 0.0;                          // without a normal map nothing says how much it shines
	#if _HASNORMALMAP_
		float4 stored = tex2D(NormalSampler, input.uv);
		float3x3 frame = float3x3(normalize(input.tangent), normalize(input.binormal), smooth);
		normal = normalize(mul(UnpackNormal(stored.xyz, normalLength), frame));
		gloss = stored.a;
	#endif
	float mirrored = 0.0;
	#if !_POINTLIGHT_
		DropPlace drops = PlaceDrops(float3(input.uv * (1.6 + 2.4 * Soaked.w), 0.0));     // a texture covers a metre and a half or so
		if (WeatherShows() && Soaked.x + Soaked.y > 0.001)
			mirrored = Weathered(paint.rgb, normal, gloss, smooth, drops, Soaked.x, Soaked.y,
			                     Soaked.z, 0.85, SnowOnIt());
	#endif

	float3 color;
	#if _POINTLIGHT_
		// A lamp, added over the lit surface.
		float3 toLight = mul(float4(Lights[0].pos, 1.0), World).xyz - position;
		float3 light = normalize(toLight);
		float3 strength = Lights[0].color.rgb * PointFalloff(toLight, Lights[0].attenuation);
		color = paint.rgb * strength * saturate(dot(normal, light));
		color += strength * (Highlight(normal, normalLength, light, view, SpecularPower) * gloss);
		color *= MistClarity(position);
	#else
		float3 light = normalize(mul(-Lights[0].dir, (float3x3)World));
		float clouds = CloudsOver(position);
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
		around *= 1.0 + 0.4 * Grazing(smooth, view);    // the sky along the outline
		float sun;
		if (ShadowTrapMat[0][0] > 0.5)
			sun = SunAround(SunSpace(eye));
		else
			sun = SunVisibility(input.sun);
		sun *= BesideCamera(clouds);
		color = paint.rgb * (around + Lights[0].color.rgb * (FacingLight(dot(normal, light)) * sun));
		color += Lights[0].specularColor.rgb * sun * (Highlight(normal, normalLength, light, view, SpecularPower) * gloss);
		if (mirrored > 0.0)
			color += SkyOnWater(normal, view, mirrored);
		#if OPENBF2_LAMPS
			color += bf2_lamps(position, normal, view, paint.rgb, gloss, SpecularPower, LAMPS_OF_MOVERS);
		#endif
		#if OPENBF2_THERMAL
			if (ThermalSight())
			{
				#if _HASENVMAP_
					color = float3(lerp(0.6, 0.3, paint.b), 1.0, 0.0);      // the warm parts
				#else
					color = float3(lerp(0.43, 0.17, paint.b), 1.0, 0.0);
				#endif
			}
		#endif
		color = ThroughAir(color, AirDepth(toEye, input.position.w), position);
	#endif

	output.color = float4(color, paint.a * Transparency.a);
	WRITE_DEPTH(output, input.position.w);
	return output;
}

technique SkinnedMeshSurface
{
	pass Pass0
	{
		AlphaTestEnable = (AlphaTest);
		AlphaRef = (AlphaTestRef);
		#if _POINTLIGHT_
			AlphaBlendEnable = TRUE;
			SrcBlend = ONE;
			DestBlend = ONE;
		#else
			AlphaBlendEnable = FALSE;
		#endif
		VertexShader = compile vs_3_0 SurfaceVertex();
		PixelShader = compile ps_3_0 SurfacePixel();
	}
}
