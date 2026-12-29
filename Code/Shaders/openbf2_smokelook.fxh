// OpenBF2 engine shaders: what smoke that fills the room it is in looks like. docs/smoke-volume.md
//
// Where it is, heaps of two and four metres included, comes from the cells that tell the server what a bot sees (Code/BF2/Game/Smoke/SmokeVolume.cpp). Here it is torn into lobes, wisps and
// a veil at its edge, so that as much of it is left on the whole as thickOf() says there: whoever changes one of the two has to look at the other.
//
// Three steps, that openbf2_smoke.fx draws one after the other: SmokeFill puts what there is into a block of cells of its own, SmokeLit what light gets to each of them, and SmokeAlong
// follows a ray through that block. Whoever includes this file says before how its maps are read, so that a tool outside of the game can draw the same smoke:
// SMOKE_NOISE(place), SMOKE_WAYS(cell), SMOKE_BLOCK(at), SMOKE_HOLES(world) for what holes leave of it, SMOKE_LAMPS(world, thick) for other lights.

#define SMOKE_GRID float3(128.0, 64.0, 128.0)       // cells of the block; one picture has all its floors side by side
#define SMOKE_FLOORS float2(8.0, 8.0)

float3 SmokeCellAt(float2 at)
{
	float2 texel = floor(at * SMOKE_GRID.xz * SMOKE_FLOORS), tile = floor(texel / SMOKE_GRID.xz), within = texel - tile * SMOKE_GRID.xz;
	return (float3(within.x, tile.y * SMOKE_FLOORS.x + tile.x, within.y) + 0.5) / SMOKE_GRID;
}

float4 SmokeFloor(float number, float2 flat)
{
	return SMOKE_BLOCK((float2(fmod(number, SMOKE_FLOORS.x), floor(number / SMOKE_FLOORS.x)) + flat) / SMOKE_FLOORS);
}

// Of the block, between its cells. `cell`: 0 to 1 along each side.
float4 SmokeRead(float3 cell)
{
	float  high = clamp(cell.y * SMOKE_GRID.y - 0.5, 0.0, SMOKE_GRID.y - 1.001), below = floor(high);
	float2 flat = clamp(cell.xz, 0.5 / SMOKE_GRID.xz, 1.0 - 0.5 / SMOKE_GRID.xz);
	return lerp(SmokeFloor(below, flat), SmokeFloor(below + 1.0, flat), high - below);
}

float SmokeIn(float3 cell)
{
	float3 off = abs(cell - 0.5);
	return max(off.x, max(off.y, off.z)) < 0.499 ? 1.0 : 0.0;
}

// r: how much smoke there is, g: how far it is behind its edge, b: what it gets of the sky.
float4 SmokeFill(float2 at)
{
	float3 world = SmokeAll.xyz + SmokeCellAt(at) * SmokeAllSize.xyz, own = (world - SmokeBox.xyz) * SmokeCells.xyz;
	float4 ways = SMOKE_WAYS(own);
	float3 from = world - SmokeFrom.xyz, wind = float3(SmokeWind.x, 0.0, SmokeWind.y);
	float  seconds = SmokeFrom.w;
	// Slow lobes that roll up and with the wind, on those that its outline has already.
	float  lobes = (SMOKE_NOISE((from - (0.10 * wind + float3(0.0, 0.4 * SmokeWind.w, 0.0)) * seconds) / 6.0 + 0.37).r - 0.5) * 2.0 * saturate(0.25 * SmokeNow.x);
	float  behind = saturate((SmokeNow.x + lobes - ways.b * SmokeCells.w) * SmokeNow.y) * smoothstep(0.35, 0.65, ways.g) * SmokeIn(own);
	float4 result = float4(0.0, 0.0, ways.r, 1.0);
	[branch] if (behind > 0.001)
	{
		// What is finer is carried out of the source, up and with the wind, twice, and each fades out before it is drawn too far.
		float  away = length(from) + 0.3, turn = seconds / 5.0;
		float3 flow = from / away * 0.5 / (1.0 + 0.25 * away) + 0.5 * wind + float3(0.0, SmokeWind.w, 0.0);
		float2 heaps = 0.0;
		for (int k = 0; k < 2; ++k)
		{
			float  phase = frac(turn + 0.5 * k), share = 1.0 - abs(2.0 * phase - 1.0);
			float3 place = world - flow * (phase - 0.5) * 5.0 + 7.13 * k, bend = place / 9.0;
			place += (float3(SMOKE_NOISE(bend).r, SMOKE_NOISE(bend + 0.31).r, SMOKE_NOISE(bend + 0.67).r) - 0.5) * 1.1;
			heaps += lerp(SMOKE_NOISE(place / 6.0).bg, SMOKE_NOISE(place / 2.5).bg, 0.38) * share;
		}
		behind *= 0.5 + 0.5 * SmokeNow.w;                       // it is torn as it thins out
		float  eaten = saturate((1.0 - lerp(heaps.y, heaps.x, saturate(1.4 * behind + 0.55))));
		float  much = pow(saturate((0.9 * behind - eaten) / max(1.0 - eaten, 0.05)), 1.1) * lerp(0.33, 1.0, 0.9 * behind) * SmokeNow.w;
		result.rg = float2(much, behind) * SMOKE_HOLES(world);
	}
	return result;
}

// r: how much smoke; g: what of the sun gets there, as exp(-depth / 4); b: half of the light that comes from all sides, the sky's and what smoke throws to and fro of the sun's: that is why it is
// bright within a white cloud; a: how far it is behind its edge. `sun`: what walls and hills leave of it.
float4 SmokeLit(float2 at, float sun)
{
	float3 cell = SmokeCellAt(at);
	float4 here = SMOKE_BLOCK(at);
	float  depth = 0.0, over = 0.0, way = 0.1;
	int    k;
	for (k = 0; k < 7; ++k)
	{
		float  metres = 0.9 * way + 0.05;
		float3 there = cell + SmokeSunWay.xyz * (way + 0.5 * metres) / SmokeAllSize.xyz;
		depth += SmokeRead(there).r * SmokeIn(there) * metres;
		way += metres;
	}
	way = 0.25;
	for (k = 0; k < 3; ++k)
	{
		float3 there = cell + float3(0.1, 1.0, 0.05) * (1.5 * way) / SmokeAllSize.xyz;
		over += SmokeRead(there).r * SmokeIn(there) * way;
		way += way;
	}
	depth *= SmokeNow.z;
	over = lerp(0.24, 1.0, exp(-0.55 * SmokeNow.z * over)) * lerp(0.5, 1.0, sqrt(here.b)) + sun * 0.85 / (1.0 + 0.4 * depth);
	return float4(here.r, exp(-0.6 * depth) * sun, 0.5 * over, here.g);
}

// How thick it is there, with what is finer than the cells of the block.
float SmokeThick(float3 world, float4 block)
{
	float3 place = (world - float3(0.5 * SmokeWind.x, SmokeWind.w, 0.5 * SmokeWind.y) * SmokeFrom.w) / 0.95;
	float2 kind = float2(saturate(1.6 * block.a), 0.3), one = SMOKE_NOISE(place).bg, two = SMOKE_NOISE(2.7 * place + 0.4).bg;
	float  fine = lerp(lerp(one.y, one.x, kind.x), lerp(two.y, two.x, kind.x), kind.y) - 0.5;
	return saturate(block.r + 0.7 * fine * min(5.0 * block.r, 1.0) * (1.12 - block.r));
}

// Light that smoke throws once, twice and more often: each time half of it is left, comes from more sides and gets twice as deep. `towards`: 1 where the sun is behind it.
float4 SmokeThrows(float towards)
{
	float4 ahead = 0.38 * float4(1.0, 0.5, 0.25, 0.125), back = -0.15 * float4(1.0, 0.5, 0.25, 0.125);
	float4 both = 0.6 * (1.0 - ahead * ahead) / pow(max(1.0 + ahead * ahead - 2.0 * ahead * towards, 0.001), 1.5)
	            + 0.4 * (1.0 - back * back) / pow(max(1.0 + back * back - 2.0 * back * towards, 0.001), 1.5);
	return min(both, 1.5) * float4(1.0, 0.53, 0.281, 0.149);
}

float3 SmokeShine(float3 world, float4 block, float4 throws)
{
	float  twice = block.g * block.g;
	float3 all = 0.76 * SmokeSun.rgb * dot(throws, float4(twice * twice, twice, block.g, sqrt(block.g)));
	// The mod says how dark an effect gets, for thin smoke. In thick white smoke light goes to and fro: its dark side has some of the sun as well.
	all += (0.66 * lerp(SmokeShade.rgb, SmokeSun.rgb, 0.32) + 0.9 * SmokeSun.rgb * float3(0.16, 0.13, 0.08) * exp(-0.6 * max(world.y - SmokeFrom.y, 0.0))) * 2.0 * block.b;
	all *= 1.0 + 0.75 * SmokeWind.z;                            // eyes get used to it
	return all < 0.75 ? all : 1.0 - 0.25 * exp(3.0 - 4.0 * all);
}

// Where a ray is in a box: metres of `way`, which need not be one metre long.
float2 InBox(float3 from, float3 way, float3 low, float3 high)
{
	float3 slope = 1.0 / (abs(way) < 1.0e-5 ? 1.0e-5 : way);
	float3 a = (low - from) * slope, b = (high - from) * slope;
	float3 near = min(a, b), far = max(a, b);
	return float2(max(near.x, max(near.y, near.z)), min(far.x, min(far.y, far.z)));
}

// Along a ray, `way` one metre deep: rgb, the light of the smoke; a, what of the picture behind it is left. `haze`: how far away that light is, times what it hides.
float4 SmokeAlong(float3 eye, float3 way, float reach, float shift, out float haze)
{
	float  slant = length(way), left = 1.0;
	float2 span = InBox(eye, way, SmokeLow.xyz, SmokeHigh.xyz);
	span = float2(max(span.x, 0.05), min(span.y, reach)) * slant;
	float3 light = 0.0;
	haze = 0.0;
	[branch] if (span.y > span.x)
	{
		way /= slant;
		float4 throws = SmokeThrows(dot(way, SmokeSunWay.xyz));
		float  each = max(SmokeStep.x * (1.0 + 0.02 * span.x), (span.y - span.x) * SmokeStep.y), at = span.x + shift * each;
		[loop] for (int i = 0; i < SMOKE_STEPS; ++i)
		{
			if (at >= span.y || left < 0.012)
				break;
			float3 world = eye + way * at;
			float4 block = SmokeRead((world - SmokeAll.xyz) / SmokeAllSize.xyz);
			float  metres = each * (2.0 - left);                // nobody sees small things through thick smoke
			[branch] if (block.a > 0.008)
			{
				float thick = SmokeThick(world, block);
				[branch] if (thick > 0.003)
				{
					float taken = 1.0 - exp(-thick * SmokeNow.z * metres);
					light += left * taken * (0.92 * SmokeShine(world, block, throws) + SMOKE_LAMPS(world, thick));
					haze += left * taken * at;
					left *= 1.0 - taken;
				}
			}
			else
				metres *= 1.6;
			at += metres;
		}
	}
	return float4(light, left);
}

// The same for a layer of it, from `deep` metres before the eye to `apart` metres farther: where the depth of the scene cannot be read, layers are put into it one by one.
#define SMOKE_LAYER_STEPS 4
float4 SmokeLayer(float3 eye, float3 way, float deep, float apart, float shift)
{
	float  slant = length(way), each = apart / SMOKE_LAYER_STEPS, left = 1.0;
	float4 throws = SmokeThrows(dot(way, SmokeSunWay.xyz) / slant);
	float3 light = 0.0;
	[loop] for (int i = 0; i < SMOKE_LAYER_STEPS; ++i)
	{
		float3 world = eye + way * max(deep + (i + shift) * each, 0.05), cell = (world - SmokeAll.xyz) / SmokeAllSize.xyz;
		float4 block = SmokeRead(cell);
		[branch] if (SmokeIn(cell) * block.a > 0.008)
		{
			float thick = SmokeThick(world, block), taken = 1.0 - exp(-thick * SmokeNow.z * each * slant);
			light += left * taken * (0.92 * SmokeShine(world, block, throws) + SMOKE_LAMPS(world, thick));
			left *= 1.0 - taken;
		}
	}
	return float4(light, left);
}

// What of the sun is taken from a place on the ground, or on a wall, by the smoke between them.
float SmokeShadow(float3 world)
{
	float2 span = InBox(world, SmokeSunWay.xyz, SmokeAll.xyz, SmokeAll.xyz + SmokeAllSize.xyz);
	float  from = max(span.x, 0.0), each = (span.y - from) / 8.0, depth = 0.0;
	[branch] if (each > 0.0)
	{
		for (int i = 0; i < 8; ++i)
			depth += SmokeRead((world + SmokeSunWay.xyz * (from + (i + 0.5) * each) - SmokeAll.xyz) / SmokeAllSize.xyz).r;
		depth *= each * SmokeNow.z;
	}
	return 1.0 - exp(-0.45 * depth);
}
