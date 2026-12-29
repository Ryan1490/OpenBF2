// OpenBF2 engine shaders: what the HUD does to the whole picture. docs/hud-extended.md
//
// HudSoft: a small picture, out of focus. HudScene: the world after a hit; HudWetScene: the same behind a wet or dusty visor. HudPlate: a sheet of glass behind a part of the HUD.
// HudLook: all of the HUD as one picture over the world, with a glow, a shadow, fringes of colour and the bend of a visor.
// HudDisplay: a screen that stands in the world. docs/screens.md
// HudCopy: a picture of the mod as it is, for a cockpit of which only a part is drawn by the HUD.
// HudFeed: what a camera shows, on the page of the commander and on a screen in the world. docs/cameras.md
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
float4 HudCorner0 : HudCorner0;     // of a screen in the world: left top, right top, left foot, right foot
float4 HudCorner1 : HudCorner1;
float4 HudCorner2 : HudCorner2;
float4 HudCorner3 : HudCorner3;
float4 HudClip0 : HudClip0;         // from the world onto the screen of the player, row by row
float4 HudClip1 : HudClip1;
float4 HudClip2 : HudClip2;
float4 HudClip3 : HudClip3;
float4 HudEye : HudEye;             // from where he looks; there is a picture
float4 HudSignal : HudSignal;       // how bright, how much noise, torn rows, its lines
float4 HudLens : HudLens;           // of a camera: how much the edges bend, the shape of the picture, fringes of colour, darker corners
float4 HudFilm : HudFilm;           // grey, grain, lines, light
float4 HudClock : HudClock;         // two numbers that are others in each picture, lines from top to bottom, torn rows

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

texture HudWhole : HudWhole;        // of the mod, with its smaller sizes
sampler Whole = sampler_state
{
	Texture = (HudWhole);
	MinFilter = LINEAR;
	MagFilter = LINEAR;
	MipFilter = LINEAR;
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

ScreenVertex ExactScreen(float3 corner : POSITION)
{
	ScreenVertex output;
	output.clip = float4(corner.xy, 0.0, 1.0);
	output.at = corner.xy * float2(0.5, -0.5) + 0.5;
	return output;
}

float4 CopyPixel(float2 at : TEXCOORD0) : COLOR
{
	return tex2D(Whole, at) * float4(HudTint.rgb, 1.0);
}

float4 SoftPixel(float2 at : TEXCOORD0) : COLOR
{
	float4 sum = tex2D(Picture, at) * 0.227027;
	sum += (tex2D(Picture, at + HudStep.xy * 1.3846) + tex2D(Picture, at - HudStep.xy * 1.3846)) * 0.316216;
	sum += (tex2D(Picture, at + HudStep.xy * 3.2308) + tex2D(Picture, at - HudStep.xy * 3.2308)) * 0.070270;
	return sum;
}

float4 ScenePixel(float2 at : TEXCOORD0, uniform bool visor) : COLOR
{
	float time = HudSize.w;
	float2 from = at;

	// Air that trembles over something hot, most of it below.
	float hot = HudBlow.z * (0.35 + 0.65 * at.y);
	from.x += hot * (0.0060 * sin(at.y * 70.0 - time * 11.0) + 0.0032 * sin(at.y * 147.0 - time * 17.0 + at.x * 12.0));
	from.y += hot * 0.0024 * sin(at.x * 45.0 + time * 9.0);

	// Water on the visor: each drop shows what is behind it upside down, bright where the light comes in and dark at its other edge. Heavy ones run down.
	float2 lens = 0.0;
	float wet = 0.0, glint = 0.0, shade = 0.0;
	if (visor)
	for (int layer = 0; layer < 3; layer++)
	{
		float size = layer == 0 ? 5.0 : layer == 1 ? 11.0 : 23.0;
		float2 grid = float2(at.x * HudSize.z, at.y) * size + layer * 3.71;
		float runs = Chance(float2(floor(grid.x), layer * 17.0));
		grid.y -= layer < 2 ? time * size * 0.045 * runs * runs : 0.0;
		float2 cell = floor(grid);
		float there = Chance(cell + layer * 31.0) < HudVisor.x * (layer == 0 ? 0.35 : 0.6) ? 1.0 : 0.0;
		float2 middle = 0.32 + 0.36 * float2(Chance(cell + 3.1), Chance(cell + 7.7));
		float large = 0.07 + 0.22 * Chance(cell + 5.3);
		// Longer than wide, and not quite round.
		float2 way = (grid - cell - middle) / large;
		way.y *= way.y < 0.0 ? 0.62 : 1.0;
		way.x += 0.2 * sin(way.y * 3.0 + runs * 20.0) * (1.0 - runs);
		float far = length(way);
		float inside = saturate((1.0 - far) * large / (size * HudSize.y) * 0.6) * there * (1.0 - wet);
		lens = lerp(lens, -way * (0.35 + 0.65 * far * far) * large / size * 1.9, inside);
		glint += inside * saturate(1.0 - 3.2 * length(way - float2(-0.36, -0.42)));
		shade += inside * saturate(far * far * 1.1 + 0.35 * (way.x + way.y) - 0.35);
		wet = saturate(wet + inside);
	}
	from += lens / float2(HudSize.z, 1.0);

	float3 colour = lerp(tex2D(Picture, from).rgb, tex2D(Blurred, from).rgb, saturate(HudBlow.x * 1.4));
	colour = colour * (1.0 - 0.5 * saturate(shade)) + glint * 0.75 * (0.25 + dot(tex2D(Blurred, at).rgb, 0.333));

	// Dust: dull spots, and a veil over all of it.
	if (visor)
	{
		float2 spots = float2(at.x * HudSize.z, at.y) * 34.0;
		float2 spot = floor(spots);
		float dull = saturate(1.0 - length(spots - spot - 0.5) * (2.2 + 3.0 * Chance(spot + 1.9))) * (Chance(spot) < HudVisor.y * 0.5 ? 1.0 : 0.0);
		colour = lerp(colour, float3(0.62, 0.56, 0.45), HudVisor.y * (0.10 + 0.55 * dull));
	}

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
	float2 apart = out_ * far * HudGlass.z * 0.0005;
	float4 middle = tex2D(Picture, from), left = tex2D(Picture, from - apart), right = tex2D(Picture, from + apart);
	float4 colour = float4(left.r, middle.g, right.b, max(middle.a, max(left.a, right.a)));
	float4 soft = tex2D(Blurred, from);
	// Beyond its own edge what touches that goes on and fades: a shadow in a corner of the screen is not cut off.
	float2 beyond = max(abs(from - 0.5) - 0.5, 0.0);
	float there = saturate(1.0 - max(beyond.x, beyond.y) * 16.0);
	colour *= there;
	soft *= there;
	colour.rgb += soft.rgb * HudGlass.y * 0.9;
	// A shadow under the light: what is bright behind it does not swallow it.
	float dark = saturate(soft.a * 1.6) * HudGlass.w * 0.55;
	return float4(colour.rgb, 1.0 - (1.0 - colour.a) * (1.0 - dark));
}

struct DisplayVertex
{
	float4 clip : POSITION;
	float2 at : TEXCOORD0;
	float3 far : TEXCOORD1;             // to him, metres; w of the clip space; that and one more
};

DisplayVertex DisplayScreen(float3 corner : POSITION)
{
	DisplayVertex output;
	float2 at = corner.xy * float2(0.5, -0.5) + 0.5;
	float3 place = lerp(lerp(HudCorner0.xyz, HudCorner1.xyz, at.x), lerp(HudCorner2.xyz, HudCorner3.xyz, at.x), at.y);
	float3 away = HudEye.xyz - place;
	float metres = length(away);
	// A hair before the glass of the model, so that neither flickers through the other.
	place += away / max(metres, 0.01) * (0.006 + 0.0015 * metres);
	output.clip = place.x * HudClip0 + place.y * HudClip1 + place.z * HudClip2 + HudClip3;
	output.at = at;
	output.far = float3(metres, output.clip.w, output.clip.w + 1.0);
	return output;
}

PixelOut DisplayPixel(float2 at : TEXCOORD0, float3 far : TEXCOORD1)
{
	PixelOut output;
	float time = HudSize.w;
	float2 from = at;
	float row = frac(floor(at.y * 36.0) * 0.37 + HudClock.x);
	from.x += HudSignal.z * (row - 0.5) * step(0.62, row) * 0.22;
	from.y = frac(from.y + HudSignal.z * step(0.86, HudClock.y) * 0.31);
	float3 colour = tex2D(Picture, clamp(from, 0.002, 0.998)).rgb * HudEye.w;
	float2 dots = floor(at * float2(220.0, 130.0));
	float grain = frac(dot(frac(dots * float2(0.3183, 0.1947) + HudClock.xy), float2(97.31, 57.77)));
	colour = lerp(colour, grain * grain * float3(0.55, 0.6, 0.66), saturate(HudSignal.y));
	// The lines of the screen itself, which go under from afar.
	float close = saturate(1.0 - far.x * 0.12);
	colour *= 1.0 - 0.16 * close * HudSignal.w * (0.5 + 0.5 * cos(at.y * HudClock.z * 6.2832));
	float2 edge = saturate((0.5 - abs(at - 0.5)) * 60.0);
	colour *= HudSignal.x * edge.x * edge.y;
	#if OPENBF2_LOG_DEPTH
		float air = AirClarity(far.x);
	#else
		float air = AirClarity(far.y);
	#endif
	output.color = float4(lerp(FogColor.rgb, colour, air), 1.0);
	WRITE_DEPTH(output, far.z);
	return output;
}

float4 FeedPixel(float2 at : TEXCOORD0) : COLOR
{
	float2 out_ = at * 2.0 - 1.0;
	float2 round_ = out_ * float2(HudLens.y, 1.0);
	float far = dot(round_, round_);
	float2 bent = out_ * (1.0 + HudLens.x * (far - 1.0)) * 0.5 + 0.5;
	float row = frac(floor(at.y * 40.0) * 0.37 + HudClock.x);
	bent.x += HudClock.w * (row - 0.5) * step(0.72, row) * 0.12;
	float2 apart = out_ * (far * HudLens.z);
	float3 colour = float3(tex2D(Picture, bent + apart).r, tex2D(Picture, bent).g, tex2D(Picture, bent - apart).b);
	float grain = frac(dot(frac(at * float2(431.7, 293.1) + HudClock.xy), float2(97.31, 57.77)));
	float light = dot(colour, float3(0.299, 0.587, 0.114));
	colour = lerp(colour, light, HudFilm.x);
	colour = lerp(colour, light * HudTint.rgb, HudTint.a);
	colour = colour * HudFilm.w + (grain - 0.5) * HudFilm.y;
	colour *= 1.0 - HudFilm.z * (0.5 + 0.5 * cos(at.y * HudClock.z * 6.2832));          // a cosine: the compilers of the game do not take abs(frac()) here
	colour *= saturate(1.0 - HudLens.w * far);
	return float4(colour, 1.0);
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

technique HudCopy
{
	pass Copy
	{
		SCREEN_STATES
		AlphaBlendEnable = FALSE;
		ColorWriteEnable = 0xF;
		VertexShader = compile vs_3_0 ExactScreen();
		PixelShader = compile ps_3_0 CopyPixel();
	}
}

technique HudScene
{
	pass Scene
	{
		SCREEN_STATES
		AlphaBlendEnable = FALSE;
		VertexShader = compile vs_3_0 WholeScreen();
		PixelShader = compile ps_3_0 ScenePixel(false);
	}
}

technique HudWetScene
{
	pass Visor
	{
		SCREEN_STATES
		AlphaBlendEnable = FALSE;
		VertexShader = compile vs_3_0 WholeScreen();
		PixelShader = compile ps_3_0 ScenePixel(true);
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

technique HudFeed
{
	pass Feed
	{
		SCREEN_STATES
		AlphaBlendEnable = FALSE;
		VertexShader = compile vs_3_0 WholeScreen();
		PixelShader = compile ps_3_0 FeedPixel();
	}
}

technique HudDisplay
{
	pass Display
	{
		ZEnable = TRUE;
		ZWriteEnable = TRUE;
		ZFunc = LESSEQUAL;
		AlphaTestEnable = FALSE;
		AlphaBlendEnable = FALSE;
		StencilEnable = FALSE;
		FogEnable = FALSE;
		ScissorTestEnable = FALSE;
		CullMode = NONE;
		VertexShader = compile vs_3_0 DisplayScreen();
		PixelShader = compile ps_3_0 DisplayPixel();
	}
}
