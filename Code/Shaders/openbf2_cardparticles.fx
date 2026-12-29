// OpenBF2 engine shaders: the particles that the graphics card moves (openbf2_cardparticles.hlsl). docs/effects.md

#include "shaders/openbf2_common.fxh"

float4x4 CardView : CardView;           // world to clip
float4 CardEye : CardEye;               // the camera; w: the size of a pixel at one metre
float4 CardRight : CardRight;
float4 CardUp : CardUp;
float4 CardSun : CardSun;               // what smoke gets of the sun, and in the shade of everything
float4 CardShade : CardShade;
float4 CardSunWay : CardSunWay;         // where the light goes
float4 CardHemi : CardHemi;             // the map of what lies in the shade: its place, how wide it is, the height from which on all is in the sun
float4 CardLook[16] : CardLook;         // over the life: its colour, and how much it covers
float4 CardSizes[4] : CardSizes;        // half its width, metres, sixteen of them
float4 CardPicture : CardPicture;       // the first one on its texture: left, top, width, height
float4 CardSheet : CardSheet;           // how many side by side, how many in all, how many a second; how much of the light it takes
float4 CardShape : CardShape;           // seconds of its way that it is long, seconds that it rests; what it turns about

texture CardTexture : CardTexture;
sampler CardMap = sampler_state
{
	Texture = <CardTexture>;
	MinFilter = LINEAR;
	MagFilter = LINEAR;
	MipFilter = LINEAR;
	AddressU = CLAMP;
	AddressV = CLAMP;
};

texture CardShadeTexture : CardShadeTexture;
sampler CardShadeMap = sampler_state
{
	Texture = <CardShadeTexture>;
	MinFilter = LINEAR;
	MagFilter = LINEAR;
	MipFilter = LINEAR;
	AddressU = CLAMP;
	AddressV = CLAMP;
};

struct CardVertex
{
	float4 clip : POSITION;
	float4 world : TEXCOORD0;           // w: depth
	float2 uv : TEXCOORD1;
	float2 corner : TEXCOORD2;
	float4 look : TEXCOORD3;
};

float SizeAt(float at)
{
	float4 part = CardSizes[min(floor(at * 0.25), 3.0)];
	float one = at - floor(at * 0.25) * 4.0;
	return one < 0.5 ? part.x : one < 1.5 ? part.y : one < 2.5 ? part.z : part.w;
}

// `place` to `rest`: struct Particle.
CardVertex Card(float3 corner, float4 place, float4 speed, float4 turn, float4 rest, bool solid)
{
	CardVertex output = (CardVertex)0;
	bool rests = rest.y > 0.0;
	float gone = rests ? rest.y + CardShape.y : speed.w;            // when it goes
	float at = saturate((rests ? rest.y : place.w) / max(speed.w, 0.001)) * 15.0, before = floor(at), share = at - before, after = min(before + 1.0, 15.0);
	output.look = lerp(CardLook[before], CardLook[after], share);
	output.look.rgb = saturate(1.0 + turn.w) * output.look.rgb;
	float size = max(lerp(SizeAt(before), SizeAt(after), share) + turn.z, 0.0) * floor(rest.w) / 64.0;
	if (CardShape.y > 0.0)
		size *= saturate((gone - place.w) * 1.5);                   // what lies about does not fade, it goes into the ground
	float3 fromEye = place.xyz - CardEye.xyz;
	float metres = max(length(fromEye), 0.01);
	if (solid)
		size = min(size, 0.11 * metres);                            // a clod right before the eye does not fill the picture
	float shown = max(size, 0.6 * metres * CardEye.w);
	output.look.a *= saturate(size * size / (shown * shown) + 0.15);        // never smaller than a pixel, but fainter
	float s, c;
	sincos(turn.x, s, c);
	float2 way = float2(dot(speed.xyz, CardRight.xyz), dot(speed.xyz, CardUp.xyz));
	float swift = length(way);
	bool streak = CardShape.x > 0.0 && !rests && swift > 0.05;
	float2 along = streak ? way / max(swift, 0.0001) : float2(-s, c), across = float2(along.y, -along.x);
	float longer = shown + (streak ? 0.5 * swift * CardShape.x : 0.0);
	float2 aside = across * ((corner.x - CardShape.z) * shown) + along * ((corner.y - CardShape.w) * longer);
	float3 world = place.xyz + CardRight.xyz * aside.x + CardUp.xyz * aside.y;
	output.clip = mul(float4(world, 1.0), CardView);
	if (speed.w <= 0.0 || place.w >= gone)
		output.clip = float4(0.0, 0.0, -1.0, 1.0);                  // nobody
	output.world = float4(world, output.clip.w + 1.0);
	output.corner = across * corner.x + along * corner.y;
	float picture = max(rest.z, 0.0) + floor(place.w * CardSheet.z);
	picture -= floor(picture / CardSheet.y) * CardSheet.y;
	float row = floor(picture / CardSheet.x);
	output.uv = CardPicture.xy + (float2(picture - row * CardSheet.x, row) + float2(corner.x, -corner.y) * 0.49 + 0.5) * CardPicture.zw;
	return output;
}

float3 InAir(float3 color, CardVertex input)
{
	float clear = AirClarity(AirDepth(CardEye.xyz - input.world.xyz, input.world.w));
	return lerp(FogColor.rgb, color, clear);
}

PixelOut CardSolidPixel(CardVertex input)
{
	PixelOut output = (PixelOut)0;
	float4 color = tex2D(CardMap, input.uv);
	clip(color.a * input.look.a - 0.33);
	// Round, as far as the light can tell.
	float2 at = clamp(input.corner, -1.0, 1.0);
	float3 facing = normalize(CardEye.xyz - input.world.xyz) * sqrt(saturate(1.05 - dot(at, at) * 0.5)) + CardRight.xyz * at.x * 0.7 + CardUp.xyz * at.y * 0.7;
	facing = normalize(facing);
	// As much light as the smoke of the game gets at that place, and the side to the sun has more of it than the others: about one in the mean, so that both renderers show it as bright.
	float2 on = ((input.world.xyz + CardHemi.z * 0.5).xz - CardHemi.xy) / CardHemi.z;
	float shone = saturate(tex2D(CardShadeMap, float2(on.x, 1.0 - on.y)).a + saturate((input.world.y - CardHemi.w) * 0.1));
	float turned = 0.66 + 0.58 * saturate(dot(facing, -CardSunWay.xyz)) + 0.12 * facing.y;
	color.rgb *= input.look.rgb * lerp(1.0, lerp(CardShade.rgb, CardSun.rgb, shone) * turned, CardSheet.w);
	output.color = float4(InAir(color.rgb, input), 1.0);
	#if OPENBF2_THERMAL
		if (ThermalSight())
			output.color = float4(0.0, 0.0, 0.0, 1.0);
	#endif
	WRITE_DEPTH(output, input.world.w);
	return output;
}

PixelOut CardBrightPixel(CardVertex input)
{
	PixelOut output = (PixelOut)0;
	float4 color = tex2D(CardMap, input.uv);
	color.rgb *= input.look.rgb * (color.a * input.look.a);
	output.color = float4(color.rgb * AirClarity(AirDepth(CardEye.xyz - input.world.xyz, input.world.w)), 1.0);
	WRITE_DEPTH(output, input.world.w);
	return output;
}

CardVertex CardSolidVertex(float3 corner : POSITION, float4 place : TEXCOORD0, float4 speed : TEXCOORD1, float4 turn : TEXCOORD2, float4 rest : TEXCOORD3) { return Card(corner, place, speed, turn, rest, true); }
CardVertex CardBrightVertex(float3 corner : POSITION, float4 place : TEXCOORD0, float4 speed : TEXCOORD1, float4 turn : TEXCOORD2, float4 rest : TEXCOORD3) { return Card(corner, place, speed, turn, rest, false); }

technique CardSolid
{
	pass P0
	{
		CullMode = NONE;
		ZEnable = TRUE;
		ZWriteEnable = TRUE;
		ZFunc = LESSEQUAL;
		AlphaTestEnable = FALSE;
		AlphaBlendEnable = FALSE;
		StencilEnable = FALSE;
		FogEnable = FALSE;
		VertexShader = compile vs_3_0 CardSolidVertex();
		PixelShader = compile ps_3_0 CardSolidPixel();
	}
}

technique CardBright
{
	pass P0
	{
		CullMode = NONE;
		ZEnable = TRUE;
		ZWriteEnable = FALSE;
		ZFunc = LESSEQUAL;
		AlphaTestEnable = FALSE;
		AlphaBlendEnable = TRUE;
		BlendOp = ADD;
		SrcBlend = ONE;
		DestBlend = ONE;
		StencilEnable = FALSE;
		FogEnable = FALSE;
		VertexShader = compile vs_3_0 CardBrightVertex();
		PixelShader = compile ps_3_0 CardBrightPixel();
	}
}
