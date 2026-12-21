// OpenBF2 engine shaders: the sun's shadows. docs/sun-shadows.md
//
// The engine draws three depth maps along the sun: around the camera, to a few hundred metres, and over the
// whole level. It draws them while this file is among the shaders in use, and hands their placement to
// every effect that declares SunData. A mod's own shader can include this file and call SunVisibility.

#if !defined(OPENBF2_SUNSHADOWS_FXH)
#define OPENBF2_SUNSHADOWS_FXH

// [0..2] world position to the sun's own axes, in metres: across, up, along
// [3]    metres along the sun to depth: scale, offset; the side of a texel; 1 while the maps are drawn, 2 while
//        there is the near one alone and moving objects alone are in it, as in the retail game
// [4..6] metres across the sun to the coordinates of the near, the far and the level map: scale, offset
// [7]    how a lightmap holds the sun back: scale, offset
float4 SunData[8];

sampler SunNearMap : register(s13);
sampler SunFarMap : register(s14);
sampler SunLevelMap : register(s15);

#define SUN_NEAR_EDGE 0.92      // the part of each map that is read; Geom/SunShadows.cpp relies on the first
#define SUN_FAR_EDGE 0.97
#define SUN_BLEND 0.12          // the part over which a map gives way to the next
#define SUN_CURVE 1.4           // half a shadow, as the eye takes it; 1.0 is the plain share of the light

float3 SunSpace(float3 world)
{
	float4 position = float4(world, 1.0);
	return float3(dot(position, SunData[0]), dot(position, SunData[1]), dot(position, SunData[2]));
}

// The card compares four texels with the depth and mixes the answers. No derivatives, so it works in a branch.
float SunTap(sampler map, float2 uv, float depth)
{
	return tex2Dlod(map, float4(uv, depth, 0.0)).r;
}

// A tent five texels wide from nine taps, each placed so that the card's own mixing gives it its share
// (after I. Castano, "Shadow Mapping Summary"). Nothing in it moves with the camera.
float SunFilter(sampler map, float2 uv, float depth)
{
	float2 texels = uv / SunData[3].z;
	float2 cell = floor(texels + 0.5);
	float2 at = texels + 0.5 - cell;
	cell = (cell - 0.5) * SunData[3].z;

	float3 weightX = float3(4.0 - 3.0 * at.x, 7.0, 1.0 + 3.0 * at.x);
	float3 weightY = float3(4.0 - 3.0 * at.y, 7.0, 1.0 + 3.0 * at.y);
	float3 placeX = float3((3.0 - 2.0 * at.x) / weightX.x - 2.0, (3.0 + at.x) / 7.0, at.x / weightX.z + 2.0);
	float3 placeY = float3((3.0 - 2.0 * at.y) / weightY.x - 2.0, (3.0 + at.y) / 7.0, at.y / weightY.z + 2.0);
	placeX = cell.x + placeX * SunData[3].z;
	placeY = cell.y + placeY * SunData[3].z;

	float3 rows;
	rows.x = dot(weightX, float3(SunTap(map, float2(placeX.x, placeY.x), depth),
	                             SunTap(map, float2(placeX.y, placeY.x), depth),
	                             SunTap(map, float2(placeX.z, placeY.x), depth)));
	rows.y = dot(weightX, float3(SunTap(map, float2(placeX.x, placeY.y), depth),
	                             SunTap(map, float2(placeX.y, placeY.y), depth),
	                             SunTap(map, float2(placeX.z, placeY.y), depth)));
	rows.z = dot(weightX, float3(SunTap(map, float2(placeX.x, placeY.z), depth),
	                             SunTap(map, float2(placeX.y, placeY.z), depth),
	                             SunTap(map, float2(placeX.z, placeY.z), depth)));
	return dot(rows, weightY) / 144.0;
}

// The same, three texels wide from four taps, for the near map: an arm or a barrel is a few texels across, and
// a wider one would wash its shadow out.
float SunFilterNear(sampler map, float2 uv, float depth)
{
	float2 texels = uv / SunData[3].z;
	float2 cell = floor(texels + 0.5);
	float2 at = texels + 0.5 - cell;
	cell = (cell - 0.5) * SunData[3].z;

	float4 weight = float4(3.0 - 2.0 * at, 1.0 + 2.0 * at);
	float4 place = cell.xyxy + float4((2.0 - at) / weight.xy - 1.0, at / weight.zw + 1.0) * SunData[3].z;
	return (weight.x * weight.y * SunTap(map, place.xy, depth) + weight.z * weight.y * SunTap(map, place.zy, depth)
	      + weight.x * weight.w * SunTap(map, place.xw, depth) + weight.z * weight.w * SunTap(map, place.zw, depth)) / 16.0;
}

#define SUN_LEVEL_DRAWN (SunData[3].w < 1.5)

float SunCurved(float lit)
{
	return pow(saturate(lit), 1.0 / SUN_CURVE);
}

// 0 at the centre of a map, 1 at its edge.
float SunReach(float2 uv)
{
	float2 away = abs(uv - 0.5) * 2.0;
	return max(away.x, away.y);
}

// The near and the far map: how much sun reaches `sun` (SunSpace). `known` says how far the answer goes,
// from 1 inside them to 0 beyond.
float SunMapped(float3 sun, out float known)
{
	float depth = saturate(sun.z * SunData[3].x + SunData[3].y);
	float2 nearUv = sun.xy * SunData[4].xy + SunData[4].zw;
	float2 farUv = sun.xy * SunData[5].xy + SunData[5].zw;
	float nearPart = saturate((SUN_NEAR_EDGE - SunReach(nearUv)) / SUN_BLEND);
	float farPart = saturate((SUN_FAR_EDGE - SunReach(farUv)) / SUN_BLEND);
	float lit = 1.0;

	if (nearPart < 1.0 && farPart > 0.0)
		lit = SunFilter(SunFarMap, farUv, depth);
	if (nearPart > 0.0)
		lit = lerp(lit, SunFilterNear(SunNearMap, nearUv, depth), nearPart);
	known = max(nearPart, farPart);
	return lit;
}

// What the shadows of moving objects leave of the sun while they are the only ones in the maps.
float SunBesideMovers(float3 sun)
{
	float2 uv = sun.xy * SunData[4].xy + SunData[4].zw;
	float part = saturate((SUN_NEAR_EDGE - SunReach(uv)) / SUN_BLEND);
	float lit = 1.0;
	if (part > 0.0)
		lit = lerp(1.0, SunFilterNear(SunNearMap, uv, saturate(sun.z * SunData[3].x + SunData[3].y)), part);
	return SunCurved(lit);
}

#define LIGHTMAP_GATE 1.6       // how fast a lightmap mixed with the maps gives way at the edge of its shadows
#define SUN_AROUND_LEVEL 3.0    // the lightmap's level that tells whether a whole area is dark: eight texels

// For arms, a weapon or a cockpit in first person: one answer for the whole of it, from the metre around the eye
// (`eye`, SunSpace). Point by point, the shadow of every bar one walks past would sweep over it in a few frames.
float SunAround(float3 eye)
{
	float result = 1.0;
	if (SunData[3].w > 0.0)
	{
		float2 middle = eye.xy * SunData[4].xy + SunData[4].zw;
		float depth = saturate(eye.z * SunData[3].x + SunData[3].y);
		float apart = 0.13 * SunData[4].x;      // thirteen centimetres
		result = 0.0;
		for (int y = 0; y < 8; y++)
			for (int x = 0; x < 8; x++)
				result += SunTap(SunNearMap, middle + (float2(x, y) - 3.5) * apart, depth);
		result = SunCurved(result / 64.0);
	}
	return result;
}

// What a lightmap leaves of the maps' answer. Seen from near, the edges it draws are too coarse to be mixed with
// theirs: it holds the sun back only where a whole area of it is dark, inside a house say (`around`, the lightmap
// at SUN_AROUND_LEVEL).
float SunHeldNear(float around)
{
	return saturate(around * SunData[7].x + SunData[7].y);
}

// Seen from afar, and on the ground, it is fine enough, and it alone knows some of the shadows.
float SunHeldFar(float baked)
{
	return saturate(baked * LIGHTMAP_GATE + SunData[7].y);
}

// For a surface with a lightmap: `baked` is the sun it holds, `held` one of the two above. Beyond the maps the
// lightmap decides.
float SunVisibility(float3 sun, float baked, float held)
{
	float result = baked;
	if (SunData[3].w > 0.0)
	{
		if (SUN_LEVEL_DRAWN)
		{
			float known;
			float lit = SunCurved(SunMapped(sun, known)) * held;
			result = lerp(baked, lit, known);
		}
		else
			result = baked * SunBesideMovers(sun);
	}
	return result;
}

// For the ground, whose lightmap holds the sun's share already lessened by its angle: `cosine` is the cosine
// of that angle, and the answer is lessened by it too. The lightmap alone knows the shadow of a bank or a hill.
float SunOnGround(float3 sun, float baked, float cosine)
{
	float result = baked;
	if (SunData[3].w > 0.0)
	{
		if (SUN_LEVEL_DRAWN)
		{
			float known;
			float lit = SunCurved(SunMapped(sun, known)) * SunHeldFar(baked / max(cosine, 0.05));
			result = lerp(baked, lit * cosine, known);
		}
		else
			result = baked * SunBesideMovers(sun);
	}
	return result;
}

// For anything else: beyond the first two, the map of the level.
float SunVisibility(float3 sun)
{
	float result = 1.0;
	if (SunData[3].w > 0.0)
	{
		if (SUN_LEVEL_DRAWN)
		{
			float known;
			result = SunMapped(sun, known);
			if (known < 1.0)
			{
				float2 uv = sun.xy * SunData[6].xy + SunData[6].zw;
				float depth = saturate(sun.z * SunData[3].x + SunData[3].y);
				float level = SunReach(uv) < 1.0 ? SunFilter(SunLevelMap, uv, depth) : 1.0;
				result = lerp(level, result, known);
			}
			result = SunCurved(result);
		}
		else
			result = SunBesideMovers(sun);
	}
	return result;
}

#endif
