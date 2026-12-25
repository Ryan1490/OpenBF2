// OpenBF2 engine shaders: what the HUD does to the whole picture. docs/hud-extended.md
//
// HudSoft: a small picture, out of focus. HudScene: the world after a hit, or behind a wet visor. HudPlate: a sheet of glass behind a part of the HUD.
// HudLook: all of the HUD as one picture over the world, with a glow, a shadow, fringes of colour and the bend of a visor.
// A mod that wants others brings its own file of this name in its openbf2_shaders.zip.

#include "shaders/openbf2_scenedepth.fxh"

float4 HudSize : HudSize;           // one pixel of what is read, across and down; the shape of the screen; the time
float4 HudStep : HudStep;           // from one point of the smoothing to the next
float4 HudBlow : HudBlow;           // out of focus, grey, heat, dark corners
float4 HudTint : HudTint;           // a colour, and how much of it
float4 HudVisor : HudVisor;         // drops, dust
float4 HudPlace : HudPlace;         // of a plate on the screen: left, top, right, foot
float4 HudShape : HudShape;         // its corners in heights of the screen, how strong, how much darker, its border
float4 HudGlass : HudGlass;         // curve, glow, fringe, shadow

texture HudPicture : HudPicture;
sampler Picture = sampler_state
{
	Texture = (HudPicture);
	MinFilter = LINEAR;
	MagFilter = LINEAR;
	MipFilter = NONE;
	AddressU = CLAMP;
	AddressV = CLAMP;
};

texture HudBlurred : HudBlurred;
sampler Blurred = sampler_state
{
	Texture = (HudBlurred);
	MinFilter = LINEAR;
	MagFilter = LINEAR;
	MipFilter = NONE;
	AddressU = CLAMP;
	AddressV = CLAMP;
};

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
	output.at = place * float2(0.5, -0.5) + 0.5 + 0.5 * HudSize.xy;
	return output;
}

ScreenVertex PlateScreen(float3 corner : POSITION)
{
	ScreenVertex output;
	float2 at = lerp(HudPlace.xy, HudPlace.zw, corner.xy * float2(0.5, -0.5) + 0.5);
	output.clip = float4(at * float2(2.0, -2.0) + float2(-1.0, 1.0), 0.0, 1.0);
	output.at = at + 0.5 * HudSize.xy;
	return output;
}

float Chance(float2 cell)
{
	return frac(sin(dot(cell, float2(127.1, 311.7))) * 43758.5453);
}

float4 SoftPixel(float2 at : TEXCOORD0) : COLOR
{
	float4 sum = tex2D(Picture, at) * 0.227027;
	sum += (tex2D(Picture, at + HudStep.xy * 1.3846) + tex2D(Picture, at - HudStep.xy * 1.3846)) * 0.316216;
	sum += (tex2D(Picture, at + HudStep.xy * 3.2308) + tex2D(Picture, at - HudStep.xy * 3.2308)) * 0.070270;
	return sum;
}

float4 ScenePixel(float2 at : TEXCOORD0) : COLOR
{
	float time = HudSize.w;
	float2 from = at;

	// Air that trembles over something hot, most of it below.
	float hot = HudBlow.z * (0.35 + 0.65 * at.y);
	from.x += hot * (0.0060 * sin(at.y * 70.0 - time * 11.0) + 0.0032 * sin(at.y * 147.0 - time * 17.0 + at.x * 12.0));
	from.y += hot * 0.0024 * sin(at.x * 45.0 + time * 9.0);

	// Drops on the visor: each bends what is behind it, and those that are heavy enough run down.
	float2 bend = 0.0;
	float shine = 0.0;
	for (int layer = 0; layer < 3; layer++)
	{
		float size = 9.0 + 7.0 * layer;
		float2 grid = float2(at.x * HudSize.z, at.y) * size + float2(layer * 3.7, 0.0);
		float runs = Chance(float2(floor(grid.x), layer * 17.0));
		grid.y -= time * (0.05 + 0.35 * runs * runs) * (layer < 2 ? 1.0 : 0.0);
		float2 cell = floor(grid);
		float there = Chance(cell + layer * 31.0);
		float2 middle = 0.3 + 0.4 * float2(Chance(cell + 3.1), Chance(cell + 7.7));
		float2 way = grid - cell - middle;
		float large = 0.05 + 0.17 * Chance(cell + 5.3);
		float inside = saturate(1.0 - length(way * float2(1.0, 0.8)) / large) * step(there, HudVisor.x * 0.75);
		bend -= way * inside * 0.9 / size;
		shine += inside * saturate(0.35 - 3.0 * (way.x + way.y)) * 0.35;
	}
	from += bend / float2(HudSize.z, 1.0);

	float3 colour = lerp(tex2D(Picture, from).rgb, tex2D(Blurred, from).rgb, saturate(HudBlow.x * 1.4));
	colour += shine * HudVisor.x;

	// Dust: dull spots, and a veil over all of it.
	float2 spots = float2(at.x * HudSize.z, at.y) * 34.0;
	float2 spot = floor(spots);
	float dull = saturate(1.0 - length(spots - spot - 0.5) * (2.2 + 3.0 * Chance(spot + 1.9))) * step(Chance(spot), HudVisor.y * 0.5);
	colour = lerp(colour, float3(0.62, 0.56, 0.45), HudVisor.y * (0.10 + 0.55 * dull));

	float light = dot(colour, float3(0.299, 0.587, 0.114));
	colour = lerp(colour, light, HudBlow.y);
	float2 out_ = (at - 0.5) * 2.0;
	float corner = dot(out_, out_) * 0.5;
	colour *= 1.0 - HudBlow.w * saturate(corner * 1.15 - 0.1);
	colour += HudBlow.z * float3(0.55, 0.24, 0.05) * saturate(at.y * 1.5 - 0.95 + 0.12 * sin(at.x * 21.0 + time * 7.0)) ;
	colour = lerp(colour, HudTint.rgb, HudTint.a);
	return float4(colour, 1.0);
}

float4 PlatePixel(float2 at : TEXCOORD0) : COLOR
{
	// How far it is to the edge of the rounded sheet, in heights of the screen.
	float2 shaped = float2(HudSize.z, 1.0);
	float2 middle = 0.5 * (HudPlace.xy + HudPlace.zw), half_ = 0.5 * (HudPlace.zw - HudPlace.xy) * shaped;
	float2 far = abs((at - middle) * shaped) - half_ + HudShape.x;
	float away = length(max(far, 0.0)) + min(max(far.x, far.y), 0.0) - HudShape.x;
	float pixel = HudSize.y;
	float inside = saturate(0.5 - away / pixel);
	float border = saturate(1.5 - abs(away + pixel) / pixel) * HudShape.w;
	float3 behind = lerp(tex2D(Picture, at).rgb, tex2D(Blurred, at).rgb, saturate(HudShape.y * 1.5));
	float3 colour = lerp(behind, HudTint.rgb, HudShape.z);
	float down = (at.y - HudPlace.y) / max(0.0001, HudPlace.w - HudPlace.y);
	colour += (0.055 * (1.0 - down) + border * (1.0 - 0.6 * down)) * HudShape.y;
	return float4(colour, inside);
}

float4 LookPixel(float2 at : TEXCOORD0) : COLOR
{
	// The picture of the HUD lies on the inside of a visor: its edges are farther away.
	float2 out_ = (at - 0.5) * 2.0;
	float far = dot(out_, out_);
	float2 from = 0.5 + 0.5 * out_ * (1.0 + 0.045 * HudGlass.x * far);
	float2 apart = out_ * far * HudGlass.z * 0.0022;
	float4 middle = tex2D(Picture, from), left = tex2D(Picture, from - apart), right = tex2D(Picture, from + apart);
	float4 colour = float4(left.r, middle.g, right.b, max(middle.a, max(left.a, right.a)));
	float4 soft = tex2D(Blurred, from);
	float2 inside = step(0.0, from) * step(from, 1.0);
	colour *= inside.x * inside.y;
	soft *= inside.x * inside.y;
	colour.rgb += soft.rgb * HudGlass.y * 0.9;
	// A shadow under the light: what is bright behind it does not swallow it.
	float dark = saturate(soft.a * 1.6) * HudGlass.w * 0.55;
	return float4(colour.rgb, 1.0 - (1.0 - colour.a) * (1.0 - dark));
}

#define SCREEN_STATES \
	ZEnable = FALSE; \
	ZWriteEnable = FALSE; \
	AlphaTestEnable = FALSE; \
	StencilEnable = FALSE; \
	FogEnable = FALSE; \
	ScissorTestEnable = FALSE; \
	CullMode = NONE;

technique HudSoft
{
	pass Soft
	{
		SCREEN_STATES
		AlphaBlendEnable = FALSE;
		VertexShader = compile vs_3_0 WholeScreen();
		PixelShader = compile ps_3_0 SoftPixel();
	}
}

technique HudScene
{
	pass Scene
	{
		SCREEN_STATES
		AlphaBlendEnable = FALSE;
		VertexShader = compile vs_3_0 WholeScreen();
		PixelShader = compile ps_3_0 ScenePixel();
	}
}

technique HudPlate
{
	pass Plate
	{
		SCREEN_STATES
		AlphaBlendEnable = TRUE;
		SrcBlend = SRCALPHA;
		DestBlend = INVSRCALPHA;
		VertexShader = compile vs_3_0 PlateScreen();
		PixelShader = compile ps_3_0 PlatePixel();
	}
}

technique HudLook
{
	pass Look
	{
		SCREEN_STATES
		AlphaBlendEnable = TRUE;
		SrcBlend = ONE;
		DestBlend = INVSRCALPHA;
		VertexShader = compile vs_3_0 WholeScreen();
		PixelShader = compile ps_3_0 LookPixel();
	}
}
