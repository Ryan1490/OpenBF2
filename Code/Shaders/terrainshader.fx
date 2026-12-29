// OpenBF2 engine shaders: the ground. docs/engine-shaders.md
//
// The ground is drawn in several passes the engine asks for by number. The first writes its light into a
// screen-sized buffer, sky and lamps in rgb and sun in a; the coloured ones and the roads read it. The
// semantics, the vertex layout and the numbers of the passes are the engine's (Geom/Terrain*.cpp).

#include "shaders/openbf2_common.fxh"
#include "shaders/openbf2_sunshadows.fxh"

// ---- parameters ---------------------------------------------------------------------------------------

float4x4 ViewProj : matVIEWPROJ;
float4 CameraPos : CAMERAPOS;                   // the height is one metre more than the camera's
float4 ScaleTransXZ : SCALETRANSXZ;
float4 ScaleTransY : SCALETRANSY;
float ScaleBaseUV : SCALEBASEUV;

float4 MorphDeltaSelector : MORPHDELTASELECTOR;
float3 MorphDeltaAdder[3] : MORPHDELTAADDER;
float2 NearFarMorphLimits : NEARFARMORPHLIMITS; // over the squared distance

float4 SunColor : SUNCOLOR;
float4 GIColor : GICOLOR;
float3 ComponentSelector : COMPONENTSELECTOR;
float3 BlendMod : BLENDMOD = float3(0.2, 0.5, 0.2);
float WaterHeight : WaterHeight;
float4 TerrainWaterColor : TerrainWaterColor;

float4 TexProjOffset : TEXPROJOFFSET;
float4 TexProjScale : TEXPROJSCALE;
float4 TexScale : TEXSCALE;
float4 NearTexTiling : NEARTEXTILING;
float4 FarTexTiling : FARTEXTILING;
float2 ColorLightTex : COLORLIGHTTEX;
float2 DetailTex : DETAILTEX;

float4x4 STTransXZ : STTRANSXZ;                 // the ground around the playing field
float4 STFarTexTiling : STFARTEXTILING;
float4 STTexScale : STTEXSCALE;
float4 STScaleTransY : STSCALETRANSY;
float2 STColorLightTex : STCOLORLIGHTTEX;
float2 STLowDetailTex : STLOWDETAILTEX;

struct PointLightData
{
	float3 pos;
	float attSqrInv;
	float3 col;
};
PointLightData PointLamp : POINTLIGHT;

float4 LightFill : register(c0);                // pass 15, set by the engine

#define GROUND_MAP(NAME, SOURCE, LAYER, ADDRESS) \
	texture SOURCE : LAYER; \
	sampler NAME = sampler_state \
	{ \
		Texture = (SOURCE); \
		MinFilter = FILTER_TRN_DIFF_MIN; \
		MagFilter = FILTER_TRN_DIFF_MAG; \
		MipFilter = LINEAR; \
		MaxAnisotropy = 16; \
		AddressU = ADDRESS; \
		AddressV = ADDRESS; \
	};

GROUND_MAP(ColorSampler, Tex0, TEXLAYER0, CLAMP)            // the patch's colours, or its lightmap in pass 0
GROUND_MAP(LightSampler, Tex1, TEXLAYER1, CLAMP)            // the light buffer
GROUND_MAP(ChartSampler, Tex2, TEXLAYER2, CLAMP)            // where each detail layer lies
GROUND_MAP(TopSampler, Tex3, TEXLAYER3, WRAP)
GROUND_MAP(FarSampler, Tex4, TEXLAYER4, WRAP)
GROUND_MAP(FarChartSampler, Tex5, TEXLAYER5, CLAMP)
GROUND_MAP(SideSampler, Tex6, TEXLAYER6, WRAP)

samplerCUBE MirrorSampler = sampler_state
{
	Texture = (Tex6);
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
	float4 place : POSITION0;                   // x, y: across the patch, z: which delta to add
	float4 height : POSITION1;
	float4 morph : POSITION2;
	float3 normal : NORMAL;
};

struct Ground
{
	float3 position;                            // world
	float4 clip;
	float blend;                                // 0 near, 1 where the distant detail is all there is
};

// Every pass must put a vertex at the very same place, so all of them come through here.
Ground PlaceGround(VertexIn input)
{
	Ground ground;
	float4 world;
	world.xz = input.place.xy * ScaleTransXZ.xy + ScaleTransXZ.zw;
	world.yw = input.height.xw * ScaleTransY.xy;

	// The distance is taken to the ground plane one metre under the camera, squared.
	float3 toCamera = CameraPos.xwz - world.xwz;
	float squared = dot(toCamera, toCamera);
	float morph = saturate(squared * NearFarMorphLimits.x - NearFarMorphLimits.y);
	world.y -= dot(MorphDeltaSelector, input.morph) * morph
	         + dot(MorphDeltaAdder[input.place.z * 256], input.morph.xyz);

	// The fine layers fade out much sooner than the shape of the ground does.
	#if HIGHTERRAIN
		float sooner = 16.0;
	#else
		float sooner = 9.0;
	#endif
	if (NearFarMorphLimits.x < 0.00000001)
		sooner = 62500.0;
	ground.blend = saturate(squared * NearFarMorphLimits.x * sooner - NearFarMorphLimits.y);
	ground.position = world.xyz;
	ground.clip = mul(world, ViewProj);
	return ground;
}

float2 PatchUv(float2 place)
{
	return place * ScaleBaseUV * ColorLightTex.x + ColorLightTex.y;
}

float4 LightBufferUv(float4 clip)
{
	return clip * TexProjScale + TexProjOffset * clip.w;
}

// How much each of the three directions a detail is laid from counts.
float3 Facing(float3 normal)
{
	float3 share = saturate(abs(normal) - BlendMod);
	return saturate(share / dot(share, 1.0));
}

float UnderWater(float height)
{
	return saturate(height / -3.0 + WaterHeight);
}

// ---- pass 0: depth and light --------------------------------------------------------------------------

struct LightVertex
{
	float4 clip : POSITION;
	float3 uv : TEXCOORD0;                      // z: depth
	float3 sun : TEXCOORD1;
	float3 normal : TEXCOORD2;
	float3 position : TEXCOORD3;
};

LightVertex LightPassVertex(VertexIn input)
{
	LightVertex output;
	Ground ground = PlaceGround(input);
	output.clip = ground.clip;
	output.uv = float3(PatchUv(input.place.xy), ground.clip.w + 1.0);
	output.sun = SunSpace(ground.position);
	output.normal = input.normal * 2.0 - 1.0;
	output.position = ground.position;
	return output;
}

PixelOut LightPassPixel(LightVertex input)
{
	PixelOut output = (PixelOut)0;
	float3 baked = tex2D(ColorSampler, input.uv.xy).rgb;    // g: sun, b: sky
	float3 normal = normalize(input.normal);
	float cosine = saturate(-dot(normal, SunData[2].xyz));
	output.color = saturate(float4((GIColor.rgb * SkyFrom(normal) + Lightning(normal)) * LAMPS_KEEP(baked.b),
	                               SunOnGround(input.sun, baked.g, cosine) * CloudsOver(input.position)));
	WRITE_DEPTH(output, input.uv.z);
	return output;
}

PixelOut LightFillPixel(LightVertex input)
{
	PixelOut output = (PixelOut)0;
	output.color = saturate(LightFill);
	WRITE_DEPTH(output, input.uv.z);
	return output;
}

// ---- passes 1 and 13: a lamp, added to the light -------------------------------------------------------

struct LampVertex
{
	float4 clip : POSITION;
	float4 position : TEXCOORD0;                // w: depth
	float3 normal : TEXCOORD1;
};

LampVertex LampPassVertex(VertexIn input)
{
	LampVertex output;
	Ground ground = PlaceGround(input);
	output.clip = ground.clip;
	output.position = float4(ground.position, ground.clip.w + 1.0);
	output.normal = input.normal * 2.0 - 1.0;
	return output;
}

PixelOut LampPassPixel(LampVertex input)
{
	PixelOut output = (PixelOut)0;
	float3 toLight = PointLamp.pos - input.position.xyz;
	float strength = saturate(dot(normalize(input.normal), normalize(toLight)))
	               * PointFalloff(toLight, PointLamp.attSqrInv);
	output.color = float4(LampOnSnow(PointLamp.col * strength, input.position.xyz), 0.0);
	WRITE_DEPTH(output, input.position.w);
	return output;
}

struct GroundLit
{
	float3 sky, sun;
	float3 onSnow;                              // as in OpenSurface
	float open;
};

// In the light of the buffer.
GroundLit LitBy(float4 light)
{
	GroundLit lit;
	lit.sky = light.rgb;
	lit.sun = SunColor.rgb * (2.0 * light.a);
	lit.onSnow = lit.sun * GROUND_SNOW_SUN;
	lit.open = OpenGround(light.rgb);
	return lit;
}

// The lamps come here and not into the buffer, which ends at white.
GroundLit LitAt(float4 light, float3 position, float3 normal)
{
	GroundLit lit = LitBy(light);
	#if OPENBF2_LAMPS
		lit.sky = bf2_lampsRound(position, normal, normalize(CameraPos.xyz - position), lit.sky, LAMPS_SHARE, ColorSampler);
		lit.sky += bf2_lamps(position, normal, 0.0, 1.0, 0.0, 1.0, LAMPS_OF_MAPPED);
	#endif
	return lit;
}

// The ground with the water and the snow on it. Each pass adds its `share` of the same answer; `grain` is what its own texture shows
// here, 1 in the middle. `covered`: by the snow.
float3 GroundIn(float3 paint, GroundLit lit, float3 position, float3 normal, float3 bent, DropPlace place, float grain, float share,
                uniform bool close, out float covered)
{
	OpenSurface s;
	s.paint = paint;
	s.sky = lit.sky;
	s.sun = lit.sun;
	s.position = position;
	s.smooth = normal;
	s.normal = bent;
	s.view = normalize(CameraPos.xyz - position);
	s.toSun = TowardsSun();
	s.height = saturate(grain * 0.9 - 0.4);
	s.drinks = 1.0;
	s.counts = share;
	s.open = lit.open;
	s.onSnow = lit.onSnow;
	s.place = place;
	return WeatheredOpen(s, close, covered);
}

// ---- pass 3: colours with the distant detail ------------------------------------------------------------

struct FarVertex
{
	float4 clip : POSITION;
	float4 position : TEXCOORD0;                // w: depth
	float3 normal : TEXCOORD1;
	float4 uv : TEXCOORD2;                      // xy: colours, zw: chart
	float4 light : TEXCOORD3;
	float2 top : TEXCOORD4;
	float4 sides : TEXCOORD5;                   // xy: along x, zw: along z
};

FarVertex FarPassVertex(VertexIn input)
{
	FarVertex output;
	Ground ground = PlaceGround(input);
	output.clip = ground.clip;
	output.position = float4(ground.position, ground.clip.w + 1.0);
	output.normal = input.normal * 2.0 - 1.0;
	float3 along = float3(input.place.x, ground.position.y, input.place.y) * TexScale.xyz;
	output.uv = float4(PatchUv(input.place.xy), along.xz * DetailTex.x + DetailTex.y);
	output.light = LightBufferUv(ground.clip);
	output.top = along.xz * FarTexTiling.z;
	output.sides = float4(along.zy, along.xy) * FarTexTiling.xyxy + float2(0.0, FarTexTiling.w).xyxy;
	return output;
}

// The light on the ground, from the buffer: sky and lamps, sun in a. In a thermal sight it has no shadows.
float4 GroundLight(float4 uv)
{
	float4 light = tex2Dproj(LightSampler, uv);
	#if OPENBF2_THERMAL
		if (ThermalSight())
			light.a = 1.0;
	#endif
	return light;
}

float3 GroundColor(float2 uv)
{
	float3 color = tex2D(ColorSampler, uv).rgb;
	#if OPENBF2_THERMAL
		if (ThermalSight())
			color = 1.0 / 3.0;
	#endif
	return color;
}

// The coarse grain seen from afar, 1 where there is none.
float FarGrain(float3 facing, float2 top, float4 sides, float2 amount)
{
	float3 above = tex2D(FarSampler, top).rgb;
	float across = dot(facing, float3(tex2D(FarSampler, sides.xy).g, above.r, tex2D(FarSampler, sides.zw).g));
	return lerp(1.0, above.b * 2.0, amount.x) * lerp(1.0, across * 2.0, amount.y);
}

PixelOut FarPassPixel(FarVertex input)
{
	PixelOut output = (PixelOut)0;
	float3 amount = tex2D(FarChartSampler, input.uv.zw).rgb;
	float grain = FarGrain(Facing(normalize(input.normal)), input.top, input.sides, amount.rb);
	float3 normal = normalize(input.normal);
	float covered;
	float3 color = GroundIn(GroundColor(input.uv.xy) * (grain * 2.0), LitAt(GroundLight(input.light), input.position.xyz, normal), input.position.xyz, normal, normal,
	                        PlaceDrops(input.position.xyz), grain, 1.0, false, covered);
	color = lerp(color, TerrainWaterColor.rgb, UnderWater(input.position.y));
	output.color = float4(ThroughAir(color, AirDepth(input.position.xyz - CameraPos.xyz, input.position.w), input.position.xyz), 1.0);
	WRITE_DEPTH(output, input.position.w);
	return output;
}

// ---- passes 4, 5 and 11: one near detail layer, added over the others -----------------------------------

struct NearVertex
{
	float4 clip : POSITION;
	float4 position : TEXCOORD0;                // w: depth
	float4 normal : TEXCOORD1;                  // w: how far the near detail has faded
	float4 uv : TEXCOORD2;
	float4 light : TEXCOORD3;
	float4 top : TEXCOORD4;                     // xy: near, zw: far
	float4 sideX : TEXCOORD5;
	float4 sideZ : TEXCOORD6;
};

NearVertex NearPassVertex(VertexIn input)
{
	NearVertex output;
	Ground ground = PlaceGround(input);
	output.clip = ground.clip;
	output.position = float4(ground.position, ground.clip.w + 1.0);
	output.normal = float4(input.normal * 2.0 - 1.0, ground.blend);
	float3 along = float3(input.place.x, ground.position.y, input.place.y) * TexScale.xyz;
	output.uv = float4(along.xz * ColorLightTex.x + ColorLightTex.y, along.xz * DetailTex.x + DetailTex.y);
	output.light = LightBufferUv(ground.clip);
	output.top = float4(along.xz * NearTexTiling.z, along.xz * FarTexTiling.z);
	output.sideX = float4(along.zy * NearTexTiling.xy + float2(0.0, NearTexTiling.w),
	                      along.zy * FarTexTiling.xy + float2(0.0, FarTexTiling.w));
	output.sideZ = float4(along.xy * NearTexTiling.xy + float2(0.0, NearTexTiling.w),
	                      along.xy * FarTexTiling.xy + float2(0.0, FarTexTiling.w));
	return output;
}

PixelOut NearPass(NearVertex input, uniform bool steep, uniform bool mirror)
{
	PixelOut output = (PixelOut)0;
	float share = dot(tex2D(ChartSampler, input.uv.zw).rgb, ComponentSelector);
	float faded = input.normal.w;
	float3 facing = Facing(normalize(input.normal.xyz));
	float3 amount = tex2D(FarChartSampler, input.uv.zw).rgb;
	float grain = FarGrain(facing, input.top.zw, float4(input.sideX.zw, input.sideZ.zw),
	                       float2(amount.r * saturate(faded * 0.5 + 0.5), amount.b));

	float4 top = tex2D(TopSampler, input.top.xy);
	float3 detail = top.rgb;
	if (steep)
		detail = top.rgb * facing.y + tex2D(SideSampler, input.sideX.xy).rgb * facing.x
		       + tex2D(SideSampler, input.sideZ.xy).rgb * facing.z;
	detail = lerp(detail * grain * 2.0, grain, faded);

	float3 normal = normalize(input.normal.xyz);
	float seen = dot(detail, float3(0.3, 0.55, 0.15));
	float3 bent = BentBy(seen * 0.012, input.position.xyz, normal);
	// (With the mirror there is no sampler left for what is seen of the snow from near.)
	float covered;
	float3 color = GroundIn(GroundColor(input.uv.xy) * detail * 2.0, LitAt(GroundLight(input.light), input.position.xyz, bent), input.position.xyz, normal, bent,
	                        PlaceDrops(input.position.xyz), seen, share, !mirror, covered);
	float3 fromEye = input.position.xyz - CameraPos.xyz;
	if (mirror)
	{
		float3 ray = reflect(normalize(fromEye), float3(0.0, 1.0, 0.0));
		color = lerp(color, texCUBE(MirrorSampler, ray).rgb, top.a * (1.0 - faded) * (1.0 - covered));
	}
	output.color = float4(ThroughAir(color, AirDepth(fromEye, input.position.w), input.position.xyz) * share, share);
	WRITE_DEPTH(output, input.position.w);
	return output;
}

PixelOut NearFlatPixel(NearVertex input) { return NearPass(input, false, false); }
PixelOut NearSteepPixel(NearVertex input) { return NearPass(input, true, false); }
PixelOut NearMirrorPixel(NearVertex input) { return NearPass(input, false, true); }

// ---- pass 14: the ground seen through water --------------------------------------------------------------

struct WaterVertex
{
	float4 clip : POSITION;
	float4 position : TEXCOORD0;                // w: depth
};

WaterVertex WaterPassVertex(VertexIn input)
{
	WaterVertex output;
	Ground ground = PlaceGround(input);
	output.clip = ground.clip;
	output.position = float4(ground.position, ground.clip.w + 1.0);
	return output;
}

PixelOut WaterPassPixel(WaterVertex input)
{
	PixelOut output = (PixelOut)0;
	output.color = float4(ThroughAir(TerrainWaterColor.rgb, AirDepth(input.position.xyz - CameraPos.xyz, input.position.w), input.position.xyz),
	                      UnderWater(input.position.y));
	WRITE_DEPTH(output, input.position.w);
	return output;
}

// ---- the ground around the playing field ------------------------------------------------------------------

struct AroundIn
{
	float2 place : POSITION0;
	float4 height : POSITION1;
	float2 uv : TEXCOORD0;
	float3 normal : NORMAL;
};

struct AroundVertex
{
	float4 clip : POSITION;
	float4 position : TEXCOORD0;                // w: depth
	float3 normal : TEXCOORD1;
	float4 uv : TEXCOORD2;
	float2 top : TEXCOORD3;
	float4 sides : TEXCOORD4;
};

AroundVertex AroundPassVertex(AroundIn input)
{
	AroundVertex output;
	float4 world;
	world.xz = mul(float4(input.place, 0.0, 1.0), STTransXZ).xy;
	world.yw = input.height.xw * STScaleTransY.xy + STScaleTransY.zw;
	output.clip = mul(world, ViewProj);
	output.position = float4(world.xyz, output.clip.w + 1.0);
	output.normal = input.normal;
	float3 along = float3(world.x, -input.height.x, world.z) * STTexScale.xyz;
	output.uv = float4(input.uv * STColorLightTex.x + STColorLightTex.y, input.uv * STLowDetailTex.x + STLowDetailTex.y);
	output.top = along.xz * STFarTexTiling.z;
	output.sides = float4(along.zy, along.xy) * STFarTexTiling.xyxy + float2(0.0, STFarTexTiling.w).xyxy;
	return output;
}

PixelOut AroundPassPixel(AroundVertex input)
{
	PixelOut output = (PixelOut)0;
	float3 amount = tex2D(FarChartSampler, input.uv.zw).rgb;
	float grain = FarGrain(Facing(normalize(input.normal)), input.top, input.sides,
	                       float2(saturate(amount.r + amount.g), amount.b));
	float3 normal = normalize(input.normal);
	// The light of a clear day is painted into it: what the clouds leave of that. Snow has the light of the playing field.
	float left = CloudsOver(input.position.xyz), covered;
	float3 lightning = Lightning(normal);
	GroundLit lit;
	lit.sky = DayLeft(left) + lightning;
	lit.sun = 0.0;
	lit.onSnow = SunColor.rgb * (2.0 * GROUND_SNOW_SUN * left * saturate(dot(normal, TowardsSun())));
	lit.open = OpenGround(GIColor.rgb * SkyFrom(normal) + lightning);
	float3 color = GroundIn(GroundColor(input.uv.xy) * grain, lit, input.position.xyz, normal, normal, PlaceDrops(input.position.xyz),
	                        grain, 1.0, false, covered);
	#if OPENBF2_THERMAL
		if (GIColor.r < 0.01)
			color.rb = 0.0;                     // night vision
	#endif
	output.color = float4(ThroughAir(color, AirDepth(input.position.xyz - CameraPos.xyz, input.position.w), input.position.xyz), 1.0);
	WRITE_DEPTH(output, input.position.w);
	return output;
}

// ---- the passes, by number --------------------------------------------------------------------------------

#define OPAQUE_PASS(WRITE, COMPARE) \
	CullMode = CW; \
	ZEnable = TRUE; \
	ZWriteEnable = WRITE; \
	ZFunc = COMPARE; \
	AlphaBlendEnable = FALSE; \
	AlphaTestEnable = FALSE;

#define ADDED_PASS \
	CullMode = CW; \
	ZEnable = TRUE; \
	ZWriteEnable = FALSE; \
	ZFunc = LESSEQUAL; \
	AlphaBlendEnable = TRUE; \
	SrcBlend = ONE; \
	DestBlend = ONE;

#define WATER_PASS \
	CullMode = CW; \
	ZEnable = TRUE; \
	ZWriteEnable = FALSE; \
	ZFunc = LESSEQUAL; \
	AlphaBlendEnable = TRUE; \
	SrcBlend = SRCALPHA; \
	DestBlend = INVSRCALPHA;

#if HIGHTERRAIN || MIDTERRAIN
technique Hi_Terrain
{
	pass P0  { OPAQUE_PASS(TRUE, LESS) VertexShader = compile vs_3_0 LightPassVertex(); PixelShader = compile ps_3_0 LightPassPixel(); }
	pass P1  { ADDED_PASS VertexShader = compile vs_3_0 LampPassVertex(); PixelShader = compile ps_3_0 LampPassPixel(); }
	pass P2  { }
	pass P3  { OPAQUE_PASS(FALSE, LESSEQUAL) VertexShader = compile vs_3_0 FarPassVertex(); PixelShader = compile ps_3_0 FarPassPixel(); }
	pass P4
	{
		ADDED_PASS
		AlphaTestEnable = TRUE;
		AlphaFunc = GREATER;
		AlphaRef = 0;
		VertexShader = compile vs_3_0 NearPassVertex();
		PixelShader = compile ps_3_0 NearFlatPixel();
	}
	pass P5  { ADDED_PASS VertexShader = compile vs_3_0 NearPassVertex(); PixelShader = compile ps_3_0 NearSteepPixel(); }
	pass P6  { }
	pass P7  { }
	pass P8  { }
	pass P9  { }
	pass P10 { }
	pass P11
	{
		ADDED_PASS
		AlphaTestEnable = TRUE;
		AlphaFunc = GREATER;
		AlphaRef = 0;
		VertexShader = compile vs_3_0 NearPassVertex();
		PixelShader = compile ps_3_0 NearMirrorPixel();
	}
	pass P12 { }
	pass P13 { ADDED_PASS VertexShader = compile vs_3_0 LampPassVertex(); PixelShader = compile ps_3_0 LampPassPixel(); }
	pass P14
	{
		WATER_PASS
		AlphaTestEnable = TRUE;
		AlphaFunc = GREATER;
		AlphaRef = 15;
		VertexShader = compile vs_3_0 WaterPassVertex();
		PixelShader = compile ps_3_0 WaterPassPixel();
	}
	pass P15 { OPAQUE_PASS(TRUE, LESS) VertexShader = compile vs_3_0 LightPassVertex(); PixelShader = compile ps_3_0 LightFillPixel(); }
}
#else
technique Low_Terrain
{
	pass P0  { OPAQUE_PASS(TRUE, LESSEQUAL) VertexShader = compile vs_3_0 LightPassVertex(); PixelShader = compile ps_3_0 LightPassPixel(); }
	pass P1  { ADDED_PASS VertexShader = compile vs_3_0 LampPassVertex(); PixelShader = compile ps_3_0 LampPassPixel(); }
	pass P2  { }
	pass P3  { OPAQUE_PASS(FALSE, LESSEQUAL) VertexShader = compile vs_3_0 FarPassVertex(); PixelShader = compile ps_3_0 FarPassPixel(); }
	pass P4  { }
	pass P5  { }
	pass P6  { }
	pass P7  { }
	pass P8  { }
	pass P9  { }
	pass P10 { }
	pass P11 { }
	pass P12 { }
	pass P13 { ADDED_PASS VertexShader = compile vs_3_0 LampPassVertex(); PixelShader = compile ps_3_0 LampPassPixel(); }
	pass P14 { WATER_PASS VertexShader = compile vs_3_0 WaterPassVertex(); PixelShader = compile ps_3_0 WaterPassPixel(); }
	pass P15 { OPAQUE_PASS(TRUE, LESS) VertexShader = compile vs_3_0 LightPassVertex(); PixelShader = compile ps_3_0 LightFillPixel(); }
}
#endif

technique Shared_SurroundingTerrain
{
	pass P0 { OPAQUE_PASS(TRUE, LESSEQUAL) VertexShader = compile vs_3_0 AroundPassVertex(); PixelShader = compile ps_3_0 AroundPassPixel(); }
}
