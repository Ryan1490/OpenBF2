// OpenBF2 engine shaders: hot air and the front of a blast (fx.haze). The picture so far is drawn over itself, each point from where the haze before it moves it. Direct3D 12.
// docs/effects.md. How far: PictureHaze in openbf2_particles.fx.

#include "shaders/openbf2_scenedepth.fxh"

float4 HazeDepth : HazeDepth;               // metres = y / (depth - x); a pixel of the picture

texture SceneDepth : SceneDepth;
texture ScenePicture : ScenePicture;
texture HazeBends : HazeBends;
sampler HazeDepthMap = sampler_state { Texture = <SceneDepth>; MinFilter = POINT; MagFilter = POINT; MipFilter = NONE; AddressU = CLAMP; AddressV = CLAMP; };
sampler HazeSceneMap = sampler_state { Texture = <ScenePicture>; MinFilter = LINEAR; MagFilter = LINEAR; MipFilter = NONE; AddressU = CLAMP; AddressV = CLAMP; };
sampler HazeBendsMap = sampler_state { Texture = <HazeBends>; MinFilter = LINEAR; MagFilter = LINEAR; MipFilter = NONE; AddressU = CLAMP; AddressV = CLAMP; };

struct HazeVertex { float4 clip : POSITION; float2 at : TEXCOORD0; };

HazeVertex HazeScreen(float3 corner : POSITION)
{
	HazeVertex output;
	float2 place = corner.xy * WHOLE_SCREEN;
	output.clip = float4(place, 0.0, 1.0);
	output.at = place * float2(0.5, -0.5) + 0.5 + 0.5 * HazeDepth.zw;
	return output;
}

float HazeMetres(float2 at) { return HazeDepth.y / (ProjectedDepth(tex2Dlod(HazeDepthMap, float4(at, 0, 0)).x, HazeDepth.xy) - HazeDepth.x); }

float4 HazePixel(float2 at : TEXCOORD0) : COLOR0
{
	float2 bend = tex2D(HazeBendsMap, at).xy;
	clip(dot(bend, bend) - 0.0000001);
	// Something that stands before the hot air is not drawn into it.
	float here = HazeMetres(at), there = HazeMetres(at + bend);
	bend *= there < here * 0.7 - 0.5 ? 0.0 : 1.0;
	return float4(tex2Dlod(HazeSceneMap, float4(at + bend, 0, 0)).rgb, 1.0);
}

technique HazeApply
{
	pass P0
	{
		CullMode = NONE;
		ZEnable = FALSE;
		ZWriteEnable = FALSE;
		AlphaTestEnable = FALSE;
		AlphaBlendEnable = FALSE;
		StencilEnable = FALSE;
		FogEnable = FALSE;
		ColorWriteEnable = RED | GREEN | BLUE;
		VertexShader = compile vs_3_0 HazeScreen();
		PixelShader = compile ps_3_0 HazePixel();
	}
}
