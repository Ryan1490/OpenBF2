// OpenBF2 engine shaders: the light at the probes about the player, for Geom/Lamps/Probes.cpp. docs/lamps.md
//
// A group works at one probe: 64 lines go out in all ways, each finds a face, or the sky. What the face gives back is what the sun, the sky and the lamps give to it, and what the
// probes there said before: so light goes from wall to wall, one more with each round.

#include "openbf2_lamptrace.hlsl"

cbuffer Run : register(b0)
{
	float4 Corner;          // the first probe of the grid in whole steps, and metres of a step
	float4 Sun;             // the way to it; w: how far the lines go, metres
	float4 SunColour;       // w: the least that a new round counts
	float4 SkyColour;       // w: metres from which on a wall does not hide the sky any more, as in the light maps
	uint4 What;             // the grid, the first of its rows, the nodes of the tree, and whether there are lamps
	float4 Turn;            // of all lines, another one with each picture
	float4 Grids[3];        // Corner of each
};
Texture2D<float4> LightBefore : register(t0);
Texture2D<float4> FarBefore : register(t1);
SamplerState Between : register(s1);

#define PROBE_LIGHT(UV) LightBefore.SampleLevel(Between, UV, 0.0)
#define PROBE_FAR(UV) FarBefore.SampleLevel(Between, UV, 0.0)
#define PROBE_GRID(N) Grids[N]
#include "openbf2_probelook.hlsl"
#define BF2_LAMPS_IN_PROGRAM
#include "openbf2_lamps.hlsl"

#define LINES 64
#define LIGHT_ROW (PROBE_ACROSS * PROBE_HIGH * PROBE_LIGHT_SIDE)
#define FAR_ROW (PROBE_ACROSS * PROBE_HIGH * PROBE_FAR_SIDE)

RWStructuredBuffer<uint2> LightTexels : register(u0);      // four halves
RWStructuredBuffer<uint> FarTexels : register(u3);         // two
RWStructuredBuffer<uint> Known : register(u4);             // of each probe: which place it is for, and how often it was worked at

groupshared float4 Came[LINES];         // light, and metres; less than 0 from behind a face
groupshared float3 Ways[LINES];
groupshared float Sky[LINES];

uint Packed(int3 cell) { return ((uint)(cell.x * 73856093) ^ (uint)(cell.y * 19349663) ^ (uint)(cell.z * 83492791)) & 0xffffff; }

float3 Turned(float3 way, float4 turn) { return way + 2.0 * cross(turn.xyz, cross(turn.xyz, way) + turn.w * way); }

float3 WayOf(uint ray, float4 turn)
{
	float up = 1.0 - (2.0 * ray + 1.0) / LINES, round = 2.39996323 * ray, flat = sqrt(saturate(1.0 - up * up));
	return Turned(float3(cos(round) * flat, up, sin(round) * flat), turn);
}

float3 ColourOf(uint packed) { return float3(packed & 255, (packed >> 8) & 255, (packed >> 16) & 255) / 255.0; }

// What a face gives back.
float3 LightOf(TreeFace f, float3 place, float3 way, out bool behind)
{
	float3 normal = normalize(cross(f.a, f.b));
	behind = dot(normal, way) > 0.0;
	if (behind)
		normal = -normal;
	place += normal * 0.03;
	uint other;
	float cosine = dot(normal, Sun.xyz);
	float3 light = 0.0;
	[branch] if (cosine > 0.0 && Meets(place, Sun.xyz, 0.02, 400.0, 0, What.z, true, other) >= 400.0)
		light = SunColour.rgb * cosine;
	float none;
	float4 more = ProbesSay(place, normal, normal, none, none);
	light += more.rgb + SkyColour.rgb * more.a;
	[branch] if (What.w > 0)
		light += bf2_lamps(place, normal, normal, 1.0, 0.0, 1.0, 4.0);      // those that burn on: a flash is over before it comes round
	return ColourOf(f.colour) * light;
}

[numthreads(LINES, 1, 1)]
void main(uint3 group : SV_GroupID, uint3 thread : SV_GroupThreadID)
{
	int grid = (int)What.x;
	int3 slot = int3(group.x % PROBE_ACROSS, group.x / PROBE_ACROSS, (What.y + group.y) % PROBE_ACROSS);
	int3 corner = (int3)Corner.xyz, cell = corner + ProbeWrap(slot - corner);
	float3 place = cell * Corner.w;
	uint ray = thread.x, face;
	float3 way = WayOf(ray, Turn);
	float reach = Sun.w, away = Meets(place, way, 0.0, reach, 0, What.z, false, face);
	float4 came = float4(0.0, 0.0, 0.0, away);
	[branch] if (face != 0xffffffff)
	{
		bool behind;
		came.rgb = min(LightOf(Faces[face], place + way * away, way, behind), 8.0);
		if (behind && away < 1.0)
			came = float4(0.0, 0.0, 0.0, -away);        // inside of a wall
	}
	Came[ray] = came;
	Ways[ray] = way;
	Sky[ray] = way.y > 0.0 && (face == 0xffffffff || away > SkyColour.w) ? 1.0 : 0.0;
	uint probe = ((uint)grid * PROBE_ACROSS + slot.z) * PROBE_ACROSS * PROBE_HIGH + group.x;
	uint known = Known[probe], times = (known >> 24) == 0 || (known & 0xffffff) != Packed(cell) ? 0 : known >> 24;
	GroupMemoryBarrierWithGroupSync();

	float share = max(1.0 / (times + 1.0), SunColour.w);
	uint i;
	uint2 corner2 = uint2(group.x, (uint)grid * PROBE_ACROSS + slot.z);

	// The light: 36 texels, one for a thread, and their copies on the border.
	if (ray < 36)
	{
		uint2 inner = uint2(ray % 6, ray / 6) + 1;
		float3 normal = ProbeUnfold(((float2)inner - 0.5) / 6.0 * 2.0 - 1.0);
		float4 sum = 0.0;
		float all = 0.0;
		for (i = 0; i < LINES; ++i)
		{
			float weight = max(dot(normal, Ways[i]), 0.0);
			sum += weight * float4(Came[i].rgb, Sky[i]);
			all += weight;
		}
		sum /= max(all, 0.0001);
		uint at = (corner2.y * PROBE_LIGHT_SIDE + inner.y) * LIGHT_ROW + corner2.x * PROBE_LIGHT_SIDE + inner.x;
		uint2 old = LightTexels[at];
		float4 before = float4(f16tof32(old.x), f16tof32(old.x >> 16), f16tof32(old.y), f16tof32(old.y >> 16));
		sum = lerp(before, sum, times == 0 ? 1.0 : share);
		uint2 texel = uint2(f32tof16(sum.r) | (f32tof16(sum.g) << 16), f32tof16(sum.b) | (f32tof16(sum.a) << 16));
		LightTexels[at] = texel;
		uint base = corner2.y * PROBE_LIGHT_SIDE * LIGHT_ROW + corner2.x * PROBE_LIGHT_SIDE;
		bool2 low = inner == 1, high = inner == 6;
		if (low.x || high.x) LightTexels[base + (7 - inner.y) * LIGHT_ROW + (low.x ? 0 : 7)] = texel;
		if (low.y || high.y) LightTexels[base + (low.y ? 0 : 7) * LIGHT_ROW + 7 - inner.x] = texel;
		if ((low.x || high.x) && (low.y || high.y)) LightTexels[base + (low.y ? 7 : 0) * LIGHT_ROW + (low.x ? 7 : 0)] = texel;
	}

	// How far one sees: 196 texels. A probe that sits on a face, or in a wall, says that it sees nothing: the others about a place have better sight of it.
	float most = 1.5 * 1.7320508 * Corner.w, close = 1000.0;
	for (i = 0; i < LINES; ++i)
		close = min(close, abs(Came[i].w));
	bool fit = close > 0.06 * Corner.w;
	for (uint n = ray; n < 196; n += LINES)
	{
		uint2 inner = uint2(n % 14, n / 14) + 1;
		float3 normal = ProbeUnfold(((float2)inner - 0.5) / 14.0 * 2.0 - 1.0);
		float2 sum = 0.0;
		float all = 0.0;
		for (i = 0; i < LINES; ++i)
		{
			float weight = pow(max(dot(normal, Ways[i]), 0.0), 40.0), far = fit ? min(max(Came[i].w, 0.0), most) : 0.0;
			sum += weight * float2(far, far * far);
			all += weight;
		}
		uint at = (corner2.y * PROBE_FAR_SIDE + inner.y) * FAR_ROW + corner2.x * PROBE_FAR_SIDE + inner.x, old = FarTexels[at];
		float2 before = float2(f16tof32(old), f16tof32(old >> 16));
		sum = all > 0.0001 ? lerp(before, sum / all, times == 0 ? 1.0 : share) : before;
		uint texel = f32tof16(sum.x) | (f32tof16(sum.y) << 16), base = corner2.y * PROBE_FAR_SIDE * FAR_ROW + corner2.x * PROBE_FAR_SIDE;
		FarTexels[at] = texel;
		bool2 low = inner == 1, high = inner == 14;
		if (low.x || high.x) FarTexels[base + (15 - inner.y) * FAR_ROW + (low.x ? 0 : 15)] = texel;
		if (low.y || high.y) FarTexels[base + (low.y ? 0 : 15) * FAR_ROW + 15 - inner.x] = texel;
		if ((low.x || high.x) && (low.y || high.y)) FarTexels[base + (low.y ? 15 : 0) * FAR_ROW + (low.x ? 15 : 0)] = texel;
	}
	if (ray == 0)
		Known[probe] = Packed(cell) | (min(times + 1, 250) << 24);
}
