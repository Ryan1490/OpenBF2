// OpenBF2 engine shaders: tracers that are lines of light (tracer.color). docs/effects.md, "Tracers that shine"
//
// Each is a line in the space of the eye, from its head back to where it was a moment before. For every point of the picture near it the shader looks for where the ray through that point and the
// line come closest: how far apart they are there says how bright it is, and how deep that is says what hides it. So it looks right from every side, also when it flies at the eye.
//
// Where the depth buffer can be read (Direct3D 11 and 12) walls and ground cut it off softly. Elsewhere the same picture is held against the depth buffer point by point.
#undef OPENBF2_SHORT_SHADERS
#include "shaders/openbf2_scenedepth.fxh"

float4 TracerView : TracerView;         // 1 / the tangents of half the field of view; the size of a pixel of the picture
float4 TracerDepth : TracerDepth;       // the two numbers that turn the depth buffer into metres; the two that turn metres into its values
float4 TracerPixel : TracerPixel;       // metres that a pixel is wide, one metre away
float4 TracerDay : TracerDay;           // what smoke gets of the sun and the sky

texture SceneDepth : SceneDepth;
sampler TracerDepthMap = sampler_state { Texture = <SceneDepth>; MinFilter = POINT; MagFilter = POINT; MipFilter = NONE; AddressU = CLAMP; AddressV = CLAMP; };

// How far its light is seen about it: a half more than its halo, and as a lens has it never less than some points of the picture.
#define TRACER_WIDE 1.5
#define TRACER_LEAST 20.0

struct TracerIn
{
	float4 tail : POSITION;             // to the right, upwards, and deep: metres from the eye; w: how thick what burns is, from its middle
	float4 head : TEXCOORD0;            // w: the same of its halo
	float4 light : TEXCOORD1;           // how much of it comes through mist and smoke is in it; w: how bright the halo is
	float4 corner : TEXCOORD2;          // -1 at the tail, 1 at the head; -1 and 1 at its sides; how much of its light is left at the tail; how thick it may look, metres one metre away
};
struct TracerOut
{
	float4 clip : POSITION;
	float4 at : TEXCOORD0;              // the ray, one metre deep; the place in the picture
	float4 tail : TEXCOORD1;
	float4 head : TEXCOORD2;
	float4 light : TEXCOORD3;
	float2 left : TEXCOORD4;            // y: how thick it may look
};

TracerOut TracerCorner(TracerIn input)
{
	TracerOut output;
	float2 from = input.tail.xy / input.tail.z, to = input.head.xy / input.head.z, along = to - from;
	float whole = length(along), least = TRACER_LEAST * TracerPixel.x, wide = TRACER_WIDE * input.head.w;
	float2 reach = float2(max(wide / input.tail.z, least), max(wide / input.head.z, least));
	float largest = max(reach.x, reach.y);
	along = whole > 0.00001 ? along / whole : float2(1.0, 0.0);
	if (whole < 4.0 * largest)          // seen from its end: one circle in the other
		reach = largest;
	float2 place = input.corner.x > 0.0 ? to + along * reach.y : from - along * reach.x;
	place += float2(-along.y, along.x) * input.corner.y * (input.corner.x > 0.0 ? reach.y : reach.x);
	output.clip = float4(place * TracerView.xy, 0.0, 1.0);
	output.at = float4(place, output.clip.xy * float2(0.5, -0.5) + 0.5 + 0.5 * TracerView.zw);
	output.tail = input.tail;
	output.head = input.head;
	output.light = input.light;
	output.left = input.corner.zw;
	return output;
}

// Its light on the way to the eye through that point; of what burns (x), of the halo (y). `there`: metres deep; `metres`: along the ray.
float2 Burns(TracerOut input, out float there, out float metres)
{
	float3 ray = float3(input.at.xy, 1.0), along = input.head.xyz - input.tail.xyz;
	float whole = dot(along, along), each = dot(ray, ray), both = dot(ray, along);
	float turned = max(whole * each - both * both, 0.0), least = 0.0001 * whole * each;
	// 0 at the tail, 1 at the head, which counts when the line goes the way of the ray
	float s = saturate((both * dot(ray, input.tail.xyz) - each * dot(along, input.tail.xyz) + least) / max(turned, least + 0.0000001));
	float3 at = input.tail.xyz + along * s;
	there = at.z;
	float3 beside = at - ray * (dot(ray, at) / each);
	metres = length(at);
	float away = length(beside), pixel = TracerPixel.x * max(there, 0.01);
	// Thinner than a point of the picture it stays as thick as one, and gets darker instead: no part of it comes and goes.
	float thick = input.tail.w * lerp(0.4, 1.0, s), wide = max(thick, 0.8 * pixel), reach = max(TRACER_WIDE * input.head.w, TRACER_LEAST * pixel);
	// What lies one behind the other adds up: whoever looks along it, from behind or from before, sees a larger and a brighter point.
	float slants = sqrt(turned / max(whole * each, 0.0000001));
	float behind = min(sqrt(whole), wide / max(slants, 0.005)) / wide, along_ = saturate((behind - 1.0) * 0.12);
	wide = min(wide * (1.0 + 0.9 * along_), max(input.left.y * there, 1.2 * pixel));
	reach = min(reach, max(14.0 * input.left.y * there, TRACER_LEAST * pixel));
	float more = (1.0 + 1.2 * along_) * lerp(input.left.x, 1.0, s * s);
	float inside = saturate(1.0 - away / reach), beyond = 1.0 - inside;
	float halo = (inside * inside / (1.0 + 45.0 * beyond * beyond) + 0.09 * inside * inside * inside) * more;
	// What burns is at its head.
	float3 off = input.head.xyz - ray * (dot(ray, input.head.xyz) / each);
	float ball = saturate(1.0 - 2.2 * length(off) / max(TRACER_WIDE * input.head.w, TRACER_LEAST * TracerPixel.x * max(input.head.z, 0.01)));
	halo += 0.55 * (1.0 + 1.2 * along_) * ball * ball * ball;
	return float2(exp(-away * away / (wide * wide)) * lerp(0.45, 1.0, saturate(thick / wide)) * more, halo * lerp(0.4, 1.0, saturate(thick / wide)));
}

float4 Shone(TracerOut input, float2 burns, float metres)
{
	float full = max(input.light.r, max(input.light.g, input.light.b));
	// White in the middle, in its own colour at its edge. What burns stands before the sky, however bright that is, and near to it so does its halo: only added to the light of the day it would be white, too.
	float covers = saturate(burns.x * 1.5 + 1.5 * input.light.w * burns.y) * saturate(full);
	float3 hot = lerp(input.light.rgb, full, 0.65 * saturate(burns.x * burns.x));
	float clear = AirClarity(metres);
	return float4((hot * burns.x * 2.4 + input.light.rgb * input.light.w * burns.y) * clear, covers * clear);
}

float4 TracerSeen(TracerOut input) : COLOR0
{
	float there, metres;
	float2 burns = Burns(input, there, metres);
	float scene = TracerDepth.y / (ProjectedDepth(tex2Dlod(TracerDepthMap, float4(input.at.zw, 0.0, 0.0)).r, TracerDepth.xy) - TracerDepth.x);
	float before = scene - there;
	burns *= saturate(before / float2(0.08 + 0.004 * there, 0.7 * input.head.w + 0.05) + 1.0);
	clip(max(burns.x, burns.y) - 0.0005);
	return Shone(input, burns, metres);
}

struct TracerHeld
{
	float4 color : COLOR0;
	float depth : DEPTH;
};

TracerHeld TracerAgainst(TracerOut input)
{
	TracerHeld output;
	float there, metres;
	float2 burns = Burns(input, there, metres);
	clip(max(burns.x, burns.y) - 0.0005);
	output.color = Shone(input, burns, metres);
	#if OPENBF2_DEPTH == 1
		output.depth = SurfaceDepth(there + 1.0);
	#else
		output.depth = saturate(TracerDepth.z + TracerDepth.w / max(there, 0.01));
	#endif
	return output;
}

// The thread of smoke behind a heavy one. As above, but for: head.w how wide it gets, light.x and y how old its two ends are, light.z how much it covers.
float4 Thread(TracerOut input, out float there)
{
	float3 ray = float3(input.at.xy, 1.0), along = input.head.xyz - input.tail.xyz;
	float whole = dot(along, along), each = dot(ray, ray), both = dot(ray, along);
	float turned = max(whole * each - both * both, 0.0), least = 0.0001 * whole * each;
	float s = saturate((both * dot(ray, input.tail.xyz) - each * dot(along, input.tail.xyz) + least) / max(turned, least + 0.0000001));
	float3 at = input.tail.xyz + along * s;
	there = at.z;
	float away = length(at - ray * (dot(ray, at) / each)), age = lerp(input.light.y, input.light.x, s), pixel = TracerPixel.x * max(there, 0.01);
	float full = lerp(input.tail.w, input.head.w, sqrt(age)), wide = max(full, 0.9 * pixel);
	float left = saturate(1.0 - age), waves = 0.75 + 0.25 * sin(s * sqrt(whole) * 1.7 + 6.0 * age);
	float covers = input.light.z * left * sqrt(left) * waves * exp(-away * away / (wide * wide)) * saturate(full / wide) * saturate((there - 1.5) * 0.4);
	float clear = AirClarity(length(at));
	return float4(lerp(FogColor.rgb, TracerDay.rgb, clear) * covers, covers);
}

float4 ThreadSeen(TracerOut input) : COLOR0
{
	float there;
	float4 smoke = Thread(input, there);
	float scene = TracerDepth.y / (ProjectedDepth(tex2Dlod(TracerDepthMap, float4(input.at.zw, 0.0, 0.0)).r, TracerDepth.xy) - TracerDepth.x);
	return smoke * saturate((scene - there) / 0.25 + 0.5);
}

TracerHeld ThreadAgainst(TracerOut input)
{
	TracerHeld output;
	float there;
	output.color = Thread(input, there);
	#if OPENBF2_DEPTH == 1
		output.depth = SurfaceDepth(there + 1.0);
	#else
		output.depth = saturate(TracerDepth.z + TracerDepth.w / max(there, 0.01));
	#endif
	return output;
}

#define TRACER_PASS(NAME, HOLDS, PIXEL) \
	technique NAME \
	{ \
		pass P0 \
		{ \
			CullMode = NONE; \
			ZEnable = HOLDS; \
			ZFunc = LESSEQUAL; \
			ZWriteEnable = FALSE; \
			AlphaTestEnable = FALSE; \
			AlphaBlendEnable = TRUE; \
			SrcBlend = ONE; \
			DestBlend = INVSRCALPHA; \
			SeparateAlphaBlendEnable = FALSE; \
			StencilEnable = FALSE; \
			FogEnable = FALSE; \
			ColorWriteEnable = RED | GREEN | BLUE; \
			VertexShader = compile vs_3_0 TracerCorner(); \
			PixelShader = compile ps_3_0 PIXEL(); \
		} \
	}

TRACER_PASS(TracersRead, FALSE, TracerSeen)
TRACER_PASS(TracersHeld, TRUE, TracerAgainst)
TRACER_PASS(ThreadsRead, FALSE, ThreadSeen)
TRACER_PASS(ThreadsHeld, TRUE, ThreadAgainst)
