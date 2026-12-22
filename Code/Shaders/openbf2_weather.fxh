// OpenBF2 engine shaders: rain, snow and what they leave on a surface. docs/weather.md
//
// The engine hands the weather to every effect that declares WeatherData while it changes the weather of a map, and
// leaves all of it at zero otherwise: nothing here is then read. Included by openbf2_common.fxh.

#if !defined(OPENBF2_WEATHER_FXH)
#define OPENBF2_WEATHER_FXH

// [0] [1] world x and z to the coordinates of the two maps seen from above: around the camera, and of the level
// [2]     height to their depth: scale, offset; the side of a texel; 1 while there is a weather to be seen
// [3]     falling now: rain, snow; lying on open ground: water, snow
// [4]     seconds, x and z of the wind in metres per second, the height of the sea
// [5]     the light of the sky in a wet surface; how far a place is raised for the map of the level, in its depth
// [6]     world x and z to the shade of the clouds: offset, scale, 0 without one; what they leave of the sun over the camera
// [7]     how much the light of the sky comes from above alone, x and z of the side where the sun stands behind the clouds; what they
//         leave of it on the whole
// [8]     lightning: the way to it, how bright it is
// [9]     what a colour painted with the light of a clear day keeps: under the sky, and times the sun; how far the shade of the clouds
//         moves along x and z with each metre upwards
float4 WeatherData[16];

// What stands on the level, seen from the sky: beside each other, near and level.
sampler WeatherRoofs : register(s12);
// Drops made by the engine: rg the way they lean, b where they are, a noise.
sampler WeatherDrops : register(s11);
// The ground as the sun sees it, through the clouds. r: what they leave of it, g: how far a change of the weather has come.
sampler WeatherShade : register(s9);

bool WeatherShows()
{
	return WeatherData[2].w > 0.5;
}

// ---- the light under clouds ------------------------------------------------------------------------------

// What the clouds leave of the sun at this place, 1 without a weather.
float CloudsOver(float3 world)
{
	float left = 1.0;
	if (WeatherShows())
	{
		left = WeatherData[6].w;
		if (WeatherData[6].z > 0.0)
		{
			float2 uv = (world.xz - WeatherData[9].zw * world.y) * WeatherData[6].z + WeatherData[6].xy;
			float2 away = abs(uv - 0.5) * 2.0;
			left = lerp(WeatherData[7].w, tex2Dlod(WeatherShade, float4(uv, 0.0, 0.0)).r, saturate((1.0 - max(away.x, away.y)) * 6.0));
		}
	}
	return left;
}

// The colours of the sun that the engine hands out have already lost what they lose over the camera: the rest, from CloudsOver.
float BesideCamera(float left)
{
	return WeatherShows() ? left / WeatherData[6].w : 1.0;
}

// The same for a colour that has the light of a clear day painted into it.
float DayLeft(float left)
{
	return WeatherShows() ? WeatherData[9].x + WeatherData[9].y * left : 1.0;
}

// How much of the light of the sky reaches a surface, against level ground: under clouds it comes from above, and a little more from
// the side of the sun.
float SkyFrom(float3 normal)
{
	return 1.0 + WeatherData[7].x * 0.3 * (normal.y - 1.0) + 0.16 * dot(normal.xz, WeatherData[7].yz);
}

float3 Lightning(float3 normal)
{
	return float3(0.78, 0.84, 1.0) * (WeatherData[8].w * saturate(dot(normal, WeatherData[8].xyz)));
}

// ---- what is open to the sky -----------------------------------------------------------------------------

float RoofTap(float2 uv, float depth)
{
	return tex2Dlod(WeatherRoofs, float4(uv, depth, 0.0)).r;
}

// 1 where nothing is above this place. Beyond the maps too. Close to the camera wind blows it under what is narrow: a pipe, the arm
// of a crane.
float OpenSky(float3 world)
{
	float narrow = 1.0;
	float2 uv = world.xz * WeatherData[0].xy + WeatherData[0].zw;
	float2 away = abs(uv - float2(0.25, 0.5)) * float2(4.0, 2.0);
	if (max(away.x, away.y) > 0.98)
	{
		uv = world.xz * WeatherData[1].xy + WeatherData[1].zw;
		away = abs(uv - float2(0.75, 0.5)) * float2(4.0, 2.0);
		narrow = 0.0;
	}
	float open = 1.0;
	if (max(away.x, away.y) < 0.98)
	{
		// Its texels are metres wide: a sloping roof must not shade itself.
		float depth = saturate(world.y * WeatherData[2].x + WeatherData[2].y - (1.0 - narrow) * WeatherData[5].w);
		float2 step = float2(1.5, 3.0) * WeatherData[2].z;     // the texture is twice as wide as it is high
		open = RoofTap(uv + step * float2(-1.0, -0.4), depth) + RoofTap(uv + step * float2(0.4, -1.0), depth)
		     + RoofTap(uv + step * float2(1.0, 0.4), depth) + RoofTap(uv + step * float2(-0.4, 1.0), depth);
		open *= 0.25;
		if (open * narrow + 1.0 - narrow < 0.99)
		{
			step *= 17.0;                                      // two metres and a half
			float around = RoofTap(uv + step * float2(-0.7, -0.7), depth) + RoofTap(uv + step * float2(0.7, -0.7), depth)
			             + RoofTap(uv + step * float2(0.7, 0.7), depth) + RoofTap(uv + step * float2(-0.7, 0.7), depth);
			open = max(open, saturate(around - 2.75) * 0.7);
		}
	}
	return open * step(WeatherData[4].w, world.y);             // not the bed of a river, seen through it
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
//   white                 the paint of snow: every kind of surface is lit in its own way
// The answer is how strongly the water on it mirrors: SkyOnWater.
float Weathered(inout float3 paint, inout float3 normal, inout float gloss, float3 smooth, DropPlace drops,
                float wet, float snow, float falling, float soaks, float3 white)
{
	float4 coarse = ReadDrops(drops, 1.3, 0.0);
	// Broad patches too, turned against the fine ones, so that the texture is not seen to repeat.
	DropPlace broad;
	broad.at = float2(drops.at.x * 0.8 - drops.at.y * 0.6, drops.at.x * 0.6 + drops.at.y * 0.8);
	broad.right = float2(drops.right.x * 0.8 - drops.right.y * 0.6, drops.right.x * 0.6 + drops.right.y * 0.8);
	broad.down = float2(drops.down.x * 0.8 - drops.down.y * 0.6, drops.down.x * 0.6 + drops.down.y * 0.8);
	coarse.a = coarse.a * 0.35 + ReadDrops(broad, 0.137, 0.0).a * 0.65;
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
		paint *= 1.0 - drunk * lerp(0.1, 0.36, soaks);
		float beads = water * (1.0 - soaks);
		float shines = 0.0;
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
			shines = beads * max(bead.b, runs);
			paint *= 1.0 - 0.18 * shines;
		}
		gloss = lerp(gloss, max(gloss, 0.3), water * soaks);
		mirrored = water * lerp(0.55, 0.16, soaks) + shines * 4.0;
	}
	if (covered > 0.0)
	{
		paint = lerp(paint, white * (0.95 + 0.1 * coarse.a), covered);
		normal = normalize(lerp(normal, smooth, covered * 0.8));
		gloss *= 1.0 - covered;
	}
	return mirrored;
}

// Under clouds there is no sun to glitter: what shows a drop is the sky in it, bright on its upper side and gone on the lower one.
float3 SkyOnWater(float3 normal, float3 view, float mirrored)
{
	float seen = smoothstep(-0.25, 0.75, reflect(-view, normal).y);
	return WeatherData[5].rgb * (min(mirrored * (0.05 + Grazing(normal, view)), 0.7) * seen);
}

#endif
