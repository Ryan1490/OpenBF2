// OpenBF2 engine shaders: how far a lamp sees past soldiers and vehicles, for Geom/Lamps/Movers.cpp. docs/lamps.md, "Soldiers and vehicles"
//
// As openbf2_lampwalls.hlsl, but with every picture and four times as fine: a soldier is thin. The level itself is in the other one. A soldier is a row of capsules, behind the first of which a ball
// says whether the line comes near him at all; a part of a vehicle has a tree of its own, and the line is taken into its space.

#include "openbf2_lamptrace.hlsl"

#define SIDE 256

RWStructuredBuffer<uint> Walls : register(u0);
RWStructuredBuffer<float4> Things : register(u3);       // four for each: Geom/Lamps/Movers.cpp, Thing

cbuffer Run : register(b0)
{
	float4 Place;
	float Reach;
	float Clear;        // metres in which nothing counts
	uint First;         // of Walls
	uint From;          // of Things
	uint Count;
	uint3 None;
};

// Metres to a capsule from the lamp, or `most`.
float Capsule(float3 way, float3 from, float3 to, float radius, float most)
{
	float3 along = to - from, off = Place.xyz - from;
	float whole = dot(along, along), turned = dot(along, way), high = dot(along, off), near = dot(way, off);
	float a = whole - turned * turned, b = whole * near - high * turned, c = whole * dot(off, off) - high * high - radius * radius * whole;
	float h = b * b - a * c, away = -1.0;
	if (a > 0.0000001 && h >= 0.0)
	{
		away = (-b - sqrt(h)) / a;
		float at = high + away * turned;
		if (at > 0.0 && at < whole)
			return away > Clear ? min(away, most) : most;
	}
	else if (a > 0.0000001)
		return most;
	[unroll] for (uint end = 0; end < 2; ++end)         // its round ends
	{
		float3 ball = Place.xyz - (end == 0 ? from : to);
		float side = dot(way, ball), left = side * side - dot(ball, ball) + radius * radius;
		if (left >= 0.0)
		{
			away = -side - sqrt(left);
			if (away > Clear)
				most = min(most, away);
		}
	}
	return most;
}

uint Sees(uint x, uint y)
{
	float3 way = Unfolded((float2(x, y) - 0.5) / (SIDE - 2.0));
	float most = Reach;
	uint at = From, end = From + Count, steps = 0;
	[loop] while (at < end && ++steps < 2048)
	{
		float4 one = Things[4 * at], two = Things[4 * at + 1], three = Things[4 * at + 2];
		uint4 what = asuint(Things[4 * at + 3]);
		if (what.x == 0)
		{
			if (what.y > 1)
			{
				float3 off = three.xyz - Place.xyz;
				float side = dot(off, way), beside = dot(off, off) - side * side;
				if (beside > three.w * three.w || side < -three.w)
				{
					at += what.y;
					continue;
				}
			}
			most = Capsule(way, one.xyz, two.xyz, one.w, most);
		}
		else
		{
			float3 from = float3(dot(one.xyz, Place.xyz) + one.w, dot(two.xyz, Place.xyz) + two.w, dot(three.xyz, Place.xyz) + three.w);
			float3 its = float3(dot(one.xyz, way), dot(two.xyz, way), dot(three.xyz, way));
			uint face;
			most = Meets(from, its, Clear, most, what.y, what.z, false, face);
		}
		++at;
	}
	return most >= Reach ? 65535 : (uint)(saturate(most / Reach) * 65534.0);
}

[numthreads(8, 8, 1)]
void main(uint3 id : SV_DispatchThreadID)
{
	Walls[First + (id.y * SIDE) / 2 + id.x] = Sees(id.x * 2, id.y) | (Sees(id.x * 2 + 1, id.y) << 16);
}
