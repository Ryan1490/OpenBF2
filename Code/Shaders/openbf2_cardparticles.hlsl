// OpenBF2 engine shaders: particles that only decorate, moved by the graphics card (Direct3D 12). docs/effects.md
//
// One run is for the particles of one effect. They lie in a ring: first those that fly already, the oldest in front, and behind them those that are
// born. The engine makes some of these the way it makes all particles; the others come of them, a little different. openbf2_cardparticles.fx draws them.
//
// What bounces does so where the depth of the picture says that something is, and, seen or not, off the walls, floors and roofs of the level: docs/lamps.md has the tree of its faces.

#include "openbf2_lamptrace.hlsl"

#define MADE 1000

cbuffer Run : register(b0)
{
	row_major float4x4 View;    // world to clip
	float4 Eye;                 // the camera; w: seconds since the last run
	float4 Rays[3];             // its right and up at the edge of the picture, and forward, one metre away
	float4 Depth;               // metres = y / (value - x); z: 1, the buffer is reversed; w: 0, it cannot be read
	float4 Pull;                // of the ground, metres a second squared; of the air; how hard eddies pull, how large they are
	float4 PullOver, AirOver;   // the first two over the life: its third power, its second, itself, 1
	float4 Round;               // turns a second about the upright axis of the source, its radius; seconds of the clock; 1: bounces
	float4 Bounce;              // of the speed, left upwards and along the ground; seconds that it lies there; the height of the water
	float4 Wind;
	float4 Source;              // for Round
	float4 More;                // up to so much more or less: size, brightness, how fast one turns; w: how many pictures its sheet has
	float4 Apart;               // how the ones that are added differ: aside, of the speed; faster or slower; metres; life
	uint4 Place;                // of the first in the buffer, how many there is room for less one, the oldest of them, how many there are
	uint4 Born;                 // how many of these are new, how many the engine made, another number each time; 1: it keeps its own, and only others come
	uint4 Level;                // how many nodes the tree of the level has; 0: there is none
	float4 Off;                 // from the source to where nothing is about it, on the side that they fly to
	float4 Made[4 * MADE];      // the ones that the engine made, as below
};

struct Particle
{
	float4 place;               // w: how old, seconds
	float4 speed;               // w: how old it gets; 0: nobody
	float4 turn;                // its angle, how fast that grows, metres larger, brighter
	float4 rest;                // height of the ground below its source; how old it was when it came to rest, 0: it flies; its picture; chance of its own, over that the 64ths of its size (fx.scale)
};

RWStructuredBuffer<Particle> All : register(u0);
Texture2D<float> Scene : register(t0);

static uint Seed;
float Some()                    // 0 to 1
{
	Seed = Seed * 747796405u + 2891336453u;
	uint word = ((Seed >> ((Seed >> 28u) + 4u)) ^ Seed) * 277803737u;
	return float((word >> 22u) ^ word) * (1.0 / 4294967296.0);
}
float Either() { return Some() * 2.0 - 1.0; }

float Over(float4 curve, float t) { return saturate(dot(curve, float4(t * t * t, t * t, t, 1.0))); }

Particle Bear(uint number)
{
	number += Born.w * Born.y;
	uint from = number % Born.y;
	Particle p;
	p.place = Made[4 * from];
	p.speed = Made[4 * from + 1];
	p.turn = Made[4 * from + 2];
	p.rest = Made[4 * from + 3];
	Seed = number * 1973u + Born.z * 9277u + 26699u;
	Some();
	p.rest.w = floor(p.rest.w) + Some() * 0.99;
	if (number < Born.y)
		return p;
	// Between two that the engine made, and then on a way of its own: the shape of the whole stays.
	uint other = min(uint(Some() * float(Born.y)), Born.y - 1u);
	float share = Some();
	p.place.xyz = lerp(p.place.xyz, Made[4 * other].xyz, share * 0.5) + float3(Either(), Either(), Either()) * Apart.z;
	p.speed.xyz = lerp(p.speed.xyz, Made[4 * other + 1].xyz, share * 0.5);
	float swift = length(p.speed.xyz);
	p.speed.xyz = (p.speed.xyz + float3(Either(), Either(), Either()) * swift * Apart.x) * (1.0 + Either() * Apart.y);
	p.speed.w *= 1.0 - Some() * Apart.w;
	p.turn = float4(6.2831853 * Some(), p.turn.y + Either() * More.z, Either() * More.x, Either() * More.y);
	if (More.w > 1.0 && p.rest.z >= 0.0)
		p.rest.z = floor(Some() * More.w);
	return p;
}

float MetresAt(float2 uv, float2 size)
{
	float value = Scene.Load(int3(clamp(uv * size, 0.0, size - 1.0), 0));
	if (Depth.z > 0.5)
		value = 1.0 - value;
	float away = value - Depth.x;
	return abs(away) > 1e-7 ? Depth.y / away : 1e6;
}
float3 WorldAt(float2 uv, float metres)
{
	return Eye.xyz + (Rays[0].xyz * (uv.x * 2.0 - 1.0) + Rays[1].xyz * (1.0 - uv.y * 2.0) + Rays[2].xyz) * metres;
}

// How far behind what one sees there the place is, metres; the surface, and where it faces. False where the picture does not tell.
bool Look(float3 place, out float behind, out float3 surface, out float3 faces)
{
	behind = 0.0;
	surface = place;
	faces = float3(0.0, 1.0, 0.0);
	float4 clip = mul(float4(place, 1.0), View);
	if (Depth.w < 0.5 || clip.w < 0.1 || any(abs(clip.xy) > clip.w * 0.996))
		return false;
	uint wide, high;
	Scene.GetDimensions(wide, high);
	float2 size = float2(wide, high), uv = clip.xy / clip.w * float2(0.5, -0.5) + 0.5, texel = 1.0 / size;
	float here = MetresAt(uv, size);
	behind = clip.w - here;
	surface = WorldAt(uv, here);
	float right = MetresAt(uv + float2(texel.x, 0.0), size), left = MetresAt(uv - float2(texel.x, 0.0), size);
	float down = MetresAt(uv + float2(0.0, texel.y), size), above = MetresAt(uv - float2(0.0, texel.y), size);
	float3 across = abs(right - here) < abs(left - here) ? WorldAt(uv + float2(texel.x, 0.0), right) - surface : surface - WorldAt(uv - float2(texel.x, 0.0), left);
	float3 along = abs(down - here) < abs(above - here) ? WorldAt(uv + float2(0.0, texel.y), down) - surface : surface - WorldAt(uv - float2(0.0, texel.y), above);
	float3 normal = cross(across, along);
	float length2 = dot(normal, normal);
	if (length2 > 1e-14)
	{
		faces = normal / sqrt(length2);
		if (dot(faces, surface - Eye.xyz) > 0.0)
			faces = -faces;
	}
	return true;
}

void Strike(inout Particle p, float3 surface, float3 faces)
{
	float into = dot(p.speed.xyz, faces);
	p.place.xyz = surface + faces * 0.012;
	if (into >= 0.0)
		return;
	p.speed.xyz = (p.speed.xyz - faces * into) * Bounce.y - faces * into * Bounce.x;
	p.turn.y *= 0.5;
	if (Bounce.z > 0.0 && faces.y > 0.35 && dot(p.speed.xyz, p.speed.xyz) < 0.8)
	{
		p.rest.y = max(p.place.w, 0.001);
		p.speed.xyz = 0.0;
	}
}

// The first face of a building on the way `move`.
bool Stops(float3 from, float3 move, out float3 surface, out float3 faces)
{
	surface = from;
	faces = float3(0.0, 1.0, 0.0);
	float far = length(move);
	if (Level.x == 0 || far < 0.0002)
		return false;
	uint face;
	float3 way = move / far;
	OverGround = true;
	float away = Meets(from, way, 0.0, far + 0.01, 0, Level.x, false, face);
	if (face == 0xffffffff)
		return false;
	surface = from + way * max(away - 0.01, 0.0);
	faces = normalize(cross(Faces[face].a, Faces[face].b));
	if (dot(faces, way) > 0.0)
		faces = -faces;
	return true;
}

void Fly(inout Particle p, float step)
{
	float t = saturate(p.place.w / p.speed.w), scale = max(floor(p.rest.w), 1.0) / 64.0;       // fx.scale: as the engine has it for the others
	float3 through = p.speed.xyz - Wind.xyz;
	float swift = length(through);
	float3 more = -through * min(swift * Over(AirOver, t) * Pull.y * step / scale, 0.9);
	more.y += Over(PullOver, t) * Pull.x * step;
	if (Pull.z > 0.0)
	{
		// The same three waves that the engine has for the others (ParticleLines.inl).
		float3 at = p.place.xyz / (Pull.w * scale);
		more += Pull.z * step * 0.7 * float3(sin(1.9 * at.y + 1.1 * Round.z) + cos(2.3 * at.z - 0.7 * Round.z),
			sin(2.1 * at.z + 0.9 * Round.z) + cos(1.7 * at.x - 1.3 * Round.z), sin(2.2 * at.x + 0.8 * Round.z) + cos(1.8 * at.y - Round.z));
	}
	float3 from = p.place.xyz, surface, faces;
	p.place.xyz += (p.speed.xyz + more * 0.5) * step;
	p.speed.xyz += more;
	p.turn.x += p.turn.y * step;
	[branch] if (Round.w > 0.5 && Stops(from, p.place.xyz - from, surface, faces))
	{
		Strike(p, surface, faces);
		return;
	}
	if (Round.x != 0.0)
	{
		float2 from = p.place.xz - Source.xz;
		float away = max(length(from), 0.001), wide = Round.y * scale, angle = 6.2831853 * Round.x / sqrt(scale) * step * (away > wide ? wide * wide / (away * away) : 1.0), c, s;
		sincos(angle, s, c);
		p.place.xz = Source.xz + float2(from.x * c + from.y * s, from.y * c - from.x * s);
		p.speed.xz = float2(p.speed.x * c + p.speed.z * s, p.speed.z * c - p.speed.x * s);
	}
	if (p.place.y < Bounce.w)
	{
		p.speed.w = 0.0;        // the water has it
		return;
	}
	if (Round.w < 0.5)
		return;
	float behind;
	bool seen = Look(p.place.xyz, behind, surface, faces);
	float thick = 0.3 + 2.0 * length(p.speed.xyz) * step;
	if (seen && behind > -0.01 && behind < thick)
		Strike(p, surface, faces);
	else if ((!seen || behind >= thick) && p.place.y < p.rest.x)
		Strike(p, float3(p.place.x, p.rest.x, p.place.z), float3(0.0, 1.0, 0.0));
}

[numthreads(64, 1, 1)]
void main(uint3 id : SV_DispatchThreadID)
{
	uint number = id.x;
	if (number >= Place.w)
		return;
	uint slot = Place.x + ((Place.z + number) & Place.y), first = Place.w - Born.x;
	Particle p;
	if (number >= first)
	{
		p = Bear(number - first);
		// A shell bursts on a wall or a floor, and they are thrown about it: none begins on the other side.
		float3 above = Source.xyz + Off.xyz, surface, faces;
		if (Round.w > 0.5 && Stops(above, p.place.xyz - above, surface, faces))
		{
			p.place.xyz = surface + faces * 0.02;
			p.speed.xyz -= faces * min(1.6 * dot(p.speed.xyz, faces), 0.0);
		}
	}
	else
	{
		p = All[slot];
		if (p.speed.w <= 0.0)
			return;
		p.place.w += Eye.w;
		if (p.rest.y > 0.0)
		{
			if (p.place.w > p.rest.y + Bounce.z)
				p.speed.w = 0.0;
			else if (frac(p.rest.w) > 0.9 || Eye.w > 0.0)
			{
				// What it lay on is gone: a vehicle that has driven off.
				float behind;
				float3 surface, faces;
				if (Look(p.place.xyz, behind, surface, faces) && behind < -0.4 && p.place.y > p.rest.x + 0.4)
				{
					p.rest.y = 0.0;
					p.speed.w = p.place.w + 2.0;
				}
			}
		}
		else if (p.place.w >= p.speed.w)
			p.speed.w = 0.0;
		else
			Fly(p, Eye.w);
	}
	All[slot] = p;
}
