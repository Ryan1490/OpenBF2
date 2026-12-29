// OpenBF2 engine shaders: tracers that are lines of light (tracer.color). docs/effects.md, "Tracers that shine"
//
// Each is a line in the space of the eye, from its head back to where it was a moment before. For every point of the picture near it the shader looks for where the ray through that point and the
// line come closest: how far apart they are there says how bright it is, and how deep that is says what hides it. So it looks right from every side, also when it flies at the eye.
//
// Where the depth buffer can be read (Direct3D 11 and 12) walls and ground cut it off softly. Elsewhere the same picture is held against the depth buffer point by point.
//
// What spills over in the eye reaches far across the picture, and has nothing small in it: that of all of them together is drawn in a picture of its own with some 360 points from top to bottom, and laid over
// the scene before the lines themselves.
#undef OPENBF2_SHORT_SHADERS
#include "shaders/openbf2_scenedepth.fxh"

float4 TracerView : TracerView;         // 1 / the tangents of half the field of view; the size of a pixel of the picture
float4 TracerDepth : TracerDepth;       // the two numbers that turn the depth buffer into metres; the two that turn metres into its values
float4 TracerPixel : TracerPixel;       // metres that a pixel is wide, one metre away; z: that the picture is high there
float4 TracerDay : TracerDay;           // what smoke gets of the sun and the sky; w: 0 in the night, 1 in the middle of the day
float4 TracerSmall : TracerSmall;       // of the picture with the glow: the size of a pixel; how many there are

texture SceneDepth : SceneDepth;
sampler TracerDepthMap = sampler_state { Texture = <SceneDepth>; MinFilter = POINT; MagFilter = POINT; MipFilter = NONE; AddressU = CLAMP; AddressV = CLAMP; };
texture TracerGlow : TracerGlow;
sampler TracerGlowMap = sampler_state { Texture = <TracerGlow>; MinFilter = LINEAR; MagFilter = LINEAR; MipFilter = NONE; AddressU = CLAMP; AddressV = CLAMP; };

// How far its light is seen about it: a half more than its halo, and as a lens has it never less than some points of the picture.
#define TRACER_WIDE 1.5
#define TRACER_LEAST 20.0

struct TracerIn
{
	float4 tail : POSITION;             // to the right, upwards, and deep: metres from the eye; w: how thick what burns is, from its middle
	float4 head : TEXCOORD0;            // w: the same of its halo
	float4 light : TEXCOORD1;           // how much of it comes through mist and smoke is in it; w: how bright the halo is
	float4 corner : TEXCOORD2;          // -1 at the tail, 1 at the head; -1 and 1 at its sides; how much of its light is left at the tail; how thick it may look, metres one metre away
	float4 glow : TEXCOORD3;            // of what spills over its edges: how strong, how large; how far it is seen, metres one metre away
};
struct TracerOut
{
	float4 clip : POSITION;
	float4 at : TEXCOORD0;              // the ray, one metre deep; the place in the picture
	float4 tail : TEXCOORD1;
	float4 head : TEXCOORD2;
	float4 light : TEXCOORD3;
	float4 left : TEXCOORD4;            // y: how thick it may look; z, w: how strong its glow is, how large
};

// `reach`: how far to the side it goes, at the tail and at the head, metres one metre away.
TracerOut CornerOf(TracerIn input, float2 reach, float2 pixel)
{
	TracerOut output;
	float2 from = input.tail.xy / input.tail.z, to = input.head.xy / input.head.z, along = to - from;
	float whole = length(along), largest = max(reach.x, reach.y);
	along = whole > 0.00001 ? along / whole : float2(1.0, 0.0);
	if (whole < 4.0 * largest)          // seen from its end: one circle in the other
		reach = largest;
	float2 place = input.corner.x > 0.0 ? to + along * reach.y : from - along * reach.x;
	place += float2(-along.y, along.x) * input.corner.y * (input.corner.x > 0.0 ? reach.y : reach.x);
	output.clip = float4(place * TracerView.xy, 0.0, 1.0);
	output.at = float4(place, output.clip.xy * float2(0.5, -0.5) + 0.5 + 0.5 * pixel);
	output.tail = input.tail;
	output.head = input.head;
	output.light = input.light;
	output.left = float4(input.corner.zw, input.glow.xy);
	return output;
}

TracerOut TracerCorner(TracerIn input)
{
	float least = TRACER_LEAST * TracerPixel.x, wide = TRACER_WIDE * input.head.w;
	return CornerOf(input, float2(max(wide / input.tail.z, least), max(wide / input.head.z, least)), TracerView.zw);
}

// Nothing for one without a glow. The ray goes through the middle of a point: here half a point is seen.
TracerOut GlowCorner(TracerIn input)
{
	TracerOut output = CornerOf(input, input.glow.zz, TracerSmall.xy);
	output.at.xy += TracerSmall.xy * float2(1.0, -1.0) / TracerView.xy;
	return output;
}

// Of the line, where the ray through that point comes nearest: the place, metres along the ray; metres from its head to the ray; how white it is there.
struct TracerNear
{
	float3 at;
	float metres, off, hot;
	// Of the stretch of it whose light gets to that point, which is as long as it is far away: its middle, how much light it gives, its two ends (0 at the tail, 1 at the head); how far the line is in the picture, metres one metre away. Seen from
	// its end all of the line is in one place, and the nearest point leaps from one end to the other: its light alone would leave an edge about a ball of air.
	float3 middle;
	float gives, beside;
	float2 stretch;
};

// Where on the line, 0 at the tail and 1 at the head, which counts when one looks along it. By cross products: these are exact right before the eye, too, where the difference of two large numbers is
// some centimetres off and a line some millimetres thick would not be seen at all.
float NearestOn(float3 ray, float3 tail, float3 along, float whole, float each)
{
	float3 across = cross(ray, along);
	float turned = dot(across, across), least = 0.000001 * whole * each + 0.0000001;
	return saturate((least - dot(across, cross(ray, tail))) / (turned + least));
}

// Its light on the way to the eye through that point; of what burns (x), of the halo (y).
float2 Burns(TracerOut input, out TracerNear near_)
{
	float3 ray = float3(input.at.xy, 1.0), along = input.head.xyz - input.tail.xyz;
	float whole = dot(along, along), each = dot(ray, ray);
	float s = NearestOn(ray, input.tail.xyz, along, whole, each);
	float3 at = input.tail.xyz + along * s;
	float there = at.z;
	float3 beside = at - ray * (dot(ray, at) / each);
	float away = length(beside), pixel = TracerPixel.x * max(there, 0.01);
	// Thinner than a point of the picture it stays as thick as one, and gets darker instead: no part of it comes and goes.
	float thick = input.tail.w * lerp(0.4, 1.0, s), wide = max(thick, pixel);
	float2 from = input.tail.xy / input.tail.z, seen = input.head.xy / input.head.z - from, place = input.at.xy - from;
	float longest = max(length(seen), 0.000001), t = dot(place, seen) / (longest * longest);
	near_.beside = length(place - seen * saturate(t));
	float stretch = max(near_.beside, 0.006 * TracerPixel.z) / longest;
	float3 on = saturate(float3(t - stretch, 0.0, t + stretch));
	on.y = 0.5 * (on.x + on.z);
	on *= input.tail.z / (input.head.z - on * (input.head.z - input.tail.z));       // of the picture, and now of the line itself
	near_.middle = input.tail.xyz + along * on.y;
	near_.stretch = on.xz;
	// What lies one behind the other adds up: whoever looks along it, from behind or from before, sees a larger and a brighter point.
	float3 turned = cross(near_.middle, along);
	float slants = sqrt(dot(turned, turned) / max(whole * dot(near_.middle, near_.middle), 0.0000001));
	float behind = min(sqrt(whole), wide / max(slants, 0.005)) / wide, along_ = saturate((behind - 1.0) * 0.12);
	wide = min(wide * (1.0 + 0.9 * along_), max(input.left.y * there, 1.2 * pixel));
	float ends = 1.0 + 1.2 * along_, more = ends * lerp(input.left.x, 1.0, s * s);
	near_.gives = ends * lerp(input.left.x, 1.0, (on.x * on.x + on.x * on.z + on.z * on.z) / 3.0);
	float deep = max(near_.middle.z, 0.01), inside = saturate(1.0 - near_.beside / max(min(TRACER_WIDE * input.head.w / deep, 14.0 * input.left.y), TRACER_LEAST * TracerPixel.x)), beyond = 1.0 - inside;
	float halo = (inside * inside / (1.0 + 45.0 * beyond * beyond) + 0.09 * inside * inside * inside) * near_.gives;
	// What burns is at its head.
	float3 off = input.head.xyz - ray * (dot(ray, input.head.xyz) / each);
	float ball = saturate(1.0 - 2.2 * length(off) / max(TRACER_WIDE * input.head.w, TRACER_LEAST * TracerPixel.x * max(input.head.z, 0.01)));
	halo += 0.55 * ends * ball * ball * ball;
	near_.at = at;
	near_.metres = length(at);
	near_.off = length(off);
	// White-hot in the middle however thin it is, most of all at its head; its own colour at the edge and towards the tail.
	float bell = away * away / (wide * wide);
	near_.hot = 0.85 * exp(-1.5 * bell) * (0.25 + 0.75 * s * s);
	return float2(exp(-bell) * lerp(0.62, 1.0, saturate(thick / wide)) * more, halo * lerp(0.4, 1.0, saturate(input.tail.w * lerp(0.4, 1.0, 0.5 * (on.x + on.z)) / (TracerPixel.x * deep))));
}

float4 Shone(TracerOut input, float2 burns, TracerNear near_)
{
	float full = max(input.light.r, max(input.light.g, input.light.b));
	// What burns stands before the sky, however bright that is, and near to it so does its halo: only added to the light of the day it would be white, too.
	float covers = saturate(burns.x * 1.5 + 1.5 * input.light.w * burns.y) * saturate(full);
	float3 hot = lerp(input.light.rgb, full, near_.hot);
	float clear = AirClarity(near_.metres);
	return float4((hot * burns.x * 2.4 + input.light.rgb * input.light.w * burns.y) * clear, covers * clear);
}

float SceneAt(float2 uv)
{
	return TracerDepth.y / (ProjectedDepth(tex2Dlod(TracerDepthMap, float4(uv, 0.0, 0.0)).r, TracerDepth.xy) - TracerDepth.x);
}

// Whether one sees that place, 0 to 1; `soft`: over how many metres it goes out of sight.
float Shows(float3 at, float soft)
{
	float2 uv = at.xy / max(at.z, 0.01) * TracerView.xy * float2(0.5, -0.5) + 0.5 + 0.5 * TracerView.zw;
	return saturate((SceneAt(saturate(uv)) - at.z) / (0.1 + 0.004 * at.z + soft) + 1.0);
}

// How much one sees of the stretch whose light gets to this point: six places of it, others for each point of the picture. With one alone the glow would end at a straight edge where the line goes
// behind a wall or into the ground.
float ShowsOf(TracerOut input, TracerNear near_)
{
	float3 along = input.head.xyz - input.tail.xyz;
	float grain = frac(52.9829189 * frac(dot(floor(input.at.zw * TracerSmall.zw), float2(0.06711056, 0.00583715)))), soft = 0.12 * (near_.stretch.y - near_.stretch.x) * length(along);
	float3 on = lerp(near_.stretch.x, near_.stretch.y, (float3(0.0, 1.0, 2.0) + grain) / 6.0), then = on + 0.5 * (near_.stretch.y - near_.stretch.x);
	return (Shows(input.tail.xyz + along * on.x, soft) + Shows(input.tail.xyz + along * on.y, soft) + Shows(input.tail.xyz + along * on.z, soft)
		+ Shows(input.tail.xyz + along * then.x, soft) + Shows(input.tail.xyz + along * then.y, soft) + Shows(input.tail.xyz + along * then.z, soft)) / 6.0;
}

// What spills over in an eye or a lens: three bells, each wider than the one before. `away`: in heights of the picture. Round at the top, over as much as half a point: a sharp one would be a string of
// beads along a slanted line.
float Spills(float away, float size)
{
	away = sqrt(away * away + 0.25 * TracerSmall.y * TracerSmall.y);
	return dot(exp(-away / (float3(0.006, 0.017, 0.05) * size)), float3(0.55, 0.28, 0.17));
}
// Less of it for a thin one that is far away, but never nothing: across a valley one still sees them shine.
float Slim(float heights) { return pow(clamp(heights / 0.0011, 0.12, 1.6), 0.55); }

// It lies over whatever stands before the tracer, too, as long as the place that it comes from is seen. In the middle of the day its colour would be lost in that of the sky: it takes some of that away.
float4 Glow(TracerOut input, TracerNear near_)
{
	float here = 1.0 / (TracerPixel.z * max(near_.middle.z, 0.01)), head = 1.0 / (TracerPixel.z * max(input.head.z, 0.01));
	float shines = 0.55 * Spills(near_.beside / TracerPixel.z, input.left.w) * Slim(input.tail.w * here) * near_.gives * ShowsOf(input, near_)
		+ 0.75 * Spills(near_.off * head, 1.35 * input.left.w) * Slim(input.tail.w * head) * Shows(input.head.xyz, 0.0);
	// Right before the eye the line itself is enough, and in the middle of the day it takes more to be seen.
	shines *= input.left.z * lerp(0.3, 1.0, saturate((near_.middle.z - 1.0) / 14.0)) * (1.0 + 0.7 * TracerDay.w);
	float full = max(max(input.light.r, max(input.light.g, input.light.b)), 0.001);
	return float4(0.5 * (input.light.rgb + input.light.rgb * input.light.rgb / full) * shines, min((0.33 + 0.3 * TracerDay.w) * shines, 0.85) * saturate(full)) * AirClarity(near_.metres);
}

float4 TracerSeen(TracerOut input) : COLOR0
{
	TracerNear near_;
	float2 burns = Burns(input, near_);
	float there = near_.at.z, before = SceneAt(input.at.zw) - there;
	burns *= saturate(before / float2(0.08 + 0.004 * there, 0.7 * input.head.w + 0.05) + 1.0);
	clip(max(burns.x, burns.y) - 0.0005);
	return Shone(input, burns, near_);
}

// Into the picture of its own; there its alpha is what is left of the scene.
float4 GlowSeen(TracerOut input) : COLOR0
{
	TracerNear near_;
	Burns(input, near_);
	float4 glow = Glow(input, near_);
	clip(max(glow.r, max(glow.g, glow.b)) - 0.0004);
	return glow;
}

struct GlowPlace
{
	float4 clip : POSITION;
	float2 uv : TEXCOORD0;
};
GlowPlace LayCorner(float4 at : POSITION)
{
	GlowPlace output;
	output.clip = float4(at.xy, 0.0, 1.0);
	output.uv = at.xy * float2(0.5, -0.5) + 0.5 + 0.5 * TracerView.zw;
	return output;
}

// Over the scene. A smooth curve through its points, sixteen of them in four looks: straight lines from one to the next would show.
float4 LaySeen(GlowPlace input) : COLOR0
{
	float2 at = input.uv * TracerSmall.zw - 0.5, first = floor(at), t = at - first, u = 1.0 - t;
	float2 second = (4.0 + t * t * (3.0 * t - 6.0)) / 6.0, last = t * t * t / 6.0, low = u * u * u / 6.0 + second, high = 1.0 - low;
	float2 from = (first - 0.5 + second / low) * TracerSmall.xy, to = (first + 1.5 + last / high) * TracerSmall.xy;
	float4 glow = (tex2Dlod(TracerGlowMap, float4(from, 0.0, 0.0)) * low.x + tex2Dlod(TracerGlowMap, float4(to.x, from.y, 0.0, 0.0)) * high.x) * low.y
		+ (tex2Dlod(TracerGlowMap, float4(from.x, to.y, 0.0, 0.0)) * low.x + tex2Dlod(TracerGlowMap, float4(to, 0.0, 0.0)) * high.x) * high.y;
	clip(max(glow.r, max(glow.g, glow.b)) - 0.0004);
	return glow;
}

struct TracerHeld
{
	float4 color : COLOR0;
	float depth : DEPTH;
};

TracerHeld TracerAgainst(TracerOut input)
{
	TracerHeld output;
	TracerNear near_;
	float2 burns = Burns(input, near_);
	float there = near_.at.z;
	clip(max(burns.x, burns.y) - 0.0005);
	output.color = Shone(input, burns, near_);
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
	float whole = dot(along, along), each = dot(ray, ray);
	float s = NearestOn(ray, input.tail.xyz, along, whole, each);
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

technique TracersGlow
{
	pass P0
	{
		CullMode = NONE;
		ZEnable = FALSE;
		ZWriteEnable = FALSE;
		AlphaTestEnable = FALSE;
		StencilEnable = FALSE;
		FogEnable = FALSE;
		AlphaBlendEnable = TRUE;
		SrcBlend = ONE;
		DestBlend = INVSRCALPHA;
		SeparateAlphaBlendEnable = TRUE;
		SrcBlendAlpha = ZERO;
		DestBlendAlpha = INVSRCALPHA;
		VertexShader = compile vs_3_0 GlowCorner();
		PixelShader = compile ps_3_0 GlowSeen();
	}
}
technique TracersLay
{
	pass P0
	{
		CullMode = NONE;
		ZEnable = FALSE;
		ZWriteEnable = FALSE;
		AlphaTestEnable = FALSE;
		StencilEnable = FALSE;
		FogEnable = FALSE;
		AlphaBlendEnable = TRUE;
		SrcBlend = ONE;
		DestBlend = SRCALPHA;
		SeparateAlphaBlendEnable = FALSE;
		ColorWriteEnable = RED | GREEN | BLUE;
		VertexShader = compile vs_3_0 LayCorner();
		PixelShader = compile ps_3_0 LaySeen();
	}
}
TRACER_PASS(TracersRead, FALSE, TracerSeen)
TRACER_PASS(TracersHeld, TRUE, TracerAgainst)
TRACER_PASS(ThreadsRead, FALSE, ThreadSeen)
TRACER_PASS(ThreadsHeld, TRUE, ThreadAgainst)
