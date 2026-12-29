// OpenBF2 engine shaders: smoke, dust and earth that take the light from six sides, move between the pictures of their sheet and melt into what they touch (fx.reliefMap,
// fx.motionMap, fx.softEdge). Direct3D 12. docs/effects.md
//
// Where each one is, how large and how much it covers is as in the shader of the game: nobody sees more through it, or less.

#undef OPENBF2_SHORT_SHADERS            // a card that takes the short ones has no Direct3D 12
#include "shaders/openbf2_scenedepth.fxh"

float4x4 PictureView : PictureView;         // world to clip
float4 PictureEye : PictureEye;
float4 PictureRight : PictureRight;         // of the camera
float4 PictureUp : PictureUp;
float4 PictureSun : PictureSun;             // what smoke gets in the sun, and in the shade
float4 PictureShade : PictureShade;
float4 PictureSunWay : PictureSunWay;       // where that light goes
float4 PictureScreen : PictureScreen;       // depth in metres = y / (value - x); a pixel of the picture
float4 PictureTemplate[70] : PictureTemplate;   // of ten templates, seven each: as TemplateParameters of the game's own shader
float4 PictureSheet : PictureSheet;         // of the first picture on the texture: left, top, width, height
float4 PictureLook : PictureLook;           // metres of its soft edge; how much of the light it takes; how far one picture is from the next, of its width; how its flames shine
float4 PictureGrid : PictureGrid;           // how many pictures side by side, how many rows; z: 1 for one of the original, which is here for the lamps alone
float4 PictureLamp[8] : PictureLamp;        // lamps, flashes and flames near by: where, and one over how far they reach
float4 PictureLampLight[8] : PictureLampLight;
float4 PictureHemi : PictureHemi;           // where the map of the shade lies: HemiMapInfo of the game, w: its altitude

#define PICTURE(NAME, FILTER, EDGE) \
	texture NAME : NAME; \
	sampler NAME##Map = sampler_state \
	{ \
		Texture = <NAME>; \
		MinFilter = FILTER; \
		MagFilter = FILTER; \
		MipFilter = FILTER; \
		AddressU = EDGE; \
		AddressV = EDGE; \
	};
PICTURE(PictureColour, LINEAR, CLAMP)
PICTURE(PictureReliefA, LINEAR, CLAMP)      // light from the right, the left, above; what it covers
PICTURE(PictureReliefB, LINEAR, CLAMP)      // from below, from the eye, from behind; the flames in it
PICTURE(PictureMotion, LINEAR, CLAMP)
PICTURE(PictureShadeMap, LINEAR, CLAMP)
texture PictureScene : PictureScene;
sampler PictureSceneMap = sampler_state { Texture = <PictureScene>; MinFilter = POINT; MagFilter = POINT; MipFilter = NONE; AddressU = CLAMP; AddressV = CLAMP; };

struct PictureVertex
{
	float4 clip : POSITION;
	float4 world : TEXCOORD0;               // w: depth
	float4 cell : TEXCOORD1;                // left and top of this picture and of the next one, in the grid
	float4 inside : TEXCOORD2;              // 0 to 1 on the picture; how much of the next one; what it covers
	float4 colour : TEXCOORD3;              // w: how much of the light it asks for
	float4 across : TEXCOORD4;              // the right of the picture in the world; w: added to the map of the shade
	float4 place : TEXCOORD5;               // the clip position, for the scene behind
	float3 shade : TEXCOORD6;               // z: 1 / over how many metres it fades before what is behind it
	float3 lamps : TEXCOORD7;               // the light of all of them together,
	float3 lampsWay : TEXCOORD8;            // and where most of it comes from: as long as that light is strong, shorter when it comes from all around
};

PictureVertex Picture(float3 place : POSITION, float2 age : TEXCOORD0, float3 size : TEXCOORD1, float2 corner : TEXCOORD2, float2 light : TEXCOORD3,
	float2 turn : TEXCOORD4, float4 offsets : TEXCOORD5, float2 at : TEXCOORD6)
{
	PictureVertex output;
	int first = (int)(age.y + 0.5) * 7;
	float4 range = PictureTemplate[first], one = PictureTemplate[first + 2], two = PictureTemplate[first + 3];
	float4 over = float4(age.x * age.x * age.x, age.x * age.x, age.x, 1.0);
	float share = min(dot(PictureTemplate[first + 4], over), 1.0), covers = min(dot(PictureTemplate[first + 5], over), 1.0);
	float wide = min(dot(PictureTemplate[first + 6], over), 1.0) * range.w + size.x;
	float2 aside = corner * wide;
	float3 world = place + PictureRight.xyz * aside.x + PictureUp.xyz * aside.y;
	output.clip = mul(float4(world, 1.0), PictureView);
	output.world = float4(world, output.clip.w + 1.0);
	output.place = output.clip;
	turn *= 1.0 / 32767.0;
	at *= 1.0 / 32767.0;
	// The texture is turned, the square is not.
	float2 on = float2(at.x * turn.y - at.y * turn.x, at.x * turn.x + at.y * turn.y);
	output.inside = float4(on.x * 0.5 + 0.5, 0.5 - on.y * 0.5, size.z, saturate(covers * size.y));
	output.across = float4(PictureRight.xyz * turn.y - PictureUp.xyz * turn.x, range.z);
	output.cell = floor((offsets * (1.0 / 32767.0) - PictureSheet.xyxy) / PictureSheet.zwzw + 0.5);
	output.colour = float4(lerp(one.rgb, two.rgb, share) * light.x + light.y, one.a);
	output.shade.xy = ((place + PictureHemi.z * 0.5).xz - PictureHemi.xy) / PictureHemi.z;
	output.shade.y = 1.0 - output.shade.y;
	output.shade.z = 1.0 / max(min(PictureLook.x, wide * 0.7), 0.01);       // a small one not over all of itself: fx.scale
	output.lamps = output.lampsWay = 0.0;
	for (int i = 0; i < 8; ++i)
	{
		float3 to = PictureLamp[i].xyz - world;
		float away = dot(to, to), left = saturate(1.0 - away * PictureLamp[i].w * PictureLamp[i].w);
		float3 got = PictureLampLight[i].rgb * (left * left);
		output.lamps += got;
		output.lampsWay += to * (dot(got, 0.3333) / sqrt(away + 0.04));
	}
	return output;
}

float2 Within(float2 at) { return clamp(at, 0.008, 0.992); }

// `way`: to a light, along the right of the picture, its top and the eye. How much of it comes through. fromSides: right, left, above; fromOthers: below, the eye, behind.
float Through(float3 fromSides, float3 fromOthers, float3 way)
{
	float3 part = way * way;
	return (way.x > 0.0 ? fromSides.x : fromSides.y) * part.x + (way.y > 0.0 ? fromSides.z : fromOthers.x) * part.y + (way.z > 0.0 ? fromOthers.y : fromOthers.z) * part.z;
}

// What the sun, the sky and the lamps make of it.
float3 Lit(float3 fromSides, float3 fromOthers, PictureVertex input, float shade)
{
	float3 eye = normalize(PictureEye.xyz - input.world.xyz), across = normalize(input.across.xyz), up = cross(across, eye);
	float direct = Through(fromSides, fromOthers, float3(dot(across, PictureSunWay.xyz), dot(up, PictureSunWay.xyz), dot(eye, PictureSunWay.xyz)) * -1.0);
	float sky = fromSides.z * 0.44 + (fromSides.x + fromSides.y + fromOthers.y) * 0.16 + fromOthers.x * 0.08;
	float3 bright = max(PictureSun.rgb - PictureShade.rgb, 0.0);
	float3 way = float3(dot(across, input.lampsWay), dot(up, input.lampsWay), dot(eye, input.lampsWay));
	float strong = length(way), all = dot(input.lamps, 0.3333);
	float even = dot(fromSides + fromOthers, 0.1667), lamps = lerp(even, Through(fromSides, fromOthers, way / (strong + 0.0001)), saturate(strong / (all + 0.0001)));
	return PictureShade.rgb * (0.2 + 1.25 * sky) + bright * (shade * (1.75 * direct + 0.12)) + input.lamps * (1.6 * lamps + 0.08);
}

// Flames: 0 is dark and 1 the hottest.
float3 Flame(float hot) { return float3(hot * 2.4, hot * hot * 1.45, hot * hot * hot * 0.62); }

PixelOut PicturePixel(PictureVertex input, uniform bool relief)
{
	PixelOut output = (PixelOut)0;
	float2 on = input.inside.xy, grid = PictureGrid.xy;
	float next = input.inside.z;
	float2 moved = 0.0;
	if (PictureLook.z > 0.0)
		moved = (tex2D(PictureMotionMap, (input.cell.xy + Within(on)) / grid).xy * 2.0 - 1.0) * PictureLook.z;
	float2 now = on - moved * next, then = on + moved * (1.0 - next);
	float4 colour;
	float3 light, flames = 0.0;
	float shade = saturate(tex2D(PictureShadeMapMap, input.shade.xy).a + input.across.w);
	if (relief)
	{
		float4 a = lerp(tex2D(PictureReliefAMap, (input.cell.xy + Within(now)) / grid), tex2D(PictureReliefAMap, (input.cell.zw + Within(then)) / grid), next);
		float4 b = lerp(tex2D(PictureReliefBMap, (input.cell.xy + Within(now)) / grid), tex2D(PictureReliefBMap, (input.cell.zw + Within(then)) / grid), next);
		float2 edge = saturate((0.5 - abs(on - 0.5)) * 24.0);
		colour = float4(1.0, 1.0, 1.0, a.a * edge.x * edge.y);
		light = Lit(a.rgb, b.rgb, input, shade);
		flames = Flame(b.a) * (PictureLook.w * edge.x * edge.y);
	}
	else
	{
		// The game shows the middle of a picture, seven tenths of it, so that a turned one has no corners.
		now = (now - 0.5) * 0.70710678 + 0.5;
		then = (then - 0.5) * 0.70710678 + 0.5;
		colour = lerp(tex2D(PictureColourMap, PictureSheet.xy + (input.cell.xy + now) * PictureSheet.zw), tex2D(PictureColourMap, PictureSheet.xy + (input.cell.zw + then) * PictureSheet.zw), next);
		light = lerp(PictureShade.rgb, PictureSun.rgb, shade) + input.lamps * 0.6;
	}
	colour.rgb *= lerp(1.0, light, max(input.colour.w, PictureLook.y)) * input.colour.rgb;
	float left = input.inside.w;
	if (PictureLook.x > 0.0)
	{
		float2 behind = input.place.xy / input.place.w * float2(0.5, -0.5) + 0.5 + PictureScreen.zw * 0.5;
		float metres = PictureScreen.y / (ProjectedDepth(tex2D(PictureSceneMap, behind).x, PictureScreen.xy) - PictureScreen.x);
		left *= saturate((metres - input.place.w) * input.shade.z);
	}
	left *= max(saturate((input.place.w - 0.35) * 1.4), PictureGrid.z);     // it thins out before the eye
	colour.a *= left;
	float clear = AirClarity(AirDepth(PictureEye.xyz - input.world.xyz, input.world.w));
	colour.rgb = lerp(FogColor.rgb, colour.rgb, clear);
	flames *= left * clear;
	#if OPENBF2_THERMAL
		if (ThermalSight())
			colour.rgb = 0.0;
	#endif
	output.color = float4(colour.rgb * colour.a + flames, colour.a);
	WRITE_DEPTH(output, input.world.w);
	return output;
}

// fx.haze: how far each point of the picture is moved, in shares of its width and height. Drawn into a picture of half the size, without a depth buffer.
float4 HazePixel(PictureVertex input) : COLOR0
{
	float2 on = (input.inside.xy - 0.5) * 0.70710678 + 0.5;
	float4 one = lerp(tex2D(PictureColourMap, PictureSheet.xy + (input.cell.xy + on) * PictureSheet.zw), tex2D(PictureColourMap, PictureSheet.xy + (input.cell.zw + on) * PictureSheet.zw), input.inside.z);
	float2 way = one.rg * 2.0 - 1.0, edge = saturate((0.5 - abs(input.inside.xy - 0.5)) * 12.0);
	float2 turned = float2(dot(input.across.xyz, PictureRight.xyz), dot(input.across.xyz, PictureUp.xyz));      // the texture is turned, and what it says with it
	way = float2(way.x * turned.x - way.y * turned.y, way.x * turned.y + way.y * turned.x);
	float2 behind = input.place.xy / input.place.w * float2(0.5, -0.5) + 0.5 + PictureScreen.zw * 0.5;
	float metres = PictureScreen.y / (ProjectedDepth(tex2D(PictureSceneMap, behind).x, PictureScreen.xy) - PictureScreen.x);
	float much = one.b * input.inside.w * edge.x * edge.y * saturate((metres - input.place.w) / PictureLook.x) * PictureLook.w * min(10.0 / max(input.place.w, 0.5), 3.0);
	return float4(way.x * much * PictureScreen.z / PictureScreen.w, -way.y * much, 0.0, 0.0);
}

technique PictureHaze
{
	pass P0
	{
		CullMode = NONE;
		ZEnable = FALSE;
		ZWriteEnable = FALSE;
		AlphaTestEnable = FALSE;
		AlphaBlendEnable = TRUE;
		BlendOp = ADD;
		SrcBlend = ONE;
		DestBlend = ONE;
		StencilEnable = FALSE;
		FogEnable = FALSE;
		VertexShader = compile vs_3_0 Picture();
		PixelShader = compile ps_3_0 HazePixel();
	}
}

#define PICTURE_PASS(RELIEF) \
	pass P0 \
	{ \
		CullMode = NONE; \
		ZEnable = TRUE; \
		ZWriteEnable = FALSE; \
		ZFunc = LESSEQUAL; \
		AlphaTestEnable = FALSE; \
		AlphaBlendEnable = TRUE; \
		BlendOp = ADD; \
		SrcBlend = ONE; \
		DestBlend = INVSRCALPHA; \
		StencilEnable = FALSE; \
		FogEnable = FALSE; \
		VertexShader = compile vs_3_0 Picture(); \
		PixelShader = compile ps_3_0 PicturePixel(RELIEF); \
	}

technique PicturePlain { PICTURE_PASS(false) }
technique PictureRelief { PICTURE_PASS(true) }
