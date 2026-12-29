// OpenBF2 engine shaders: the lamps that reach a place, with Direct3D 12. docs/lamps.md
//
// This stands before the text of each shader that calls bf2_lamps (openbf2_lamps.fxh): the lists below are the same for all draws of a picture, and an effect of Direct3D 9
// has no words for them. Geom/Lamps/Lamps.cpp writes them.

// Of the data: [0..2] a corner of each grid, 1 / metres of a cell; [3] how many lamps, and for openbf2_probelook.hlsl 8 and 3; [4..6] the grids of the probes; [7] whether there are probes (2: a light map does not say how much of the
// sky there is, they do), how much of their light comes, and by how many times a surface may get brighter by it, outside and inside; from [8] on four for each lamp. Of the cells: 24 bits where its lamps begin, 8 bits how many; after all cells the numbers of the lamps.
#if defined(BF2_LAMPS_IN_PROGRAM)
	RWStructuredBuffer<float4> bf2_lampData : register(u5);
	RWStructuredBuffer<uint> bf2_lampCells : register(u6);
	RWStructuredBuffer<uint> bf2_lampWalls : register(u7);
	#define BF2_LAMP_DATA(N) bf2_lampData[N]
	#define BF2_LAMP_CELL(N) bf2_lampCells[N]
	#define BF2_LAMP_WALL(N) bf2_lampWalls[N]
#else
	ByteAddressBuffer bf2_lampData : register(t16);
	ByteAddressBuffer bf2_lampCells : register(t17);
	ByteAddressBuffer bf2_lampWalls : register(t18);            // openbf2_lampwalls.hlsl
	#define BF2_LAMP_DATA(N) asfloat(bf2_lampData.Load4((N) * 16))
	#define BF2_LAMP_CELL(N) bf2_lampCells.Load((N) * 4)
	#define BF2_LAMP_WALL(N) bf2_lampWalls.Load((N) * 4)
	Texture2D<float4> bf2_probeLight : register(t19);           // openbf2_probes.hlsl
	Texture2D<float4> bf2_probeFar : register(t20);
#endif

#define BF2_LAMP_HEAD 8
#define BF2_LAMP_SIDE 128
#define BF2_LAMP_SLOTS 64                   // pictures of the walls about lamps; after them those of what moves
#define BF2_LAMP_MOVERS 256
#define BF2_LAMP_CELLS 49152

// A way as a place in a square: the eight faces of an octahedron laid flat.
float2 bf2_lampFold(float3 way)
{
	way /= abs(way.x) + abs(way.y) + abs(way.z);
	float2 at = way.y >= 0.0 ? way.xz : (1.0 - abs(way.zx)) * (way.xz >= 0.0 ? 1.0 : -1.0);
	return at * 0.5 + 0.5;
}

// How much of a lamp comes past the walls about it: four texels, each asked for itself. Two of them share a number, and a row of the picture has an even many.
// The flatter the light falls on the surface, the longer a texel is on it, and the softer it has to be told apart from what is in front. `begins`: the first texel of the picture, `side`: how many it
// has in a row; `own`: metres before the surface that do not count.
float bf2_lampPasses(uint begins, uint side, float3 fromLamp, float reach, float facing, float own)
{
	float away = length(fromLamp);
	float2 at = bf2_lampFold(fromLamp / max(away, 0.001)) * (side - 2.0) + 0.5, part = frac(at);
	uint2 cell = (uint2)at;
	uint first = begins + cell.y * side + cell.x;
	uint4 texel = uint4(first, first + 1, first + side, first + side + 1);
	uint4 both = uint4(BF2_LAMP_WALL(texel.x >> 1), BF2_LAMP_WALL(texel.y >> 1), BF2_LAMP_WALL(texel.z >> 1), BF2_LAMP_WALL(texel.w >> 1));
	float soft = reach / (2.8 * away / (side * max(facing, 0.12)) + 0.05), here = (away - own) / reach;
	float4 open = ((both >> ((texel & 1) * 16)) & 0xffff) / 65535.0;
	open = saturate((open - here) * soft + 1.0);
	return lerp(lerp(open.x, open.y, part.x), lerp(open.z, open.w, part.x), part.y);
}

// What a surface gives back of all lamps that reach it. `normal`: one long, or nothing for leaves and grass, which have none to speak of. `whom`: 1 what has a light map, 2 what moves.
float3 bf2_lamps(float3 place, float3 normal, float3 view, float3 paint, float gloss, float power, float whom)
{
	float3 sum = 0.0;
	[branch] if (BF2_LAMP_DATA(3).x > 0.5)
	{
		uint cell = 0xffffffff;
		[unroll] for (uint level = 0; level < 3; ++level)
		{
			float4 corner = BF2_LAMP_DATA(level);
			float3 at = (place - corner.xyz) * corner.w;
			if (cell == 0xffffffff && all(at >= 0.0) && at.x < 32.0 && at.y < 16.0 && at.z < 32.0)
				cell = (((level * 32 + (uint)at.z) * 16 + (uint)at.y) * 32) + (uint)at.x;
		}
		uint word = BF2_LAMP_CELL(min(cell, BF2_LAMP_CELLS - 1));       // a program of the card is lost when it reads past the end, and `?:` reads both
		if (cell == 0xffffffff)
			word = 0;
		uint first = BF2_LAMP_CELLS + (word >> 8), end = first + (word & 255);
		bool leaf = dot(normal, normal) < 0.25;
		[loop] for (uint n = first; n < end; ++n)
		{
			uint k = BF2_LAMP_HEAD + 4 * BF2_LAMP_CELL(n);
			float4 lamp = BF2_LAMP_DATA(k), more = BF2_LAMP_DATA(k + 3), cone = BF2_LAMP_DATA(k + 2);
			uint kind = asuint(more.z);
			float3 to = lamp.xyz - place, centre = to;
			if (kind & 8)                       // a line: what of it is nearest
			{
				centre += 0.5 * cone.xyz;
				to += cone.xyz * saturate(-dot(to, cone.xyz) / max(dot(cone.xyz, cone.xyz), 0.0001));
				cone = float4(0.0, 0.0, 0.0, -1.0);
			}
			float far = dot(to, to), fall = saturate(1.0 - far * lamp.w);
			if (fall <= 0.0 || (kind & (uint)whom) == 0)
				continue;
			float away = sqrt(far);
			float3 light = to / max(away, 0.001);
			float facing = leaf ? 0.6 : dot(normal, light);
			fall *= saturate(dot(-light, cone.xyz) - cone.w);
			if (facing <= 0.0 || fall <= 0.0)
				continue;
			float4 colour = BF2_LAMP_DATA(k + 1);
			if (colour.w > 0.0)
				fall *= fall / (1.0 + far * colour.w);
			uint slot = asuint(more.y);
			[branch] if (slot > 0)
				fall *= bf2_lampPasses((slot - 1) * BF2_LAMP_SIDE * BF2_LAMP_SIDE, BF2_LAMP_SIDE, normal * (0.025 * away + 0.04) - centre, more.x, facing, 0.0);
			// Soldiers and vehicles. What moves is not in the shadow of itself: the shapes that stand for it are not quite its own.
			uint moves = asuint(more.w);
			[branch] if (moves > 0 && whom < 3.5)
				fall *= bf2_lampPasses(BF2_LAMP_SLOTS * BF2_LAMP_SIDE * BF2_LAMP_SIDE + (moves - 1) * BF2_LAMP_MOVERS * BF2_LAMP_MOVERS, BF2_LAMP_MOVERS, normal * (0.012 * away + 0.03) - centre, more.x, facing, whom > 1.5 ? 0.45 : 0.0);
			float3 back = paint * facing;
			if (gloss > 0.0)
				back += gloss * pow(saturate(dot(normal, normalize(light + view))), max(power, 1.0));
			sum += colour.rgb * fall * back;
		}
	}
	return sum;
}

#if !defined(BF2_LAMPS_IN_PROGRAM)
#define PROBE_TAKES , sampler bf2_filter
#define PROBE_GIVES , bf2_filter
#define PROBE_LIGHT(UV) bf2_probeLight.SampleLevel(bf2_filter, UV, 0.0)
#define PROBE_FAR(UV) bf2_probeFar.SampleLevel(bf2_filter, UV, 0.0)
#define PROBE_GRID(N) BF2_LAMP_DATA(4 + (N))
#define PROBE_OPEN
#define PROBE_CORNERS (int)BF2_LAMP_DATA(3).y
#define PROBE_ROUNDS (int)BF2_LAMP_DATA(3).z
#include "openbf2_probelook.hlsl"

// 1: a light map counts, 0: probes and lamps stand in for it (openbf2.lamps.dynamic).
float bf2_lampsKeepMap() { return BF2_LAMP_DATA(7).x > 1.5 ? 0.0 : 1.0; }

// The light from all sides: `sky` where nothing is in its way, by how much of it the light map has here (`share`; less than 0: there is none, more than 1.5: it is worked in already), and what walls and
// ground throw back, in its colour and from its side. A room has to stay as
// dark as it is with Direct3D 9, or who has one of the two sees more: there a surface gets no more than [7].w times brighter, outside [7].z times, and what is left is another colour. `filter`: one that reads between
// texels, whichever.
float3 bf2_lampsRound(float3 place, float3 normal, float3 view, float3 sky, float share, sampler filter)
{
	float4 rules = BF2_LAMP_DATA(7);
	float3 all = share > 1.5 || share < 0.0 ? sky : sky * share;
	[branch] if (rules.x > 0.5)
	{
		float open, beyond;
		float4 say = ProbesSay(place, normal, view, open, beyond, filter);
		// Where no light map counts, it is asked all the same for what is too far away for a probe.
		float seen = share >= 0.0 && share <= 1.5 ? say.a - beyond * (1.0 - share) : say.a;
		sky = share > 1.5 ? sky : sky * (share < 0.0 || rules.x > 1.5 ? max(seen, 0.03) : share);
		float3 light = sky + say.rgb * rules.y;
		float before = dot(sky, float3(0.3, 0.59, 0.11)), after = dot(light, float3(0.3, 0.59, 0.11));
		// Under a roof, and under the sky. Without any light map (x above 1.5) there is nothing to hold it to, and what comes back is all that a dark corner has.
		float most = rules.x > 1.5 ? 1000.0 : lerp(rules.w, rules.z, saturate(open * 3.0 - 0.45));
		all = light * min(1.0, before * most / max(after, 0.0001));
	}
	return all;
}
#endif
