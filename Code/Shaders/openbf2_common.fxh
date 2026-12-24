// OpenBF2 engine shaders: what every surface shares. docs/engine-shaders.md
//
// The surfaces drawn here share a depth buffer and a fog with those the mod's own shaders draw, so they
// follow the mod's rules. The engine reads two of them from the mod's shaders and defines:
//   OPENBF2_LOG_DEPTH  the mod writes a logarithmic depth; its fog then goes by the distance to the eye, and
//                      its surfaces are lit as LIGHT_CURVE says
//   OPENBF2_THERMAL    a fog without red means a thermal sight
//   OPENBF2_DEPTH      what the depth buffer holds: 0 the depth of the projection, 1 the logarithmic one, which every
//                      shader has to write, 2 the depth of the projection reversed (Direct3D 11 and 12, Core/DepthMode.h)
// Both come from Project Reality and the mods derived from it. A third one is about the graphics card:
//   OPENBF2_SHORT_SHADERS  it takes pixel shaders of 512 instructions, which is all that shader model 3 promises
// Effects made from a permutation file get them,
// and the filters the player chose, by including shaders/RaDefines.fx first; the others get them as macros.

#if !defined(OPENBF2_COMMON_FXH)
#define OPENBF2_COMMON_FXH

#if !defined(OPENBF2_LOG_DEPTH) || !defined(OPENBF2_THERMAL)
	#error the engine's settings are missing: include shaders/RaDefines.fx before this file
#endif

// ---- depth --------------------------------------------------------------------------------------------

#if !defined(OPENBF2_DEPTH)
	#define OPENBF2_DEPTH OPENBF2_LOG_DEPTH
#endif

struct PixelOut
{
	float4 color : COLOR0;
	#if OPENBF2_DEPTH == 1
		float depth : DEPTH;
	#endif
};

// `w` is the clip-space w plus one, interpolated.
float SurfaceDepth(float w)
{
	static const float scale = 1.0 / log2(10001.0);
	return saturate(log2(w) * scale);
}

#if OPENBF2_DEPTH == 1
	#define WRITE_DEPTH(output, w) output.depth = SurfaceDepth(w)
#else
	#define WRITE_DEPTH(output, w)
#endif

// The z of a corner that is given on the screen, w = 1, as far away as there is.
#define FARTHEST (OPENBF2_DEPTH == 2 ? 0.0 : 1.0)

// ---- fog ----------------------------------------------------------------------------------------------

float4 FogRange : fogRange;     // two lines over the distance: scale in xy, offset in zw
float4 FogColor : fogColor;     // w: how clear the air stays at most

bool ThermalSight()
{
	#if OPENBF2_THERMAL
		return FogColor.r == 0.0;
	#else
		return false;
	#endif
}

// The way through the air to the eye: the game goes by the depth, `clipW` less the one added for the
// logarithmic depth.
float AirDepth(float3 toEye, float clipW)
{
	#if OPENBF2_LOG_DEPTH
		return length(toEye);
	#else
		return clipW - 1.0;
	#endif
}

// How much of a surface is seen through the air at this distance.
float AirClarity(float distance)
{
	float2 along = distance * FogRange.xy + FogRange.zw;
	return saturate(max(along.y, FogColor.w) - along.x * along.x * along.x);
}

// ---- light --------------------------------------------------------------------------------------------

// Battlefield 2 adds its lights as they are displayed, not as they are emitted. A surface turned halfway
// from the sun then gets a fifth of the light it should. This bends the angle's share alone, so that lit
// and shaded surfaces keep the brightness the level was made for. 1.0 is the plain cosine, which the
// levels of the game itself are made for.
#if OPENBF2_LOG_DEPTH
	#define LIGHT_CURVE 2.2
#else
	#define LIGHT_CURVE 1.0
#endif

float FacingLight(float cosine)
{
	return pow(saturate(cosine), 1.0 / LIGHT_CURVE);
}

float Grazing(float3 normal, float3 view)
{
	float away = 1.0 - saturate(dot(normal, view));
	float square = away * away;
	return square * square * away;
}

// A highlight whose sharpness follows the detail lost in the normal map's smaller levels: `length` is the
// length of the filtered normal, 1 without a normal map (M. Toksvig, "Mipmapping Normal Maps").
float Highlight(float3 normal, float normalLength, float3 light, float3 view, float power)
{
	float spread = max(1.0 / max(normalLength, 0.01) - 1.03, 0.0);
	float softer = power / (1.0 + power * spread);
	float energy = (1.0 + softer) / (1.0 + power);
	float peak = saturate(dot(normal, normalize(light + view)));
	float rim = 1.0 + Grazing(normal, view);
	return pow(peak, softer) * energy * rim * saturate(dot(normal, light));
}

float PointFalloff(float3 toLight, float inverseSquare)
{
	return saturate(1.0 - dot(toLight, toLight) * inverseSquare);
}

// ---- geometry -----------------------------------------------------------------------------------------

float3x3 TangentFrame(float3 tangent, float3 normal, float flip)
{
	normal = normalize(normal);
	tangent = normalize(tangent - normal * dot(tangent, normal));
	return float3x3(tangent, normalize(cross(tangent, normal)) * flip, normal);
}

// The normal stored in a map, and its length before it was made whole again.
float3 UnpackNormal(float3 stored, out float normalLength)
{
	float3 normal = stored * 2.0 - 1.0;
	normalLength = length(normal);
	return normal / max(normalLength, 0.0001);
}

// Alpha of a cut-out texture, steepened to one pixel around the edge. The test at one half gives the same
// result; with alpha to coverage the edge is smooth instead of a stair, and far away, where the texture
// is averaged, the surface thins out instead of flickering.
float CutoutAlpha(float alpha)
{
	return saturate((alpha - 0.5) / max(fwidth(alpha), 0.0001) + 0.5);
}

#include "shaders/openbf2_weather.fxh"

bool MistThere(float3 world)
{
	return WeatherData[22].w > 0.5 || WeatherData[28].w * world.y > WeatherData[27].x;
}

// What the mist leaves of a light that is added to a picture: what is before it is in that already.
float MistClarity(float3 world)
{
	float left = 1.0;
	if (MistThere(world))
		left = MistBefore(world, true).a;
	return left;
}

// The same with the rest of the air.
float LightThroughAir(float distance, float3 world)
{
	return AirClarity(distance) * MistClarity(world);
}

// A colour at `world` as it is seen from the camera, `distance` metres away.
float3 ThroughAir(float3 color, float distance, float3 world)
{
	float3 air = FogColor.rgb;
	#if OPENBF2_THERMAL
		if (ThermalSight())
			air = float3(0.0, 1.5 - FogColor.g, FogColor.b);
	#endif
	color = lerp(air, color, AirClarity(distance));
	// The mist is before the rest: what is far away then ends in the colour that the sky has there. And what flies in a cloud is lost in it.
	if (MistThere(world))
	{
		float4 mist = MistBefore(world, true);
		color = color * mist.a + mist.rgb;
	}
	return color;
}

#endif
