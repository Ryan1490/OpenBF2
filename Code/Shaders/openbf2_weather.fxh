// OpenBF2 engine shaders: the light under clouds, and what rain and snow leave on a surface. docs/weather.md
//
// The engine hands the weather to every effect that declares WeatherData while it changes the weather of a map, and
// leaves all of it at zero otherwise: nothing here is then read. Included by openbf2_common.fxh.

#if !defined(OPENBF2_WEATHER_FXH)
#define OPENBF2_WEATHER_FXH

// [0] [1] world x and z to the coordinates of the two maps seen from above, scale and offset: around the camera, and of the level
// [2]     height to their depth: scale, offset; the side of a texel; 1 while there is a weather to be seen, and from 2 to 5 while it is
//         seen on surfaces, ever finer: colours alone, relief and puddles, rings and clouds in them, more of both
// [3]     falling now over the camera: rain, snow; lying there on open ground: water, snow
// [4]     seconds, x and z of the wind in metres per second, the height of the sea
// [5]     the sky low over the horizon, as water mirrors it; the offset of [2] for the map of the level, on which a place is raised
// [6]     world x and z to the shade of the clouds on the map of the ground: offset, scale, 0 without one; what they leave of the sun over
//         the camera
// [7]     how much the light of the sky comes from above alone, x and z of the side where the sun stands behind the clouds; what they
//         leave of it on the whole
// [8]     lightning: the way to it, how bright it is
// [9]     what a colour painted with the light of a clear day keeps: under the sky, and times the sun; how far the shade of the clouds
//         moves along x and z with each metre upwards
// [10]    lying on open ground before a change of the weather and after it: water, water, snow, snow
// [11]    the clouds as one sees them from below; the height of their base, 0 when water does not show them one by one
// [12]    the sky straight above them; world x and z to the level on the map of the ground: scale, 0 while it is not known
// [13]    the tracks in the snow: how much of their map a metre is, x and z of its middle, half its width in metres
// [14]    the square of [6] on that map: its middle, 1 / half its width; 1 / the metres that the texture of the snow covers
// [15]    a change of the weather that comes over the map: its way, in halves of the map; how far it is; 1 / what the middle has of it
// [16]    the camera; 1 / the metres that the volume of the mist reaches
// [17] [18] [19]  from there to the picture: across, up, how far in; w: half a texel of a slice, across and down; half the metres that one
//         looks into the mist on the ground
// [20]    a slice on the map of the ground, across and down; how many lie beside each other, and how many there are
// [21]    the mist on the ground: what is lost there in a metre; 1 / the metres up to where a third of it is left; the height of the
//         ground around the camera; half the metres of clear air between the mist and an eye above it
// [22]    its colour; 0 without any of it or of the sand below, 1 without the volume, 2 with it
// [23]    the way to the sun; its share of the light in the mist
// [24]    the wall of a storm of sand (Weather::wall): how far behind it a place is, times x and z and what is added, from -0.5 to 0.5 where
//         the sand grows; 1 / the metres up to where a third of it is left
// [25]    what is lost in the sand in a metre: before the wall, and how much more behind it; the way along the wall, x and z
// [26]    the colour of the sand; 1 while there is any
// [27]    a closed cover of clouds: the heights of its base and its top, what is lost in it in a metre, 1 / its thickness
// [28]    its colour from inside; 1 while it hangs where one can fly into it
// [29]    the light of the sky on snow in the open; 1 / how bright the ground has that light
// [30]    what the map lets its light be in this weather, times all of it
// [31]    the colour of the snow in a white light
// [32]    world x and z to what comes in beside a roof, on the map of the ground: offset, scale; how high it reaches there, before the
//         height that the map has for each place: far below everything without one
#if OPENBF2_SHORT_SHADERS
static const float4 WeatherData[33] = (float4[33])0;        // never any weather: the compiler leaves all that is here out
#else
float4 WeatherData[33];
#endif

// What stands on the level, seen from the sky: beside each other, near and level.
sampler WeatherRoofs : register(s12);
// Drops made by the engine: rg the way they lean, b where they are, a noise.
sampler WeatherDrops : register(s11);
// Where water stands and snow lies first, 128 metres of it, the numbers that a step goes by too (Game/Weather/WeatherPattern.h):
// r puddles, g snow, b a grain, a something broad.
sampler WeatherPattern : register(s10);
// The ground as the sky sees it, in two squares (Geom/Weather/CloudPictures.h). The one, two thirds of its width, is the whole level.
// r: how much lower a place is than around, g: how high the ground is there on the whole. The other lies around the camera. r: what the
// clouds leave of the sun. Below that a third one, around the camera too: r: what comes in beside the roofs, g: how high the ground is
// there (Geom/Weather/ShelterPictures.h). Under them the mist before the camera, in slices (Geom/Weather/AirPictures.h).
sampler WeatherGround : register(s9);
// Snow from near: its colour, SNOW_WHITE on the whole, and how high it is.
sampler WeatherSnow : register(s8);
// What went through it. r: how far it is pressed down, g: thrown up, b: gone.
sampler WeatherTracks : register(s7);

#define SNOW_WHITE 0.8                  // Geom/Weather/SurfacePictures.h
#define SNOW_GRAIN 4.7                  // times as fine as it is, it is seen from near once more
// A map has a light for its ground, one for what is built there, one for its trees and one for what moves, each for paints of its own. Snow is
// as white on all of them: the sky lights it as WeatherData[29] says, and the sun by so much of what each of them gets.
#define GROUND_SNOW_SUN 1.15
#define BUILT_SNOW_SUN 0.6

bool WeatherShows()
{
	return WeatherData[2].w > 0.5;
}

// 0: no water and no snow is drawn on surfaces; 1 to 4.
float WeatherDetail()
{
	return WeatherData[2].w - 1.0;
}

float RoofTap(float2 uv, float depth)
{
	return tex2Dlod(WeatherRoofs, float4(uv, depth, 0.0)).r;
}

// ---- the light under clouds ------------------------------------------------------------------------------

float2 OnGroundMap(float3 world)
{
	return (world.xz - WeatherData[9].zw * world.y) * WeatherData[6].z + WeatherData[6].xy;
}

float ShadeAt(float2 uv)
{
	float2 away = abs(uv - WeatherData[14].xy) * WeatherData[14].z;
	return lerp(WeatherData[7].w, tex2Dlod(WeatherGround, float4(uv, 0.0, 0.0)).r, saturate((1.0 - max(away.x, away.y)) * 6.0));
}

// What the clouds leave of the sun at this place, 1 without a weather.
float CloudsOver(float3 world)
{
	float left = 1.0;
	if (WeatherShows())
	{
		left = WeatherData[6].w;
		if (WeatherData[6].z > 0.0)
			left = ShadeAt(OnGroundMap(world));
		left = lerp(left, 1.0, saturate((world.y - WeatherData[27].x) * WeatherData[27].w));      // for who flies above them
	}
	return left;
}

// The colours of the sun that the engine hands out have already lost what they lose over the camera: the rest, from CloudsOver.
float BesideCamera(float left)
{
	return WeatherShows() ? left / WeatherData[6].w : 1.0;
}

// The same for a colour that has the light of a clear day painted into it.
float3 DayLeft(float left)
{
	return WeatherShows() ? (WeatherData[9].x + WeatherData[9].y * left) * WeatherData[30].rgb : 1.0;
}

// The way to the sun, with or without its shadows.
float3 TowardsSun()
{
	return normalize(float3(WeatherData[9].z, 1.0, WeatherData[9].w));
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

// ---- where it lies -----------------------------------------------------------------------------------------

// Where the maps from above have this place, as RoofLook takes it: xy, its depth, 0. `close`: in the finer one, `known`: in any.
float4 FromAbove(float3 world, out float close, out float known)
{
	float4 both = world.xzxz * WeatherData[0] + WeatherData[1];
	float4 away = abs(both * float4(4.0, 2.0, 4.0, 2.0) - float4(1.0, 1.0, 3.0, 1.0));
	float2 inside = saturate((0.98 - max(away.xz, away.yw)) * 1000000.0);
	close = inside.x;
	known = max(inside.x, inside.y);
	// The texels of the level are metres wide: a sloping roof must not shade itself.
	return float4(close > 0.5 ? both.xy : both.zw, saturate(world.y * WeatherData[2].x + (close > 0.5 ? WeatherData[2].y : WeatherData[5].w)), 0.0);
}

float RoofLook(float4 at)
{
	return tex2Dlod(WeatherRoofs, at).r;
}

// What the wind carries in beside a roof: the share of the sky that the ground sees there, twice, for half of it is all that is left right
// under the edge. Nothing where a wall holds the roof, and not on what stands higher than a man. The edge of the map has nothing in it: that
// is what lies around it.
float CarriedIn(float3 world)
{
	float2 at = clamp(world.xz * WeatherData[32].z + WeatherData[32].xy, float2(0.666993, 0.333659), float2(0.999674, 0.666341));
	float2 seen = tex2Dlod(WeatherGround, float4(at, 0.0, 0.0)).rg;
	return saturate(seen.x) * saturate(seen.y + WeatherData[32].w - world.y);
}

// 1 where nothing is above this place. Beyond the maps too. Close to the camera wind blows it under what is narrow: a pipe, the arm
// of a crane.
float OpenSky(float3 world)
{
	float close, known, side = WeatherData[2].z;                // the texture is twice as wide as it is high
	float4 at = FromAbove(world, close, known);
	float open = (RoofLook(at + float4(-1.5, -1.2, 0.0, 0.0) * side) + RoofLook(at + float4(0.6, -3.0, 0.0, 0.0) * side)
	            + RoofLook(at + float4(1.5, 1.2, 0.0, 0.0) * side) + RoofLook(at + float4(-0.6, 3.0, 0.0, 0.0) * side)) * 0.25;
	if (open < close * 0.99)
	{
		// Two metres and a half.
		float around = RoofLook(at + float4(-17.85, -35.7, 0.0, 0.0) * side) + RoofLook(at + float4(17.85, -35.7, 0.0, 0.0) * side)
		             + RoofLook(at + float4(17.85, 35.7, 0.0, 0.0) * side) + RoofLook(at + float4(-17.85, 35.7, 0.0, 0.0) * side);
		open = max(max(open, saturate(around - 2.75) * 0.7), CarriedIn(world));
	}
	return max(open, 1.0 - known) * step(WeatherData[4].w, world.y);     // not the bed of a river, seen through it
}

// The same by one look, for what has many layers over each other.
float OpenSkyOnce(float3 world)
{
	float close, known;
	float4 at = FromAbove(world, close, known);
	return max(max(RoofLook(at), 1.0 - known), CarriedIn(world));
}

// How much lower the ground is here than around, and how high it is on the whole.
float2 LandAt(float3 world)
{
	float2 land = float2(0.0, WeatherData[21].z);
	if (WeatherData[12].w > 0.0)
		land = tex2Dlod(WeatherGround, float4(clamp(world.xz * WeatherData[12].w + 0.33333, 0.0005, 0.6661), 0.0, 0.0)).rg;
	return land;
}

// x, y: the water and the snow that lie at this place on open ground, 0 while none is drawn; z: how much lower it is than around.
float3 LyingAt(float3 world)
{
	float3 lying = 0.0;
	if (WeatherDetail() > 0.5)
	{
		// Weather::fallenAt.
		float along = dot(world.xz, WeatherData[15].xy);
		float come = saturate((WeatherData[15].z + 0.3 * along / (abs(along) + 3.0)) * 1.66667 - 0.66667);
		come = saturate(come * come * (3.0 - 2.0 * come) * WeatherData[15].w);
		lying.xy = lerp(WeatherData[10].xz, WeatherData[10].yw, come);
		lying.z = LandAt(world).r;
	}
	return lying;
}

// ---- the mist on the ground --------------------------------------------------------------------------------

float4 MistSlice(float2 at, float slice)
{
	float row = floor((slice + 0.5) / WeatherData[20].z);
	return tex2Dlod(WeatherGround, float4((float2(slice - row * WeatherData[20].z, row) + at) * WeatherData[20].xy + float2(0.0, 0.666667), 0.0, 0.0));
}

// Drops of a mist send most of the light on the way that it has: around the sun it is brighter, 2.3 times at most, 0.75 behind.
float MistSun(float3 way)
{
	// Henyey and Greenstein, 0.45. A local constant for it would be an internal error of the old compiler.
	return 0.65 + 0.35 * 0.7975 / pow(1.2025 - 0.9 * dot(way, WeatherData[23].xyz), 1.5);
}

// The mean of exp(-height) over a way that goes straight from one height to another.
float MistMean(float from, float to)
{
	float low = max(from, -1.0), high = max(to, -1.0), rise = high - low;
	return abs(rise) > 0.02 ? (exp(-low) - exp(-high)) / rise : exp(-low);
}

#if defined(OPENBF2_COMPILER)
// The wall of a storm of sand from before it: heaps that roll over each other. How tall it stands at this place, and how bright it is,
// the more so on top of a heap. `at`: metres along the wall, metres above the ground.
float2 WallLook(float2 at)
{
	at.y -= 5.0 * WeatherData[4].x;                             // a whole number of times over each of these before the seconds begin again
	float broad = tex2Dlod(WeatherPattern, float4(at / 2500.0, 0.0, 1.0)).a;
	float heap = tex2Dlod(WeatherPattern, float4(at / 500.0, 0.0, 2.5)).a;
	float over = tex2Dlod(WeatherPattern, float4((at + float2(0.0, 40.0)) / 500.0, 0.0, 2.5)).a;
	float fine = tex2Dlod(WeatherPattern, float4(at.yx / 125.0, 0.0, 2.0)).a;
	float overFine = tex2Dlod(WeatherPattern, float4((at.yx + float2(10.0, 0.0)) / 125.0, 0.0, 2.0)).a;
	return float2(0.6 + 0.55 * broad + 0.3 * heap, 0.85 + 0.18 * broad + 0.44 * (heap - over) + 0.14 * (fine - overFine));
}
#endif

// What the mist and the sand between two places add to the light from the second, and in w what they leave of it: Weather::mistBetween.
float4 MistAlong(float3 from, float3 world, float3 way)
{
	float metres = length(world - from);
	float here = from.y - LandAt(from).y, there = world.y - LandAt(world).y;
	float lost = WeatherData[21].x * metres * MistMean(here * WeatherData[21].y, there * WeatherData[21].y);
	float glow = 1.0 - WeatherData[23].w + WeatherData[23].w * MistSun(way);
	// Who looks down on a mist has clear air before it, more of it the flatter he looks, and into a thin one he looks far. That air hides it
	// as it hides the ground, only that there is no edge to where it does: both end in the colour of the horizon.
	float through = saturate(1.0 - (WeatherData[21].w / max(-way.y, 0.0001) + WeatherData[19].w) * FogRange.x);
	float3 light = lerp(FogColor.rgb, WeatherData[22].rgb * glow, through * through) * lost;
	if (WeatherData[26].w > 0.5)
	{
		// The wall of a storm is a plane here. What counts is how much of the way lies behind it.
		float2 behind = float2(dot(from.xz, WeatherData[24].xy), dot(world.xz, WeatherData[24].xy)) + WeatherData[24].z;
		float rise = behind.x - behind.y;
		float cross = saturate(behind.x / (abs(rise) > 0.0001 ? rise : 0.0001));
		float begin = behind.x >= 0.0 ? 0.0 : behind.y > 0.0 ? cross : 1.0;
		float end = behind.y >= 0.0 ? 1.0 : behind.x > 0.0 ? cross : 0.0;
		float tall = WeatherData[24].w, bright = 1.0;
		#if defined(OPENBF2_COMPILER)
			if (behind.x * behind.y < 0.0)
			{
				float3 entry = lerp(from, world, cross);
				float2 look = lerp(1.0, WallLook(float2(dot(entry.xz, WeatherData[25].zw), lerp(here, there, cross))), saturate(metres * cross / 60.0));
				tall /= look.x;
				bright = look.y;
			}
		#endif
		float part = end > begin ? (end - begin) * MistMean(lerp(here, there, begin) * tall, lerp(here, there, end) * tall) : 0.0;
		float sand = max(WeatherData[25].x * MistMean(here * tall, there * tall) + WeatherData[25].y * part, 0.0) * metres;
		light += WeatherData[26].rgb * (bright * sand * glow);
		lost += sand;
	}
	float left = exp(-lost);
	return float4(light * ((1.0 - left) / max(lost, 0.00001)), left);
}

// Metres of cloud between two places, for who flies into a closed cover of them.
float CloudBetween(float from, float to, float metres)
{
	float2 inside = clamp(float2(from, to), WeatherData[27].x, WeatherData[27].y);
	float rise = to - from;
	return metres * (abs(rise) > 1.0 ? (inside.y - inside.x) / rise : 1.0 - step(0.001, abs(from - inside.x)));
}

#define CLOUDS_NEAR 250.0               // metres: up to here the volume has the clouds as they are, ever less of them from 50 metres on

// The same for all that lies before the camera. The sky has its clouds already.
float4 MistBefore(float3 world, uniform bool clouds)
{
	float4 mist = float4(0.0, 0.0, 0.0, 1.0);
	float3 away = world - WeatherData[16].xyz, from = WeatherData[16].xyz;
	float far = length(away), past = far;
	if (WeatherData[22].w > 1.5)
	{
		float3 clip = float3(dot(away, WeatherData[17].xyz), dot(away, WeatherData[18].xyz), dot(away, WeatherData[19].xyz));
		float2 inset = float2(WeatherData[17].w, WeatherData[18].w);
		float2 at = clamp(clip.xy / max(clip.z, 0.001) * float2(0.5, -0.5) + 0.5, inset, 1.0 - inset);
		// A slice reaches as far as the square of its number.
		float reached = far * WeatherData[16].w;
		float slice = sqrt(saturate(reached)) * WeatherData[20].w - 1.0;
		float first = max(floor(slice), 0.0);
		float4 behind = lerp(MistSlice(at, first), MistSlice(at, min(first + 1.0, WeatherData[20].w - 1.0)), saturate(slice - first));
		mist = lerp(mist, behind, saturate(slice + 1.0));
		past = far - 1.0 / max(WeatherData[16].w, 0.000001);
		from += away * saturate(1.0 / max(reached, 0.001));
	}
	if (past > 0.0)
	{
		// Beyond the volume, or without one.
		float4 beyond = MistAlong(from, world, away / max(far, 0.001));
		mist.rgb += beyond.rgb * mist.a;
		mist.a *= beyond.a;
	}
	if (clouds && WeatherData[28].w > 0.5)
	{
		float begin = WeatherData[22].w > 1.5 ? min(0.6 * CLOUDS_NEAR, far) : 0.0;
		float left = exp(-WeatherData[27].z * CloudBetween(WeatherData[16].y + away.y * begin / max(far, 0.001), world.y, far - begin));
		mist.rgb += WeatherData[28].rgb * (mist.a * (1.0 - left));
		mist.a *= left;
	}
	return mist;
}

// ---- textures that lie on any plane ------------------------------------------------------------------------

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

// The snow itself, `scale` times in a metre.
float4 ReadSnow(DropPlace place, float scale)
{
	return tex2Dgrad(WeatherSnow, place.at * scale, place.right * scale, place.down * scale);
}

// The same place turned a little: two sizes of one texture that lie askew to each other do not show where it begins again.
DropPlace Turned(DropPlace place)
{
	DropPlace turned;
	turned.at = float2(place.at.x * 0.8 - place.at.y * 0.6, place.at.x * 0.6 + place.at.y * 0.8);
	turned.right = float2(place.right.x * 0.8 - place.right.y * 0.6, place.right.x * 0.6 + place.right.y * 0.8);
	turned.down = float2(place.down.x * 0.8 - place.down.y * 0.6, place.down.x * 0.6 + place.down.y * 0.8);
	return turned;
}

// ---- water -----------------------------------------------------------------------------------------------------

// The sky in this direction, as water mirrors it. The clouds are those that shade the ground: the one that this way comes to shades the
// place that the sun looks at through it.
float3 SkyMirrored(float3 way, float3 world)
{
	float up = max(way.y, 0.02);
	float3 above = float3(world.x, WeatherData[11].w, world.z);
	above.xz += way.xz * ((WeatherData[11].w - world.y) / up);
	float cloud = 1.0 - lerp(WeatherData[7].w, ShadeAt(OnGroundMap(above)), step(0.5, WeatherData[11].w));
	return lerp(WeatherData[5].rgb, lerp(WeatherData[12].rgb, WeatherData[11].rgb, saturate(cloud * 1.15)), smoothstep(0.0, 0.5, up));
}

#if defined(OPENBF2_COMPILER)
// What stands beyond a wet place shows in it, dark before the sky: how much of the sky is left this way. The map from above knows heights
// alone, so whatever has a roof is closed down to the ground here. No step is longer than half a house, and where one finds something it
// asks again halfway back, or the edges of all this would be the teeth of a saw.
float BeyondAt(float3 at, float low)
{
	float close, known;
	return (1.0 - RoofLook(FromAbove(float3(at.x, low, at.z), close, known))) * known;
}

float SkyBeyond(float3 world, float3 way)
{
	bool finest = WeatherDetail() > 3.5;
	float left = 1.0, reach = 0.6, before = 0.0, grows = finest ? 0.2 : 0.42, most = finest ? 2.2 : 5.0;
	way.y = max(way.y, 0.015);
	// A floor, a bridge or a slope is no wall beside itself.
	float base = world.y + 0.35, climbs = way.y + 0.04;
	[loop]
	for (int i = 0; i < 48; i++)
	{
		float3 at = world + way * reach;
		float hidden = BeyondAt(at, base + climbs * before);
		[branch]
		if (hidden > 0.0)
		{
			// Between the two places, where does it begin, and does the way still pass under its top there?
			float inside = reach, outside = before;
			for (int k = 0; k < 3; k++)
			{
				float middle = 0.5 * (inside + outside);
				if (BeyondAt(world + way * middle, base + climbs * before) > 0.5)
					inside = middle;
				else
					outside = middle;
			}
			hidden = BeyondAt(world + way * (inside + 0.02 * reach), base + climbs * inside);
			// What is far lies in the air, as light as the sky low over the horizon.
			left = min(left, 1.0 - hidden * saturate(1.15 - reach * 0.0025));
			if (left < 0.1)
				break;
		}
		before = reach;
		reach += min(reach * grows, most) * (reach > 60.0 ? 6.0 : 1.0);
		if (reach > 260.0)
			break;
	}
	return left;
}
#endif

// The rings that drops make, one at a time in each cell of two planes over each other. How much they lean calm water.
float2 Rings(DropPlace place)
{
	float4 at = float4(place.at * 4.3, place.at.x * 3.1 - place.at.y * 2.3, place.at.x * 2.3 + place.at.y * 3.1);
	float4 cell = floor(at);
	float2 turn = float2(dot(cell.xy, float2(0.7549, 0.5698)), dot(cell.zw, float2(0.7549, 0.5698)) + 0.31) + WeatherData[4].x * 1.5;
	float2 age = frac(turn);
	float4 from = at - cell - 0.5 - (frac((turn - age).xxyy * float4(0.6180, 0.3247, 0.6180, 0.3247)) - 0.5) * 0.45;
	float2 away = sqrt(float2(dot(from.xy, from.xy), dot(from.zw, from.zw))) + 0.0001;
	float2 wave = clamp((away - age * 0.42) * 10.8, -1.0, 1.0);
	wave *= (1.0 - wave * wave) * (1.0 - age) * (1.0 - age) * saturate(4.0 - 8.0 * away) * 2.6 / away;
	return from.xy * wave.x + from.zw * wave.y;
}

// How strongly they are seen here: from afar the picture is too coarse for them.
float RingsShow(DropPlace place)
{
	return WeatherDetail() > 2.5 ? min(1.0, WeatherData[3].x * 1.6) * saturate(1.6 - 14.0 * max(length(place.right), length(place.down))) : 0.0;
}

// ---- open ground, roads and what is built ------------------------------------------------------------------------

struct OpenSurface
{
	float3 paint;               // its colour, for the two lights below
	float3 sky, sun;            // the light that it gets from either
	float3 position;            // world
	float3 smooth, normal;      // world, without its own relief and with it
	float3 view, toSun;
	float height;               // of its own texture here: 0 low, 1 high. What is low fills first
	float drinks;               // 1 earth, 0 what gets no darker when it is wet
	float counts;               // 0 where nothing of it is seen
	float open;                 // how much of the sky it sees: 0.8 to 1 under the open one
	float3 onSnow;              // the light of the sun on snow there: GROUND_SNOW_SUN or BUILT_SNOW_SUN times that above
	DropPlace place;
};

// White as snow is in this light, without ever reaching the end of the scale: in the sun its relief is still seen.
float3 SnowIn(float3 color)
{
	return min(color, 0.6) + 0.37 * (1.0 - exp(-max(color - 0.6, 0.0) / 0.37));
}

float Brightness(float3 color)
{
	return dot(color, float3(0.3, 0.55, 0.15));
}

// How much of the sky the ground sees that has this light from it, lamps and lightning counted in.
float OpenGround(float3 sky)
{
	return Brightness(sky) * WeatherData[29].w;
}

// The light of a lamp over ground on which snow lies. Lamps are as bright as brown earth needs them, and added as colours are: on snow by
// day the flash of a rifle would be a white disc with an edge. So a third of them, added to the light of the sky as light is. Not under a
// roof, where no snow is.
float3 LampOnSnow(float3 lamp, float3 world)
{
	float sky = 1.0 / max(WeatherData[29].w, 0.05), bright = Brightness(lamp), seen = 0.35 * bright, snow = 0.0;
	if (WeatherData[3].w > 0.0 && WeatherDetail() > 0.5)
		snow = WeatherData[3].w * OpenSkyOnce(world + float3(0.0, 0.25, 0.0));
	return lamp * lerp(1.0, (sqrt(sky * sky + seen * seen) - sky) / max(bright, 0.001), snow);
}

// The light on snow. That of the sun is as yellow as the earth and the grass of a map can bear: snow shows it as it is.
float3 SnowLight(float open, float3 sun)
{
	return WeatherData[29].rgb * open + lerp(Brightness(sun), sun, 0.4);
}

// The paint of snow on what is lit by `light` as a whole.
float3 SnowPaint(float3 light, float open, float3 sun)
{
	return SnowIn(WeatherData[31].rgb * SnowLight(open, sun)) / max(light, 0.001);
}

// The normal of a surface whose texture says how high it is, in metres. Reads the pixels beside it: not in a branch.
float3 BentBy(float height, float3 position, float3 normal)
{
	float3 right = ddx(position), down = ddy(position);
	float3 a = cross(down, normal), b = cross(normal, right);
	float whole = dot(right, a);
	float3 slope = sign(whole) * (ddx(height) * a + ddy(height) * b);
	return normalize(max(abs(whole), 0.0000001) * normal - slope);
}

// What the surface looks like with the water and the snow that lie on it, and how much of it is `covered` by the snow. `close` adds what
// is only seen from near: rings, lumps, tracks.
// The compilers of the game take twenty seconds over all of it: without the one of Windows (OPENBF2_COMPILER) there are colours alone.
float3 WeatheredOpen(OpenSurface s, uniform bool close, out float covered)
{
	covered = 0.0;
	float3 color = s.paint * (s.sky + s.sun);
	float3 lying = LyingAt(s.position);
	float open = 0.0, ashore = s.position.y - WeatherData[4].w;
	if ((lying.x + lying.y) * s.counts > 0.003)
		open = OpenSky(s.position + s.smooth * 0.35 + float3(0.0, 0.25, 0.0)) * saturate(ashore * 4.0 + 1.0);

	float detail = WeatherDetail();
	float drunk = 0.0, pool = 0.0, gathers = 0.0;
	float3 paint = s.paint;
	if (open > 0.003)
	{
		// From afar the patches run into each other.
		float coarse = log2(length(s.place.right) * length(s.place.down) * 4.0 + 0.0001) * 0.5;
		float4 pattern = tex2Dlod(WeatherPattern, float4(s.position.xz / 128.0, 0.0, coarse));
		#if defined(OPENBF2_COMPILER)
			float fine = (ReadDrops(s.place, 0.6, 0.0).a + ReadDrops(Turned(s.place), 0.2, 0.0).a - 1.0) * 0.7;
		#else
			float fine = pattern.b - 0.5;
		#endif

		// The waves take it at a shore, up to a knee above the water.
		lying.y *= saturate(ashore * 2.5 + fine * 0.8);
		// How thick the snow is, snowOn of WeatherPattern.h: from 1 on it hides all that is not high. It fills what is low first.
		float thick = saturate(1.5 * lying.y - 0.5 * pattern.g) * 2.0 * open;
		// Beside a roof it gets thinner and thinner instead: powder that the wind has carried in, and the ground through it.
		covered = saturate((thick - saturate(s.height * 0.4 + fine * 0.7 + 0.35) * lerp(0.35, 1.0, open)) * lerp(0.8, 2.7, open))
		        * saturate(open * 1.4)
		        * smoothstep(0.42, 0.78, s.smooth.y + (s.normal.y - s.smooth.y) * 0.5 + fine * 0.25);
		float wet = max(lying.x * open, saturate(thick * 2.0) * 0.4 * (1.0 - covered));

		// Earth and concrete drink the water and get darker, first where it stays longest: half as bright, in the steps of a picture.
		drunk = saturate(wet * 1.7 - pattern.g * 0.7);
		#if defined(OPENBF2_COMPILER)
			// On a wall it runs down, more on the side that the wind comes from.
			float steep = saturate(1.4 - 2.0 * s.smooth.y);
			if (steep > 0.0)
			{
				float run = ReadDrops(s.place, float2(0.31, 0.02), 0.0).a * 0.55 + ReadDrops(s.place, float2(1.7, 0.09), 0.37).a * 0.45;
				drunk *= lerp(1.0, saturate(run * 2.4 - 0.6 - 0.05 * dot(s.smooth.xz, WeatherData[4].yz)), steep);
			}
		#else
			drunk *= saturate(s.smooth.y * 0.7 + 0.55);
		#endif
		float grey = dot(paint, float3(0.3, 0.55, 0.15));
		paint = lerp(paint, max(lerp(grey, paint, 1.2), 0.0) * lerp(0.88, 0.7, s.drinks), drunk);

		#if defined(OPENBF2_COMPILER)
		// Puddles, on level ground: puddleShare there. The last water stands in them. Far away there are too many to be seen apart.
		float share = saturate(wet * 1.25 - 0.15) * (0.14 + 0.4 * lying.z) * saturate(1.75 - 0.5 * coarse);
		float shore = share - (pattern.r + fine * 0.1 + (s.height - 0.5) * 0.12);
		float level = saturate(s.smooth.y * 25.0 - 24.0) * (1.0 - covered) * step(1.5, detail) * step(0.001, share) * saturate(ashore * 8.0);
		// As sharp as the picture is fine there.
		float edge = 40.0 / (1.0 + 6.0 * max(length(s.place.right), length(s.place.down)));
		pool = saturate(shore * edge + 0.5 - 0.0125 * edge) * level;
		drunk = max(drunk, saturate(shore * 14.0 + 0.9) * level);
		gathers = saturate(shore * 5.0 + 1.0);              // the film gets thicker towards them
		paint *= 1.0 - (0.25 + 0.3 * saturate(shore * 6.0)) * pool;
		#else
		color = lerp(paint * (s.sky + s.sun), SnowIn(WeatherData[31].rgb * SnowLight(s.open, s.onSnow)), covered);
		#endif
	}

	#if defined(OPENBF2_COMPILER)
	if (drunk > 0.003)
	{
		float3 normal = lerp(s.normal, float3(0.0, 1.0, 0.0), pool);
		if (close)
		{
			float rings = RingsShow(s.place) * pool * open;
			if (rings > 0.0)
				normal.xz += Rings(s.place) * (0.35 * rings);
		}
		normal = normalize(normal);

		// The sky in it: a film is rough and thin where the ground is high, a puddle is a mirror.
		float3 mirrored = reflect(-s.view, normal);
		mirrored.y = abs(mirrored.y);
		float grazing = Grazing(normal, s.view);
		// (The colours are those of a screen: what is reflected weighs more among them than in the light itself.)
		float film = drunk * (1.0 - 0.6 * s.height) * (1.0 - pool) * lerp(0.8, 0.5, s.drinks) * (0.7 + 0.6 * gathers)
		           * pow(0.01 + 0.8 * grazing, 0.6);
		float mirror = pool * pow(0.02 + 0.98 * grazing, 0.55);
		float glint = saturate(dot(mirrored, s.toSun));
		float3 beyond = SkyMirrored(mirrored, s.position);
		// What stands beyond shows in a puddle alone. A film is no mirror: it is as light as the place is open, without an edge where the sky ends.
		float left = saturate(s.open);
		if (detail > 2.5 && pool > 0.02)
			left = lerp(left, SkyBeyond(s.position, mirrored), pool);
		beyond *= lerp(0.38, 1.0, left);
		glint *= left;
		color = lerp(paint * (s.sky + s.sun), beyond, film + mirror)
		      + s.sun * (pow(glint, 24.0) * film * 2.0 + pow(glint, 600.0) * pool * 6.0);
	}

	// Snow: lumps, and what went through it, in the light that there is.
	float3 bent = s.smooth, white = WeatherData[31].rgb;
	float trodden = 0.0, scorched = 0.0;
	if (covered * (detail - 1.5) > 0.0)
	{
		// The same shapes as large as a yard, without what is small in them.
		float3 uv = s.position.xzx * (WeatherData[14].w * 0.137);
		float2 right = s.place.right * (WeatherData[14].w * 0.55), down = s.place.down * (WeatherData[14].w * 0.55);
		float4 drift = tex2Dgrad(WeatherSnow, uv.xy, right, down);
		float along = tex2Dgrad(WeatherSnow, uv.xy + float2(0.012, 0.0), right, down).a;
		float across = tex2Dgrad(WeatherSnow, uv.xy + float2(0.0, 0.012), right, down).a;
		white *= 0.5 + drift.rgb * (0.5 / SNOW_WHITE);
		bent.xz += (drift.a - float2(along, across)) * 0.8;
		if (close)
		{
			uv /= 0.137;
			right *= 0.75 / 0.55;       // a little sharper than each pixel needs
			down *= 0.75 / 0.55;
			#if defined(SNOW_WITHOUT_GRAIN)
			float beside = 0.005, bends = 1.5;
			#else
			// How far apart its heights are read: before one's feet the edge of each lump shows, and further away nothing that would only glitter.
			float beside = clamp(1.5 * max(length(right), length(down)), 0.0018, 0.005), bends = 0.125 / sqrt(beside);
			#endif
			float4 here = tex2Dgrad(WeatherSnow, uv.xy, right, down);
			along = tex2Dgrad(WeatherSnow, uv.xy + float2(beside, 0.0), right, down).a;
			across = tex2Dgrad(WeatherSnow, uv.xy + float2(0.0, beside), right, down).a;
			white *= here.rgb / SNOW_WHITE;
			bent.xz += (here.a - float2(along, across)) * bends;
			#if !defined(SNOW_WITHOUT_GRAIN)
			// Who looks at the ground before his feet sees grains where a texture of a few metres has none left: the same picture finer, and
			// askew to itself. Further away its smaller levels take it back.
			float2 finer = float2(uv.x * 0.8 - uv.y * 0.6, uv.x * 0.6 + uv.y * 0.8) * SNOW_GRAIN;
			right = float2(right.x * 0.8 - right.y * 0.6, right.x * 0.6 + right.y * 0.8) * SNOW_GRAIN;
			down = float2(down.x * 0.8 - down.y * 0.6, down.x * 0.6 + down.y * 0.8) * SNOW_GRAIN;
			here = tex2Dgrad(WeatherSnow, finer, right, down);
			along = tex2Dgrad(WeatherSnow, finer + float2(0.004, 0.003), right, down).a;
			across = tex2Dgrad(WeatherSnow, finer + float2(-0.003, 0.004), right, down).a;
			white *= -0.2 + dot(here.rgb, 0.4 / SNOW_WHITE);       // no colours: those are noise by now
			bent.xz += (here.a - float2(along, across)) * 1.4;
			#endif
		}
	}
	float2 lean = normalize(bent).xz;
	if (close)
	{
		float2 fromMiddle = abs(s.position.xz - WeatherData[13].yz);
		float inside = saturate((WeatherData[13].w - max(fromMiddle.x, fromMiddle.y)) * 0.2);
		if (covered * inside > 0.0)
		{
			float2 at = s.position.xz * WeatherData[13].x;
			float beside = WeatherData[13].x * 0.05;
			float3 track = tex2Dlod(WeatherTracks, float4(at, 0.0, 0.0)).rgb * inside;
			float2 trackRight = tex2Dlod(WeatherTracks, float4(at.x + beside, at.y, 0.0, 0.0)).rg * inside;
			float2 trackDown = tex2Dlod(WeatherTracks, float4(at.x, at.y + beside, 0.0, 0.0)).rg * inside;
			bent.xz += (track.g * 0.6 - track.r - float2(trackRight.g * 0.6 - trackRight.r, trackDown.g * 0.6 - trackDown.r)) * 1.5;
			trodden = track.r;
			scorched = track.b * covered;
			covered -= scorched;
		}
	}
	color *= 1.0 - scorched * float3(0.5, 0.58, 0.64);         // thrown up earth
	if (covered > 0.0)
	{
		bent = normalize(bent);
		// (Clouds are brighter where the sun is behind them: without that, no shape would show under a closed sky. What went through the
		// snow has less of it, and is dark for its depth: lit from the side alone, a hollow looks like a lump.)
		if (close)
			lean = lerp(lean, bent.xz, 0.3);
		float3 light = SnowLight(s.open * (SkyFrom(normalize(bent + s.smooth)) / max(SkyFrom(s.smooth), 0.3))
			* ((1.0 - 0.42 * trodden) * (1.0 + 0.5 * dot(lean - s.smooth.xz, s.toSun.xz))),
			s.onSnow * (saturate(dot(bent, s.toSun)) / max(dot(s.smooth, s.toSun), 0.2) * (1.0 - 0.15 * trodden)));
		color = lerp(color, SnowIn(white * light), covered);
	}
	#endif
	return color;
}

// ---- what moves ---------------------------------------------------------------------------------------------------

// Wets a surface and lays snow on it.
//   paint, normal, gloss  of the surface, `normal` in world space; they come back changed
//   smooth                its normal without its own relief, world space
//   wet, snow             how much of each this surface carries, 0 to 1
//   falling               how much rain reaches it now
//   soaks                 1 for cloth, which darkens; 0 for metal and glass, which bead
//   white                 the paint of snow: every kind of surface is lit in its own way
// The answer is how strongly the water on it mirrors: SkyOnWater.
float Weathered(inout float3 paint, inout float3 normal, inout float gloss, float3 smooth, DropPlace drops,
                float wet, float snow, float falling, float soaks, float3 white)
{
	float4 coarse = ReadDrops(drops, 1.3, 0.0);
	// Broad patches too.
	coarse.a = coarse.a * 0.35 + ReadDrops(Turned(drops), 0.137, 0.0).a * 0.65;
	float mirrored = 0.0;
	float covered = 0.0;
	float4 flakes = SNOW_WHITE;
	if (snow > 0.0)
	{
		// It lies on what looks at the sky, in patches first, and what stands out of the surface shows through it last. Where it is thin it
		// is powder: the grain of the snow itself decides, not a line around a patch.
		flakes = ReadSnow(drops, 1.7);
		float low = 0.5 - (dot(paint, 0.3333) - 0.3) * 0.6;
		float lies = smoothstep(0.3, 0.9, smooth.y + (normal.y - smooth.y) * 0.7 + (coarse.a - 0.5) * 0.3);
		covered = saturate(snow * 3.0 - coarse.a * 1.5 - 0.35 + low * 0.7) * lies;
		covered = saturate(covered * (1.0 + 1.6 * covered) - (1.0 - covered) * 1.6 * (1.0 - flakes.a));
	}
	if (wet > 0.0)
	{
		float water = wet * (1.0 - covered);
		// Cloth drinks it unevenly; a film stays on the rest, with drops and threads that run down.
		float drunk = saturate(water * 1.6 - coarse.a * 0.6);
		paint *= 1.0 - drunk * lerp(0.1, 0.27, soaks);
		float beads = water * (1.0 - soaks);
		float shines = 0.0;
		if (beads > 0.01)
		{
			// As small as drops are on what one holds: larger ones look like paint.
			float4 bead = ReadDrops(drops, 13.0, 0.0);
			float steep = saturate(1.0 - abs(smooth.y));
			float4 thread = ReadDrops(drops, float2(6.0, 0.7), float2(0.0, WeatherData[4].x * 0.35));
			float runs = smoothstep(0.62, 0.78, thread.a) * steep * falling;
			float2 lean = (bead.rg * 2.0 - 1.0) * bead.b;
			float3 aside = normalize(float3(smooth.z, 0.001, -smooth.x));
			float3 along = cross(smooth, aside);
			normal = normalize(normal + (aside * lean.x + along * lean.y) * beads * 0.55 + aside * (thread.r - 0.5) * runs * 0.8);
			gloss = max(gloss, saturate(beads * (0.35 + 0.65 * max(bead.b, runs))));
			shines = beads * max(bead.b, runs);
			paint *= 1.0 - 0.22 * shines;
		}
		gloss = lerp(gloss, max(gloss, 0.3), water * soaks);
		mirrored = water * lerp(0.55, 0.16, soaks) + shines * 0.9;
	}
	if (covered > 0.0)
	{
		paint = lerp(paint, white * flakes.rgb * ((0.88 + 0.12 * coarse.a) / SNOW_WHITE), covered);
		normal = normalize(lerp(normal, smooth, covered * 0.6));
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

// ---- what grows ------------------------------------------------------------------------------------------------------

// Leaves, bark and grass: `facing` how much they look at the sky, 0 to 1; `noise` of their own texture; `white` the paint of snow, SnowPaint.
float3 WeatheredPlant(float3 paint, float3 world, float facing, float noise, float3 white)
{
	if (WeatherDetail() > 0.5)
	{
		float2 lying = LyingAt(world).xy;
		float grey = dot(paint, float3(0.3, 0.55, 0.15));
		paint = lerp(paint, max(lerp(grey, paint, 1.15), 0.0) * 0.8, lying.x);
		float covered = saturate(lying.y * 1.9 - 0.95 + facing * 1.1 - noise * 0.7) * saturate(lying.y * 4.0);
		paint = lerp(paint, white * (0.78 + 0.26 * noise), covered * 0.92);
	}
	return paint;
}

#endif
