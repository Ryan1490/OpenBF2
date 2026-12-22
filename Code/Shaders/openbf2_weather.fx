// OpenBF2 engine shaders: what falls out of the clouds, and lightning. docs/weather.md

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

// ---- rain and snow --------------------------------------------------------------------------------------

struct FallVertex
{
	float4 clip : POSITION;
	float4 world : TEXCOORD0;                   // w: depth
	float3 corner : TEXCOORD1;                  // -1 to 1; z: how solid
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
	float3 world = WeatherEye.xyz + place;
	output.clip = mul(float4(world, 1.0), WeatherView);
	output.world = float4(world, output.clip.w + 1.0);
	output.corner = float3(corner.xy, solid);
	if (solid <= 0.0)
		output.clip = float4(0.0, 0.0, -1.0, 1.0);
	return output;
}

PixelOut FallingPixel(FallVertex input)
{
	PixelOut output = (PixelOut)0;
	float shape;
	float3 corner = input.corner;
	if (WeatherFallBox.w > 0.5)
		shape = saturate(1.0 - corner.x * corner.x) * saturate(1.0 - corner.y * corner.y);   // the compiler of 2005 fails at a dot product here
	else
		shape = (1.0 - abs(corner.x)) * saturate((1.0 - abs(corner.y)) * 2.5);
	float alpha = shape * corner.z * WeatherFallShade.a;
	// Nothing falls under a roof.
	if (WeatherFallReach.w > 0.0)
		alpha *= RoofTap(input.world.xz * WeatherData[0].xy + WeatherData[0].zw,
		                 saturate(input.world.y * WeatherData[2].x + WeatherData[2].y));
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

// ---- passes -------------------------------------------------------------------------------------------------

#define WEATHER_STATES \
	CullMode = NONE; \
	ZWriteEnable = FALSE; \
	AlphaTestEnable = FALSE; \
	AlphaBlendEnable = TRUE; \
	FogEnable = FALSE;

technique WeatherFall
{
	pass Drops
	{
		WEATHER_STATES
		ZEnable = TRUE;
		ZFunc = LESSEQUAL;
		SrcBlend = SRCALPHA;
		DestBlend = INVSRCALPHA;
		VertexShader = compile vs_3_0 FallingVertex();
		PixelShader = compile ps_3_0 FallingPixel();
	}
}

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
