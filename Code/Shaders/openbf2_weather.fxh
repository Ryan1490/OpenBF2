// OpenBF2 engine shaders: rain, snow and what they leave on a surface. docs/weather.md
//
// The engine hands the weather to every effect that declares WeatherData while it changes the weather of a map, and
// leaves all of it at zero otherwise: nothing here is then read. Included by openbf2_common.fxh.

#if !defined(OPENBF2_WEATHER_FXH)
#define OPENBF2_WEATHER_FXH

// [0] [1] world x and z to the coordinates of the two maps seen from above: around the camera, and of the level
// [2]     height to their depth: scale, offset; the side of a texel; 1 while there is a weather to be seen
// [3]     falling now: rain, snow; lying on open ground: water, snow
// [4]     seconds, x and z of the wind in metres per second, storm
// [5]     the light of the sky in a wet surface
float4 WeatherData[6];

// What stands on the level, seen from the sky: beside each other, near and level.
sampler WeatherRoofs : register(s12);
// Drops made by the engine: rg the way they lean, b where they are, a noise.
sampler WeatherDrops : register(s11);

bool WeatherShows()
{
	return WeatherData[2].w > 0.5;
}

float RoofTap(float2 uv, float depth)
{
	return tex2Dlod(WeatherRoofs, float4(uv, depth, 0.0)).r;
}

// 1 where nothing is above this place. Beyond the maps too.
float OpenSky(float3 world)
{
	float2 uv = world.xz * WeatherData[0].xy + WeatherData[0].zw;
	float2 away = abs(uv - float2(0.25, 0.5)) * float2(4.0, 2.0);
	if (max(away.x, away.y) > 0.98)
	{
		uv = world.xz * WeatherData[1].xy + WeatherData[1].zw;
		away = abs(uv - float2(0.75, 0.5)) * float2(4.0, 2.0);
	}
	float open = 1.0;
	if (max(away.x, away.y) < 0.98)
	{
		float depth = saturate(world.y * WeatherData[2].x + WeatherData[2].y);
		float2 step = float2(1.5, 3.0) * WeatherData[2].z;     // the texture is twice as wide as it is high
		open = RoofTap(uv + step * float2(-1.0, -0.4), depth) + RoofTap(uv + step * float2(0.4, -1.0), depth)
		     + RoofTap(uv + step * float2(1.0, 0.4), depth) + RoofTap(uv + step * float2(-0.4, 1.0), depth);
		open *= 0.25;
	}
	return open;
}

// Where on the drops' texture a place in metres lies: on the plane that the surface comes closest to. The steps from
// pixel to pixel go with it, so that it can be read in a branch.
struct DropPlace
{
	float2 at, right, down;
};

DropPlace PlaceDrops(float3 place)
{
	float3 right = ddx(place), down = ddy(place);
	float3 facing = abs(cross(right, down));
	DropPlace drops;
	if (facing.y > facing.x && facing.y > facing.z)
	{
		drops.at = place.xz;
		drops.right = right.xz;
		drops.down = down.xz;
	}
	else if (facing.x > facing.z)
	{
		drops.at = place.zy;
		drops.right = right.zy;
		drops.down = down.zy;
	}
	else
	{
		drops.at = place.xy;
		drops.right = right.xy;
		drops.down = down.xy;
	}
	return drops;
}

float4 ReadDrops(DropPlace drops, float2 scale, float2 shift)
{
	return tex2Dgrad(WeatherDrops, drops.at * scale + shift, drops.right * scale, drops.down * scale);
}

// The one function that wets a surface and lays snow on it.
//   paint, normal, gloss  of the surface, `normal` in world space; they come back changed
//   smooth                its normal without its own relief, world space
//   wet, snow             how much of each this surface carries, 0 to 1
//   falling               how much rain reaches it now
//   soaks                 1 for cloth, earth and concrete, which darken; 0 for metal and glass, which bead
//   white                 the paint of snow: levels are lit differently from what moves in them
// The answer is the share of the sky's light that the water on it mirrors at a grazing angle.
float Weathered(inout float3 paint, inout float3 normal, inout float gloss, float3 smooth, DropPlace drops,
                float wet, float snow, float falling, float soaks, float white)
{
	float4 coarse = ReadDrops(drops, 1.3, 0.0);
	float mirrored = 0.0;
	float covered = 0.0;
	if (snow > 0.0)
	{
		// It lies on what looks at the sky, in patches first.
		float lies = smoothstep(0.25, 0.75, smooth.y + (normal.y - smooth.y) * 0.5 + (coarse.a - 0.5) * 0.35);
		covered = saturate(snow * 3.0 - coarse.a * 1.6) * lies;
	}
	if (wet > 0.0)
	{
		float water = wet * (1.0 - covered);
		// Cloth and concrete drink it unevenly; a film stays on the rest, with drops and threads that run down.
		float drunk = saturate(water * 1.6 - coarse.a * 0.6);
		paint *= 1.0 - drunk * lerp(0.1, 0.42, soaks);
		float beads = water * (1.0 - soaks);
		if (beads > 0.01)
		{
			float4 bead = ReadDrops(drops, 5.0, 0.0);
			float steep = saturate(1.0 - abs(smooth.y));
			float4 thread = ReadDrops(drops, float2(6.0, 0.7), float2(0.0, WeatherData[4].x * 0.35));
			float runs = smoothstep(0.62, 0.78, thread.a) * steep * falling;
			float2 lean = (bead.rg * 2.0 - 1.0) * bead.b;
			float3 aside = normalize(float3(smooth.z, 0.001, -smooth.x));
			float3 along = cross(smooth, aside);
			normal = normalize(normal + (aside * lean.x + along * lean.y) * beads * 0.55 + aside * (thread.r - 0.5) * runs * 0.8);
			gloss = max(gloss, saturate(beads * (0.35 + 0.65 * max(bead.b, runs))));
			paint *= 1.0 - 0.18 * beads * max(bead.b, runs);
		}
		gloss = lerp(gloss, max(gloss, 0.3), water * soaks);
		mirrored = water * lerp(0.55, 0.3, soaks);
	}
	if (covered > 0.0)
	{
		paint = lerp(paint, white * float3(0.93, 0.96, 1.0) * (0.92 + 0.16 * coarse.a), covered);
		normal = normalize(lerp(normal, smooth, covered * 0.8));
		gloss *= 1.0 - covered;
	}
	return mirrored;
}

#endif
