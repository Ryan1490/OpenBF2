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
	uint Low;           // 1: it flies along the ground, which would throw its own shadow in dots
	uint3 None;
};

uint Sees(uint x, uint y)
{
	uint face;
	Passes = Low != 0 ? 1 : 2;             // light goes through water, to the bottom
	float away = Meets(Place.xyz, Unfolded((float2(x, y) - 0.5) / (SIDE - 2.0)), Clear, Reach, 0, NodeCount, false, face);
	return (uint)(saturate(away / Reach) * 65535.0 + 0.5);
}

[numthreads(8, 8, 1)]
void main(uint3 id : SV_DispatchThreadID)
{
	Walls[(Slot * SIDE * SIDE + id.y * SIDE) / 2 + id.x] = Sees(id.x * 2, id.y) | (Sees(id.x * 2 + 1, id.y) << 16);
}
