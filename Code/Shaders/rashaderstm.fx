// OpenBF2 engine shaders: buildings and other static meshes. docs/engine-shaders.md
//
// The engine generates one effect per combination of the switches below (RaShaderSTM.mfx) and includes this
// file from it. Names of parameters, switches and vertex sets are that generator's.

#include "shaders/RaDefines.fx"        // the engine answers with its settings, see openbf2_common.fxh
#define SNOW_WITHOUT_GRAIN              // there is no room for it: engine_shaders.py
#include "shaders/openbf2_common.fxh"
#include "shaders/openbf2_sunshadows.fxh"

#if defined(TexBasePackedInd)
	#define BASE_SET TexBasePackedInd
#endif
#if defined(TexDetailPackedInd)
	#define DETAIL_SET TexDetailPackedInd
#endif
#if defined(TexDirtPackedInd)
	#define DIRT_SET TexDirtPackedInd
#endif
#if defined(TexCrackPackedInd)
	#define CRACK_SET TexCrackPackedInd
#endif
#if defined(TexLightMapPackedInd)
	#define LIGHTMAP_SET TexLightMapPackedInd
#endif

#define HAS_NORMAL_MAP (_NBASE_ || _NDETAIL_ || _NCRACK_ || _PARALLAXDETAIL_)
#define HAS_DETAIL (_DETAIL_ || _PARALLAXDETAIL_)
#define HAS_CRACK (_CRACK_ && HAS_NORMAL_MAP)
#define READS_SUN_MAPS (_SHADOW_ && !_POINTLIGHT_)

// ---- parameters ---------------------------------------------------------------------------------------

struct Light
{
	float3 pos;
	float3 dir;
	float4 color;
	float4 specularColor;
	float attenuation;
};

Light Lights[NUM_LIGHTS];                       // in the mesh's own space

float4x4 WorldViewProjection;
float4x4 MeshWorld;                              // known while there is a weather (docs/weather.md), and with lamps (docs/lamps.md)
float4x4 ShadowProjMat : ShadowProjMatrix;      // the mesh's place in the sun's axes
float4x4 ShadowTrapMat : ShadowTrapMatrix;       // its first number is 1 for a coarse level of detail
float4 ObjectSpaceCamPos;
float4 Transparency = 1.0;
bool AlphaTest = false;

float4 PosUnpack;
float TexUnpack;
float2 NormalUnpack;
float4 LightMapOffset;
float4 ParallaxScaleBias;

float4 StaticSkyColor;
float4 StaticSpecularColor;
float4 SinglePointColor;
float SpecularPower = 32.0;                      // the game's own; its permutation file does not list it
float StaticGloss;

#define SURFACE_MAP(NAME, SOURCE, MIN_FILTER) \
	texture SOURCE; \
	sampler NAME = sampler_state \
	{ \
		Texture = (SOURCE); \
		MinFilter = MIN_FILTER; \
		MagFilter = LINEAR; \
		MipFilter = LINEAR; \
		MaxAnisotropy = 16; \
		AddressU = WRAP; \
		AddressV = WRAP; \
	};

SURFACE_MAP(BaseSampler, DiffuseMap, FILTER_STM_DIFF_MIN)
SURFACE_MAP(DetailSampler, DetailMap, FILTER_STM_DIFF_MIN)
SURFACE_MAP(DirtSampler, DirtMap, LINEAR)
SURFACE_MAP(CrackSampler, CrackMap, FILTER_STM_DIFF_MIN)
SURFACE_MAP(CrackNormalSampler, CrackNormalMap, LINEAR)
SURFACE_MAP(NormalSampler, NormalMap, LINEAR)
SURFACE_MAP(LightmapSampler, LightMap, LINEAR)

// ---- vertices -----------------------------------------------------------------------------------------

struct VertexIn
{
	float4 position : POSITION;                 // w: the side of the tangent frame
	float3 normal : NORMAL;
	float3 tangent : TANGENT;
	float4 uv[NUM_TEXSETS] : TEXCOORD0;
};

struct Surface
{
	float4 clip : POSITION;
	float4 position : TEXCOORD0;                // the mesh's own space; w: depth
	float3 tangent : TEXCOORD1;
	float3 binormal : TEXCOORD2;
	float3 normal : TEXCOORD3;
	float4 baseDetail : TEXCOORD4;
	float4 dirtCrack : TEXCOORD5;
	float2 lightmap : TEXCOORD6;
	float3 sun : TEXCOORD7;
};

Surface SurfaceVertex(VertexIn input)
{
	Surface output = (Surface)0;
	float4 position = float4(input.position.xyz, 1.0) * PosUnpack;
	output.clip = mul(position, WorldViewProjection);
	output.position = float4(position.xyz, output.clip.w + 1.0);

	float3x3 frame = TangentFrame(input.tangent * NormalUnpack.x + NormalUnpack.y,
	                              input.normal * NormalUnpack.x + NormalUnpack.y, 1.0 - 2.0 * input.position.w);
	output.tangent = frame[0];
	output.binormal = frame[1];
	output.normal = frame[2];

	#if _BASE_
		output.baseDetail.xy = input.uv[BASE_SET].xy * TexUnpack;
	#endif
	#if HAS_DETAIL || _NDETAIL_
		output.baseDetail.zw = input.uv[DETAIL_SET].xy * TexUnpack;
	#endif
	#if _DIRT_
		output.dirtCrack.xy = input.uv[DIRT_SET].xy * TexUnpack;
	#endif
	#if _CRACK_
		output.dirtCrack.zw = input.uv[CRACK_SET].xy * TexUnpack;
	#endif
	#if _LIGHTMAP_
		output.lightmap = input.uv[LIGHTMAP_SET].xy * TexUnpack * LightMapOffset.xy + LightMapOffset.zw;
	#endif
	#if READS_SUN_MAPS
		output.sun = mul(position, ShadowProjMat).xyz;
	#endif
	return output;
}

// ---- pixels -------------------------------------------------------------------------------------------

// Paint: rgb the colour, a the opacity. `gloss` is how much the surface shines.
float4 Paint(Surface input, out float gloss)
{
	float4 paint = 1.0;
	gloss = StaticGloss;
	#if _BASE_
		paint = tex2D(BaseSampler, input.baseDetail.xy);
	#endif
	#if HAS_DETAIL
		float4 detail = tex2D(DetailSampler, input.baseDetail.zw);
		paint.rgb *= detail.rgb;
		#if _ALPHATEST_
			paint.a = detail.a;
		#else
			paint.a = 1.0;
			gloss = detail.a;
		#endif
	#endif
	#if _DIRT_
		paint.rgb *= tex2D(DirtSampler, input.dirtCrack.xy).rgb;
	#endif
	#if HAS_CRACK
		float4 crack = tex2D(CrackSampler, input.dirtCrack.zw);
		paint.rgb = lerp(paint.rgb, crack.rgb, crack.a);
	#endif
	#if _ALPHATEST_
		paint.a = CutoutAlpha(paint.a);
	#endif
	paint.a *= Transparency.a;
	return paint;
}

// The normal in the tangent frame.
float3 Relief(Surface input, float3 view, out float normalLength)
{
	normalLength = 1.0;
	#if HAS_NORMAL_MAP
		float3 stored = float3(0.5, 0.5, 1.0);
		#if _PARALLAXDETAIL_
			float height = tex2D(NormalSampler, input.baseDetail.zw).a * 2.0 - 1.0;
			float2 shift = (height * ParallaxScaleBias.xy + ParallaxScaleBias.wz) * float2(view.x, -view.y) * 0.0025;
			stored = tex2D(NormalSampler, input.baseDetail.zw + shift).xyz;
		#elif _NDETAIL_
			stored = tex2D(NormalSampler, input.baseDetail.zw).xyz;
		#elif _NBASE_
			stored = tex2D(NormalSampler, input.baseDetail.xy).xyz;
		#endif
		#if _NCRACK_
			stored = lerp(stored, tex2D(CrackNormalSampler, input.dirtCrack.zw).xyz,
			              tex2D(CrackSampler, input.dirtCrack.zw).a);
		#endif
		return UnpackNormal(stored, normalLength);
	#else
		return float3(0.0, 0.0, 1.0);
	#endif
}

PixelOut SurfacePixel(Surface input)
{
	PixelOut output = (PixelOut)0;
	float3x3 frame = float3x3(normalize(input.tangent), normalize(input.binormal), normalize(input.normal));
	float3 toEye = ObjectSpaceCamPos.xyz - input.position.xyz;
	float3 view = normalize(mul(frame, toEye));

	float gloss, normalLength;
	float4 paint = Paint(input, gloss);
	float3 normal = Relief(input, view, normalLength);

	#if _POINTLIGHT_
		// A lamp, added over the lit surface.
		float3 toLight = Lights[0].pos - input.position.xyz;
		float3 light = normalize(mul(frame, toLight));
		float3 strength = Lights[0].color.rgb * PointFalloff(toLight, Lights[0].attenuation);
		float3 color = paint.rgb * saturate(dot(normal, light)) * strength;
		color += Highlight(normal, normalLength, light, view, SpecularPower) * gloss * strength;
		float3 world = mul(float4(input.position.xyz, 1.0), MeshWorld).xyz;
		output.color = float4(color * LightThroughAir(AirDepth(toEye, input.position.w), world), paint.a);
	#else
		float3 light = normalize(mul(frame, -Lights[0].dir));
		#if _LIGHTMAP_
			// r: lamps, g: sun, b: sky
			float3 baked = tex2D(LightmapSampler, input.lightmap).rgb;
		#else
			float3 baked = float3(0.0, 1.0, 1.0);
		#endif
		#if READS_SUN_MAPS && _LIGHTMAP_
			float around = tex2Dlod(LightmapSampler, float4(input.lightmap, 0.0, SUN_AROUND_LEVEL)).g;
			float held = lerp(SunHeldNear(around), SunHeldFar(baked.g), ShadowTrapMat[0][0]);
			float sun = SunVisibility(input.sun, baked.g, held);
		#elif READS_SUN_MAPS
			float sun = SunVisibility(input.sun);
		#else
			float sun = baked.g;
		#endif

		// Under clouds the light comes from above, and what lies on a level lies where the sky is open.
		float skyShare = 1.0;
		float3 flash = 0.0;
		float3 world = mul(float4(input.position.xyz, 1.0), MeshWorld).xyz;
		float3 raised = mul(mul(normal, frame), (float3x3)MeshWorld);
		#if !_ALPHATEST_
			DropPlace place = PlaceDrops(world);
		#endif
		if (WeatherShows())
		{
			sun *= BesideCamera(CloudsOver(world));
			skyShare = SkyFrom(raised);
			flash = Lightning(raised) * (0.5 * baked.b);
		}

		// The sky lights what the sun does not: a little more on the surfaces turned away from it.
		float turned = saturate((1.0 - saturate(dot(normal, light) * 0.2)) * 0.65);
		#if OPENBF2_LAMPS
			#if _LIGHTMAP_
				float known = baked.b;
			#else
				float known = LAMPS_NO_MAP;
			#endif
			float3 fromSky = bf2_lampsRound(world, normalize(raised), normalize(mul(toEye, (float3x3)MeshWorld)), StaticSkyColor.rgb * (turned * skyShare), known, BaseSampler);
		#else
			float3 fromSky = StaticSkyColor.rgb * (turned * baked.b * skyShare);
		#endif
		float3 arriving = fromSky + flash;
		arriving += Lights[0].color.rgb * FacingLight(dot(normal, light)) * sun;
		#if _LIGHTMAP_
			#if OPENBF2_LAMPS
				arriving += SinglePointColor.rgb * (baked.r * bf2_lampsKeepMap());
			#else
				arriving += SinglePointColor.rgb * baked.r;
			#endif
		#endif
		float3 shine = StaticSpecularColor.rgb
			* (Highlight(normal, normalLength, light, view, SpecularPower) * gloss * sun);

		float3 color = paint.rgb * 2.0 * arriving;
		#if !_ALPHATEST_
			OpenSurface s;
			s.paint = paint.rgb;
			s.sun = Lights[0].color.rgb * (FacingLight(dot(normal, light)) * sun * 2.0);
			s.sky = arriving * 2.0 - s.sun;
			s.position = world;
			s.smooth = mul(frame[2], (float3x3)MeshWorld);
			s.normal = raised;
			s.view = normalize(mul(toEye, (float3x3)MeshWorld));
			s.toSun = TowardsSun();
			s.height = saturate(dot(paint.rgb, 0.35));
			s.drinks = 0.7 - 0.5 * saturate(gloss);        // what shines is metal or glass
			s.counts = 1.0;
			s.open = Brightness(s.sky) / max(1.2 * Brightness(StaticSkyColor.rgb), 0.02);
			s.onSnow = s.sun * BUILT_SNOW_SUN;
			s.place = place;
			// Not in a branch of its own: the compiler of the game's shaders takes ten times longer over it.
			float covered;
			float3 weathered = WeatheredOpen(s, true, covered);
			if (WeatherDetail() > 0.5)
			{
				color = weathered;
				shine *= 1.0 - covered;
			}
		#endif
		color += shine;
		#if OPENBF2_LAMPS
			color += bf2_lamps(world, normalize(raised), normalize(mul(toEye, (float3x3)MeshWorld)), paint.rgb, gloss, SpecularPower, LAMPS_OF_MAPPED);
		#endif
		output.color = float4(ThroughAir(color, AirDepth(toEye, input.position.w), world), paint.a);
	#endif

	WRITE_DEPTH(output, input.position.w);
	return output;
}

technique StaticMeshSurface
{
	pass Pass0
	{
		ZFunc = LESS;
		AlphaTestEnable = (AlphaTest);
		AlphaRef = 127;
		#if _POINTLIGHT_
			ZFunc = LESSEQUAL;
			AlphaBlendEnable = TRUE;
			SrcBlend = ONE;
			DestBlend = ONE;
		#endif
		VertexShader = compile vs_3_0 SurfaceVertex();
		PixelShader = compile ps_3_0 SurfacePixel();
	}
}
