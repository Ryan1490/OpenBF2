// OpenBF2 engine shaders: what a bomb close by and rounds that pass do to what he sees. docs/stun.md, docs/suppression.md
//
// FeelMix: the picture, out of focus towards its edge, seen twice, without its colours, and what the last pictures have left in it. It is kept for the next one.
// FeelShow: that, with a flash over it. The same with Direct3D 9 and with 12.
// A mod that wants others brings its own file of this name in its openbf2_shaders.zip.

#include "shaders/openbf2_scenedepth.fxh"

float4 FeelSize : FeelSize;         // a pixel, across and down; the shape of the screen
float4 FeelStun : FeelStun;         // how much of the last picture stays; blur; how far the two are apart, of the height; grey
float4 FeelFear : FeelFear;         // how pressed he is, 0 to 1; the flash; how dark it gets from the edge inwards, and all of it (docs/death-camera.md)

texture FeelPicture : FeelPicture;
sampler Picture = sampler_state { Texture = (FeelPicture); MinFilter = LINEAR; MagFilter = LINEAR; MipFilter = NONE; AddressU = CLAMP; AddressV = CLAMP; };
texture FeelBlurred : FeelBlurred;
sampler Blurred = sampler_state { Texture = (FeelBlurred); MinFilter = LINEAR; MagFilter = LINEAR; MipFilter = NONE; AddressU = CLAMP; AddressV = CLAMP; };
texture FeelBefore : FeelBefore;
sampler Before = sampler_state { Texture = (FeelBefore); MinFilter = POINT; MagFilter = POINT; MipFilter = NONE; AddressU = CLAMP; AddressV = CLAMP; };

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
	output.at = place * float2(0.5, -0.5) + 0.5 + 0.5 * FeelSize.xy;
	return output;
}

float3 Eyes(sampler from, float2 at, float2 apart)
{
	return 0.5 * (tex2D(from, at - apart).rgb + tex2D(from, at + apart).rgb);
}

float4 MixPixel(float2 at : TEXCOORD0) : COLOR
{
	float2 apart = float2(FeelStun.z / FeelSize.z, 0.25 * FeelStun.z);
	float3 sharp = Eyes(Picture, at, apart), soft = Eyes(Blurred, at, apart);

	// Out from the middle: 1 at the middle of an edge, 1.41 in a corner. An ellipse, as wide as the screen.
	float out_ = length((at - 0.5) * 2.0);
	float dazed = FeelStun.y * (0.45 + 0.55 * smoothstep(0.15, 1.1, out_));
	// The middle that stays sharp: from beyond the corners to a third of the screen. Outside of it all is soft from half of the fear on.
	float edge = lerp(1.45, 0.34, FeelFear.x);
	float outside = smoothstep(edge, edge + 0.5, out_) * saturate(FeelFear.x * 2.0);
	float3 colour = lerp(sharp, soft, saturate(max(dazed, 0.95 * outside)));
	colour *= 1.0 - 0.38 * outside * FeelFear.x;

	colour = lerp(colour, dot(colour, float3(0.28, 0.61, 0.11)).xxx, FeelStun.w);
	// His eyes close: the edge first, and at last only a dim middle is left.
	float lids = lerp(1.6, 0.15, FeelFear.z);
	colour *= 1.0 - FeelFear.z * smoothstep(lids, lids + 0.9, out_);
	colour *= (1.0 - 0.35 * FeelFear.z) * (1.0 - FeelFear.w);
	return float4(lerp(colour, tex2D(Before, at).rgb, FeelStun.x), 1.0);
}

float4 ShowPixel(float2 at : TEXCOORD0) : COLOR
{
	float3 colour = tex2D(Picture, at).rgb;
	return float4(lerp(colour, float3(1.0, 0.98, 0.94), FeelFear.y), 1.0);
}

#define SCREEN_STATES \
	ZEnable = FALSE; \
	ZWriteEnable = FALSE; \
	AlphaTestEnable = FALSE; \
	AlphaBlendEnable = FALSE; \
	StencilEnable = FALSE; \
	FogEnable = FALSE; \
	ScissorTestEnable = FALSE; \
	CullMode = NONE;

technique FeelMix
{
	pass Mix
	{
		SCREEN_STATES
		VertexShader = compile vs_3_0 WholeScreen();
		PixelShader = compile ps_3_0 MixPixel();
	}
}

technique FeelShow
{
	pass Show
	{
		SCREEN_STATES
		VertexShader = compile vs_3_0 WholeScreen();
		PixelShader = compile ps_3_0 ShowPixel();
	}
}
