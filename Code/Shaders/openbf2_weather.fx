// OpenBF2 engine shaders: what falls out of the clouds, and lightning. docs/weather.md

#undef OPENBF2_SHORT_SHADERS            // a card that takes the short ones shows no weather, and never sees this
#include "shaders/openbf2_common.fxh"

// The engine finds the parameters of an effect that has no permutation file by their semantics.
float4x4 WeatherView : WeatherView;             // world to clip
float4 WeatherEye : WeatherEye;                 // the camera; w: the size of a pixel at one metre
float4 WeatherRays[3] : WeatherRays;            // the camera's right and up at the edge of the picture, and forward
float4 WeatherFallBox : WeatherFallBox;         // metres; w: 1 for snow
float4 WeatherFallShift : WeatherFallShift;     // of the pattern within the box, 0 to 1; w: seconds
float4 WeatherFallStreak : WeatherFallStreak;   // the way of a drop while the picture is taken; w: half its width
float4 WeatherFallShade : WeatherFallShade;     // rgb, and how solid it is
float4 WeatherFallReach : WeatherFallReach;     // how much falls; nothing nearer than; whole from; for the roofs
float4 WeatherFallPictures : WeatherFallPictures;   // how many pictures the texture of the mod holds, side by side

// ---- rain and snow --------------------------------------------------------------------------------------

struct FallVertex
{
	float4 clip : POSITION;
	float4 world : TEXCOORD0;                   // w: depth
	float3 corner : TEXCOORD1;                  // -1 to 1; z: how solid
	float2 picture : TEXCOORD2;                 // on the texture of the mod
};

// A box around the eye is full of drops that stay where they are in the world but for their fall. `seed` is the place of one
// of them in the box and its turn when more of them fall.
FallVertex FallingVertex(float3 corner : POSITION, float4 seed : TEXCOORD0)
{
	FallVertex output;
	float3 cell = frac(seed.xyz + WeatherFallShift.xyz) - 0.5;
	float3 fromEye = cell * WeatherFallBox.xyz;
	float distance = max(length(fromEye), 0.01);
	float pixel = distance * WeatherEye.w;
	float width = WeatherFallStreak.w * (0.7 + 0.6 * frac(seed.w * 91.7));
	float shown = max(width, 0.55 * pixel);     // never thinner than a pixel, but fainter
	float solid = saturate(width / shown + 0.15);
	float3 aside, along;
	if (WeatherFallBox.w > 0.5)
	{
		float turn = WeatherFallShift.w * (0.6 + frac(seed.w * 37.3)) + seed.w * 40.0;
		fromEye += float3(sin(turn), 0.0, cos(turn * 0.83)) * 0.12;
		aside = normalize(WeatherRays[0].xyz) * shown;
		along = normalize(WeatherRays[1].xyz) * shown + WeatherFallStreak.xyz * 0.5;
	}
	else
	{
		along = WeatherFallStreak.xyz * 0.5;
		aside = normalize(cross(along, fromEye) + 0.00001) * shown;
	}
	float3 place = fromEye + aside * corner.x + along * corner.y;
	float3 edge = abs(cell) * 2.0;
	solid *= saturate((1.0 - max(edge.x, max(edge.y, edge.z))) * 5.0);
	solid *= saturate((WeatherFallReach.x - seed.w) * 12.0);
	solid *= saturate((distance - WeatherFallReach.y) / max(WeatherFallReach.z - WeatherFallReach.y, 0.001));
	solid *= exp(-WeatherData[21].x * distance);        // in a mist
	float3 world = WeatherEye.xyz + place;
	output.clip = mul(float4(world, 1.0), WeatherView);
	output.world = float4(world, output.clip.w + 1.0);
	output.corner = float3(corner.xy, solid);
	float pictures = max(WeatherFallPictures.x, 1.0);
	output.picture = float2((corner.x * 0.5 + 0.5 + floor(frac(seed.w * 53.1) * pictures)) / pictures, 0.5 - 0.5 * corner.y);
	if (solid <= 0.0)
		output.clip = float4(0.0, 0.0, -1.0, 1.0);
	return output;
}

// `pictured`: the mod gives its own flake or drop, which the engine binds in the place of WeatherDrops.
PixelOut FallingPixel(FallVertex input, uniform bool pictured)
{
	PixelOut output = (PixelOut)0;
	float shape;
	float3 color = WeatherFallShade.rgb;
	float3 corner = input.corner;
	if (WeatherFallBox.w > 0.5)
		shape = saturate(1.0 - corner.x * corner.x) * saturate(1.0 - corner.y * corner.y);   // the compiler of 2005 fails at a dot product here
	else
		shape = (1.0 - abs(corner.x)) * saturate((1.0 - abs(corner.y)) * 2.5);
	if (pictured)
	{
		float4 picture = tex2D(WeatherDrops, input.picture);
		shape = picture.a;
		color *= picture.rgb;
	}
	float alpha = shape * corner.z * WeatherFallShade.a;
	// Nothing falls under a roof.
	if (WeatherFallReach.w > 0.0)
		alpha *= RoofTap(input.world.xz * WeatherData[0].xy + WeatherData[1].xy,
		                 saturate(input.world.y * WeatherData[2].x + WeatherData[2].y));
	#if OPENBF2_THERMAL
		if (ThermalSight())
			alpha = 0.0;
	#endif
	clip(alpha - 0.004);
	output.color = float4(color, alpha);
	WRITE_DEPTH(output, input.world.w);
	return output;
}

// ---- where drops hit the ground -----------------------------------------------------------------------------

// `at` is one corner of it: across -1 to 1, up 0 to 1, how old it is, its size.
FallVertex SplashVertex(float3 place : POSITION, float4 at : TEXCOORD0)
{
	FallVertex output;
	float wide = at.w * (0.012 + 0.03 * at.z), high = at.w * (0.01 + 0.17 * at.z * (1.0 - at.z));
	float3 world = place + normalize(WeatherRays[0].xyz) * (at.x * wide) + float3(0.0, 0.015 + at.y * high, 0.0);
	float distance = length(world - WeatherEye.xyz);
	float solid = (1.0 - at.z) * saturate((15.0 - distance) * 0.3) * exp(-WeatherData[21].x * distance);
	output.clip = mul(float4(world, 1.0), WeatherView);
	output.world = float4(world, output.clip.w + 1.0);
	output.corner = float3(at.xy, solid);
	output.picture = 0.0;
	return output;
}

PixelOut SplashPixel(FallVertex input)
{
	PixelOut output = (PixelOut)0;
	float3 corner = input.corner;
	// A crown that opens upwards, seen from the side, and the foot that it stands on.
	float wall = saturate(1.0 - abs(abs(corner.x) - 0.3 - 0.55 * corner.y) * 4.0) * (1.0 - corner.y * corner.y);
	float foot = saturate(1.0 - 3.0 * corner.y) * (1.0 - corner.x * corner.x) * 0.6;
	float alpha = max(wall, foot) * corner.z * WeatherFallShade.a;
	if (WeatherFallReach.w > 0.0)
		alpha *= RoofTap(input.world.xz * WeatherData[0].xy + WeatherData[1].xy,
		                 saturate((input.world.y + 0.4) * WeatherData[2].x + WeatherData[2].y));
	#if OPENBF2_THERMAL
		if (ThermalSight())
			alpha = 0.0;
	#endif
	clip(alpha - 0.004);
	output.color = float4(WeatherFallShade.rgb, alpha);
	WRITE_DEPTH(output, input.world.w);
	return output;
}

// ---- lightning --------------------------------------------------------------------------------------------

struct BoltVertex
{
	float4 clip : POSITION;
	float4 across : TEXCOORD0;                  // -1 to 1; y: how bright; w: depth
};

// `from` is one end of a piece, `to` the other; `side.x` -1 or 1, `side.y` half its width in pixels, `side.z` how bright.
BoltVertex BoltPieceVertex(float4 from : POSITION, float4 to : TEXCOORD0, float4 side : TEXCOORD1)
{
	BoltVertex output;
	float3 fromEye = from.xyz - WeatherEye.xyz;
	float3 aside = normalize(cross(to.xyz - from.xyz, fromEye) + 0.00001);
	float3 place = from.xyz + aside * (side.x * side.y * WeatherEye.w * length(fromEye));
	output.clip = mul(float4(place, 1.0), WeatherView);
	output.across = float4(side.x, side.z, 0.0, output.clip.w + 1.0);
	return output;
}

PixelOut BoltPixel(BoltVertex input)
{
	PixelOut output = (PixelOut)0;
	float middle = 1.0 - abs(input.across.x);
	float light = (middle * middle * 0.35 + smoothstep(0.6, 0.85, middle)) * input.across.y;
	#if OPENBF2_THERMAL
		if (ThermalSight())
			light = 0.0;
	#endif
	output.color = float4(float3(0.8, 0.86, 1.0) * light, 1.0);
	WRITE_DEPTH(output, input.across.w);
	return output;
}

// ---- tracks in the snow ------------------------------------------------------------------------------------

float4 WeatherTrackShare : WeatherTrackShare;   // what is left of those that are there

struct TrackCorner
{
	float4 clip : POSITION;
	float4 at : TEXCOORD0;                      // across and along, 1 at its edge; enum Shape of WeatherTracks.h; metres of the way
	float4 size : TEXCOORD1;                    // half its width and length, metres; how deep; a number of its own
};

TrackCorner TrackVertex(float3 place : POSITION, float4 at : TEXCOORD0, float4 size : TEXCOORD1)
{
	TrackCorner output;
	output.clip = float4(place, 1.0);
	output.at = at;
	output.size = size;
	return output;
}

// Noise around a middle, 0 to 1, in `parts` of its round; both of these run on beyond 1.
float Clods(float turn, float away, float parts)
{
	float2 at = float2(turn * parts, away), cell = floor(at), share = at - cell;
	share *= share * (3.0 - 2.0 * share);
	float4 corner = float4(cell.x, cell.x + 1.0, cell.y, cell.y + 1.0);
	corner.xy -= floor(corner.xy / parts) * parts;
	float4 value = frac(sin(corner.xyxy * 12.9898 + corner.zzww * 78.233) * 437.585);
	value.xy = lerp(value.xz, value.yw, share.x);
	return lerp(value.x, value.y, share.y);
}

// r: how far the snow is pressed down, g: thrown up, b: gone. Edges are a little soft: the texels are centimetres wide.
float4 TrackPixel(TrackCorner input) : COLOR0
{
	float2 at = input.at.xy;
	float shape = input.at.z, aside = abs(at.x), way = input.at.w + (at.y + 1.0) * input.size.y;
	float down = 0.0, up = 0.0, gone = 0.0;
	if (shape < 0.5)
	{
		// A sole: narrow in the middle, deepest under the heel and the ball, bent inwards.
		float bent = at.x + input.at.w * 0.12 * (1.0 - at.y * at.y);
		float wide = at.y > 0.1 ? 0.95 - 0.55 * pow(saturate(at.y - 0.1), 4.0) : 0.68 + 0.08 * cos(at.y * 9.0);
		float inside = saturate((wide - abs(bent)) * 3.5) * saturate((1.0 - abs(at.y)) * 5.0);
		down = inside * (0.8 + 0.2 * saturate(abs(at.y - 0.05) * 3.0));
		up = saturate((1.35 - max(aside, abs(at.y))) * 3.0) * saturate((max(aside / wide, abs(at.y)) - 0.9) * 4.0) * 0.5;
	}
	else if (shape < 1.5)
	{
		// A tyre: ribs in a slant, turned about in its middle.
		float inside = saturate((1.0 - aside) * 4.0);
		down = inside * (0.9 + 0.1 * sin((way + aside * 0.05) * 42.0));
		up = saturate((aside - 0.95) * 6.0) * saturate((1.45 - aside) * 3.0) * 0.55;
	}
	else if (shape < 2.5)
	{
		// A chain: the plates, one after another, and a wall of snow beside them.
		float plate = saturate(sin(way * 39.0) * 1.8 + 0.7);
		down = saturate((1.0 - aside) * 7.0) * (0.68 + 0.32 * plate);
		up = saturate((aside - 0.97) * 9.0) * saturate((1.5 - aside) * 2.6);
	}
	else if (shape < 3.5)
	{
		float round = dot(at * float2(1.0, 0.95), at * float2(1.0, 0.95));
		down = saturate((1.05 - round) * 1.8) * 0.8;
		up = saturate((aside - 0.85) * 4.0) * saturate((1.4 - aside) * 3.0) * saturate((1.1 - abs(at.y)) * 3.0) * 0.6;
	}
	else if (shape > 4.5)
	{
		// A bullet: a small hole, and the snow that it has thrown up around it.
		float edge = length(at) + (Clods(atan2(at.y, at.x + 0.0001) * 0.159155, input.size.w, 7.0) - 0.5) * 0.4;
		down = saturate((0.95 - edge) * 2.2);
		up = saturate((edge - 0.7) * 4.0) * saturate((1.4 - edge) * 2.5) * 0.55;
	}
	else
	{
		// An explosion: the bare ground in the middle, and the earth that it threw about, in clods and streaks away from it.
		float away = length(at), turn = atan2(at.y, at.x + 0.0001) * 0.159155;
		float clods = Clods(turn, away * 1.6 + input.size.w, 13.0) * 0.6 + Clods(turn, away * 4.0 - input.size.w, 41.0) * 0.4 - 0.5;
		float edge = away + clods * (0.35 + 0.55 * away);
		down = saturate((0.8 - away - clods * 0.3) * 3.0);
		gone = saturate((0.95 - edge) * 2.4);
		up = saturate((edge - 0.75) * 5.0) * saturate((1.15 - edge) * 3.0) * 0.8;
	}
	return float4(down, up, gone, 1.0) * float4(input.size.zzz, 1.0);
}

float4 TrackFillPixel(TrackCorner input) : COLOR0
{
	return WeatherTrackShare.x;
}

// ---- passes -------------------------------------------------------------------------------------------------

#define WEATHER_STATES \
	CullMode = NONE; \
	ZWriteEnable = FALSE; \
	AlphaTestEnable = FALSE; \
	AlphaBlendEnable = TRUE; \
	FogEnable = FALSE;

#define FALL_PASS(VERTEX, PIXEL) \
	pass Drops \
	{ \
		WEATHER_STATES \
		ZEnable = TRUE; \
		ZFunc = LESSEQUAL; \
		SrcBlend = SRCALPHA; \
		DestBlend = INVSRCALPHA; \
		VertexShader = compile vs_3_0 VERTEX; \
		PixelShader = compile ps_3_0 PIXEL; \
	}

technique WeatherFall { FALL_PASS(FallingVertex(), FallingPixel(false)) }
technique WeatherFallPictured { FALL_PASS(FallingVertex(), FallingPixel(true)) }
technique WeatherSplash { FALL_PASS(SplashVertex(), SplashPixel()) }

#define TRACK_PASS(PIXEL, OPERATION, SOURCE, DESTINATION) \
	pass P0 \
	{ \
		CullMode = NONE; \
		ZEnable = FALSE; \
		ZWriteEnable = FALSE; \
		AlphaTestEnable = FALSE; \
		StencilEnable = FALSE; \
		FogEnable = FALSE; \
		AlphaBlendEnable = TRUE; \
		BlendOp = OPERATION; \
		SrcBlend = SOURCE; \
		DestBlend = DESTINATION; \
		VertexShader = compile vs_3_0 TrackVertex(); \
		PixelShader = compile ps_3_0 PIXEL; \
	}

technique WeatherTrack { TRACK_PASS(TrackPixel(), MAX, ONE, ONE) }
technique WeatherTrackFill { TRACK_PASS(TrackFillPixel(), ADD, ZERO, SRCCOLOR) }

technique WeatherBolt
{
	pass Bolt
	{
		WEATHER_STATES
		ZEnable = TRUE;
		ZFunc = LESSEQUAL;
		SrcBlend = ONE;
		DestBlend = ONE;
		VertexShader = compile vs_3_0 BoltPieceVertex();
		PixelShader = compile ps_3_0 BoltPixel();
	}
}
