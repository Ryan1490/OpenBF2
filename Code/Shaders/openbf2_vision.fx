// OpenBF2 engine shaders: how somebody sees at night and by warmth. docs/visions.md
//
// HeatOfParts, HeatOfBodies: a vehicle and a soldier once more, as warm as they are, onto a picture of their own. VisionNight: amplified light. VisionWarm: warmth alone, white or
// black. VisionFusion: amplified light with the warmth over it. The same with Direct3D 9 and with 12.
// A mod that wants others brings its own file of this name in its openbf2_shaders.zip.

#include "shaders/openbf2_scenedepth.fxh"

float4x4 HeatClip : HeatClip;       // from the world onto the screen
float4x4 HeatWorld : HeatWorld;     // of the body whose bones follow
float4x4 HeatWhole : HeatWhole;     // both in one, as the shaders of the mod get it for a body
float4 HeatHair : HeatHair;         // x: the depth of the projection of Direct3D 9 is a number and this, divided by the distance; less than nothing
float4x3 HeatBones[26] : HeatBones;
float4 HeatUnpack : HeatUnpack;
float4 HeatEye : HeatEye;           // from where he looks; metres at which warmth is lost
float4 HeatOf : HeatOf;             // how warm all of it is
float4 HeatPlace0 : HeatPlace0;     // warmer places: where, how wide
float4 HeatPlace1 : HeatPlace1;
float4 HeatPlace2 : HeatPlace2;
float4 HeatPlace3 : HeatPlace3;
float4 HeatMore : HeatMore;         // and how warm each of them is

float4 VisionSize : VisionSize;     // a pixel, across and down; the shape of the screen; the time
float4 VisionHow : VisionHow;       // 1: warm is black; how much of the change covers it; its way; how weak it is
float4 VisionTint : VisionTint;     // of the night: the colour of its light

texture VisionPicture : VisionPicture;
sampler Picture = sampler_state { Texture = (VisionPicture); MinFilter = LINEAR; MagFilter = LINEAR; MipFilter = NONE; AddressU = CLAMP; AddressV = CLAMP; };
texture VisionBlurred : VisionBlurred;
sampler Blurred = sampler_state { Texture = (VisionBlurred); MinFilter = LINEAR; MagFilter = LINEAR; MipFilter = NONE; AddressU = CLAMP; AddressV = CLAMP; };
texture VisionHeat : VisionHeat;
sampler Heat = sampler_state { Texture = (VisionHeat); MinFilter = LINEAR; MagFilter = LINEAR; MipFilter = NONE; AddressU = CLAMP; AddressV = CLAMP; };

// ---- warmth -------------------------------------------------------------------------------------------

struct PartIn
{
	float4 position : POSITION;
	float4 bones : BLENDINDICES;
};

struct BoneIn
{
	float4 position : POSITION;
	float weight : BLENDWEIGHT;
	float4 bones : BLENDINDICES;
};

struct Shape
{
	float4 clip : POSITION;
	float4 place : TEXCOORD0;           // in the world; w: of the clip space, plus one
};

// `clip` comes about as in the shaders of the mod, by the same matrices in the same order: far off, a number that is rounded otherwise on the way is metres
// of depth. Then a hair nearer, for what still differs, and because a bias of the device does not reach every depth (a depth that a shader writes takes none,
// a reversed one that stands for it neither): three millimetres at the eye, five centimetres from 49 metres on. Thinner than a wall: nobody shall shine
// through one. Tests/heat_depth.cpp
Shape Placed(float3 place, float4 clip)
{
	float metres = max(clip.w, 0.15);                               // a corner may lie behind the eye
	float hair = min(0.003 + 0.001 * metres, 0.05);
	Shape output;
	output.clip = float4(clip.xy, clip.z + HeatHair.x * hair / metres, clip.w);
	output.place = float4(place, clip.w + 1.0 - hair);
	return output;
}

Shape PartVertex(PartIn input)
{
	int4 bones = D3DCOLORtoUBYTE4(input.bones);
	float3 place = mul(input.position * HeatUnpack, HeatBones[bones.x]);
	return Placed(place, mul(float4(place, 1.0), HeatClip));
}

Shape BoneVertex(BoneIn input)
{
	int4 bones = D3DCOLORtoUBYTE4(input.bones);
	float4x3 skin = HeatBones[bones.x] * input.weight + HeatBones[bones.y] * (1.0 - input.weight);
	float4 place = float4(mul(input.position, skin), 1.0);
	return Placed(mul(place, HeatWorld).xyz, mul(place, HeatWhole));
}

float Near(float3 place, float4 spot, float heat)
{
	// The place lies under the metal: as warm to nearly half of its width, and then less and less.
	float inside = saturate((1.0 - length(place - spot.xyz) / max(spot.w, 0.01)) / 0.55);
	return heat * inside * inside * (3.0 - 2.0 * inside);
}

PixelOut HeatPixel(float4 place : TEXCOORD0)
{
	PixelOut output;
	float heat = HeatOf.x;
	heat = max(heat, Near(place.xyz, HeatPlace0, HeatMore.x));
	heat = max(heat, Near(place.xyz, HeatPlace1, HeatMore.y));
	heat = max(heat, Near(place.xyz, HeatPlace2, HeatMore.z));
	heat = max(heat, Near(place.xyz, HeatPlace3, HeatMore.w));
	float metres = length(place.xyz - HeatEye.xyz);
	float there = saturate(1.25 - metres / HeatEye.w);
	output.color = float4(heat * there, there, 0.0, 1.0);
	WRITE_DEPTH(output, place.w);
	return output;
}

// ---- the picture --------------------------------------------------------------------------------------

struct ScreenVertex
{
	float4 clip : POSITION;
	float2 at : TEXCOORD0;
};

ScreenVertex WholeScreen(float3 corner : POSITION)
{
	ScreenVertex output;
	float2 place = corner.xy * WHOLE_SCREEN;
	output.clip = float4(place, 0.0, 1.0);
	output.at = place * float2(0.5, -0.5) + 0.5 + 0.5 * VisionSize.xy;
	return output;
}

float Light(float3 colour)
{
	return dot(colour, float3(0.28, 0.61, 0.11));
}

float Chance(float2 cell)
{
	return frac(sin(dot(cell, float2(127.1, 311.7))) * 43758.5453);
}

// Another grain in each picture; `size` pixels wide.
float Grain(float2 at, float size)
{
	float2 dot_ = floor(at / VisionSize.xy / size);
	return Chance(dot_ + floor(VisionSize.w * 24.0) * float2(3.17, 1.93)) - 0.5;
}

float3 Changed(float3 colour, float2 at)
{
	float2 out_ = (at - 0.5) * float2(VisionSize.z, 1.0);
	float iris = saturate((0.95 * (1.0 - VisionHow.y) - length(out_)) * 14.0 + 1.0);
	float plain = 1.0 - VisionHow.y;
	return colour * (VisionHow.z > 0.5 && VisionHow.z < 1.5 ? (VisionHow.y > 0.001 ? iris : 1.0) : plain);
}

float3 Source(float2 at)
{
	float soft = VisionHow.z > 1.5 ? saturate(VisionHow.y * 1.6) : 0.0;
	return lerp(tex2D(Picture, at).rgb, tex2D(Blurred, at).rgb, soft);
}

float Amplified(float2 at)
{
	// As much gain as the picture leaves room for: nine places of its small copy.
	float mean = 0.0;
	for (int y = 0; y < 3; y++)
		for (int x = 0; x < 3; x++)
			mean += Light(tex2D(Blurred, float2(0.2 + 0.3 * x, 0.2 + 0.3 * y)).rgb);
	mean /= 9.0;
	float gain = clamp(0.95 / (mean + 0.035), 1.4, 16.0);
	float light = 1.0 - exp(-Light(Source(at)) * gain);
	float around = Light(tex2D(Blurred, at).rgb);
	light += saturate(around * gain * 0.5 - 0.95) * 0.55;               // a lamp blinds it, with a halo
	light += Grain(at, 1.6) * (0.10 + 0.018 * gain) * (1.0 - 0.6 * saturate(light)) * (1.0 + 2.5 * VisionHow.w);
	return saturate(light);
}

float Warm(float2 at)
{
	float3 colour = Source(at);
	float light = Light(colour);
	// What is not warm by itself: the sky is cold, the ground keeps some of the day.
	float cold = 0.13 + 0.42 * pow(saturate(light), 0.75) - 0.20 * saturate(colour.b * 1.35 - colour.r - 0.10);
	// A fire is brighter than the picture has room for, yellow to red. Wood and sand in the sun are not: they have more blue; nor is red paint, with less green.
	float fire = saturate((colour.r - 0.90) * 12.0) * saturate((colour.r - colour.b - 0.40) * 4.5) * saturate((colour.g - 0.22) * 6.0);
	float4 heat = tex2D(Heat, at);
	// Of what is warm its shape stays to be seen: what looks to the light is a little warmer than the rest of it.
	float warm = lerp(cold, (0.28 + 0.68 * heat.r) * (0.80 + 0.40 * saturate(light * 1.6)), heat.g * step(0.004, heat.r + heat.g));
	warm = max(warm, 0.96 * fire);
	float row = Chance(float2(floor(at.y / VisionSize.y / 2.0), floor(VisionSize.w * 24.0))) - 0.5;
	warm += Grain(at, 2.0) * (0.055 + 0.30 * VisionHow.w) + row * (0.018 + 0.22 * VisionHow.w);
	return saturate(warm);
}

float4 NightPixel(float2 at : TEXCOORD0) : COLOR
{
	float light = Amplified(at);
	float2 out_ = (at - 0.5) * float2(VisionSize.z, 1.0);
	float tube = 1.0 - 0.72 * smoothstep(0.42, 0.98, length(out_ * float2(0.72, 1.0)));
	float3 colour = lerp(light * VisionTint.rgb, light * light, 0.18);
	return float4(Changed(colour * tube, at), 1.0);
}

float4 WarmPixel(float2 at : TEXCOORD0) : COLOR
{
	float warm = Warm(at);
	warm = lerp(warm, 1.0 - warm * 0.96, VisionHow.x);
	return float4(Changed(warm * float3(0.95, 0.985, 1.0), at), 1.0);
}

// As by day, while one picture goes over into the other.
float4 PlainPixel(float2 at : TEXCOORD0) : COLOR
{
	return float4(Changed(Source(at), at), 1.0);
}

float4 FusionPixel(float2 at : TEXCOORD0) : COLOR
{
	float light = Amplified(at);
	float4 heat = tex2D(Heat, at);
	float3 colour = lerp(light * float3(0.62, 0.86, 0.94), light * light, 0.2) * 0.78;
	float3 glows = float3(1.0, 0.42 + 0.5 * heat.r, 0.10 + 0.55 * heat.r * heat.r) * (0.72 + 0.36 * light);
	colour = lerp(colour, glows, saturate(heat.r * 1.25));
	return float4(Changed(colour, at), 1.0);
}

#define HEAT_STATES \
	ZEnable = TRUE; \
	ZWriteEnable = FALSE; \
	ZFunc = LESSEQUAL; \
	AlphaTestEnable = FALSE; \
	AlphaBlendEnable = FALSE; \
	StencilEnable = FALSE; \
	FogEnable = FALSE; \
	ColorWriteEnable = 0xF; \
	CullMode = NONE;

#define SCREEN_STATES \
	ZEnable = FALSE; \
	ZWriteEnable = FALSE; \
	AlphaTestEnable = FALSE; \
	AlphaBlendEnable = FALSE; \
	StencilEnable = FALSE; \
	FogEnable = FALSE; \
	ScissorTestEnable = FALSE; \
	CullMode = NONE;

technique HeatOfParts
{
	pass Parts
	{
		HEAT_STATES
		VertexShader = compile vs_3_0 PartVertex();
		PixelShader = compile ps_3_0 HeatPixel();
	}
}

technique HeatOfBodies
{
	pass Bones
	{
		HEAT_STATES
		VertexShader = compile vs_3_0 BoneVertex();
		PixelShader = compile ps_3_0 HeatPixel();
	}
}

technique VisionNight
{
	pass Night
	{
		SCREEN_STATES
		VertexShader = compile vs_3_0 WholeScreen();
		PixelShader = compile ps_3_0 NightPixel();
	}
}

technique VisionWarm
{
	pass Warm
	{
		SCREEN_STATES
		VertexShader = compile vs_3_0 WholeScreen();
		PixelShader = compile ps_3_0 WarmPixel();
	}
}

technique VisionPlain
{
	pass Plain
	{
		SCREEN_STATES
		VertexShader = compile vs_3_0 WholeScreen();
		PixelShader = compile ps_3_0 PlainPixel();
	}
}

technique VisionFusion
{
	pass Fusion
	{
		SCREEN_STATES
		VertexShader = compile vs_3_0 WholeScreen();
		PixelShader = compile ps_3_0 FusionPixel();
	}
}
