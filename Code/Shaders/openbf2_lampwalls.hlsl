// OpenBF2 engine shaders: how far a lamp sees in every way, for Geom/Lamps/LevelTree.cpp. docs/lamps.md
//
// All ways lie in one square, that of an octahedron laid flat (bf2_lampFold in openbf2_lamps.hlsl is the way back), with a border of one texel that goes on beyond its edges: whoever reads it
// between four texels has to ask for none of them elsewhere. A texel has sixteen bits, and two of them share a number.

#include "openbf2_lamptrace.hlsl"

#define SIDE 128

RWStructuredBuffer<uint> Walls : register(u0);

cbuffer Run : register(b0)
{
	float4 Place;
	float Reach;
	float Clear;        // metres in which nothing counts
	uint Slot;
	uint NodeCount;
};

float3 Unfolded(float2 at)
{
	// beyond an edge the square goes on with itself, turned round
	if (at.x < 0.0 || at.x > 1.0)
		at = float2(at.x < 0.0 ? -at.x : 2.0 - at.x, 1.0 - at.y);
	if (at.y < 0.0 || at.y > 1.0)
		at = float2(1.0 - at.x, at.y < 0.0 ? -at.y : 2.0 - at.y);
	float2 flat = at * 2.0 - 1.0;
	float3 way = float3(flat.x, 1.0 - abs(flat.x) - abs(flat.y), flat.y);
	if (way.y < 0.0)
		way.xz = (1.0 - abs(way.zx)) * (way.xz >= 0.0 ? 1.0 : -1.0);
	return normalize(way);
}

uint Sees(uint x, uint y)
{
	uint face;
	float away = Meets(Place.xyz, Unfolded((float2(x, y) - 0.5) / (SIDE - 2.0)), Clear, Reach, NodeCount, false, face);
	return (uint)(saturate(away / Reach) * 65535.0 + 0.5);
}

[numthreads(8, 8, 1)]
void main(uint3 id : SV_DispatchThreadID)
{
	Walls[(Slot * SIDE * SIDE + id.y * SIDE) / 2 + id.x] = Sees(id.x * 2, id.y) | (Sees(id.x * 2 + 1, id.y) << 16);
}
