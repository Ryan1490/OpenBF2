// OpenBF2 engine shaders: what the probes about the player say of the light at a place. docs/lamps.md
//
// Three grids about the camera, each probe with two small pictures of all ways (an octahedron laid flat, a border of one texel round it): what light comes from there and how much of the
// sky, and how far one sees. A probe behind a wall counts for nothing, for it does not see as far as this place is away (after RTXGI, Majercik and others 2019). Whoever includes this says how
// its maps are read: PROBE_LIGHT(uv), PROBE_FAR(uv), and has the grids in PROBE_GRID(n): the first probe in whole steps, and metres of a step. A shader of a surface hands the sampler on that it
// has for its paint: PROBE_TAKES and PROBE_GIVES.

#if !defined(PROBE_TAKES)
	#define PROBE_TAKES
	#define PROBE_GIVES
#endif

// How many grids there are, and how many probes about a place. A shader of a surface has them from its data: a driver that knows them writes the two loops out, twenty-four times two maps, and needs a
// second for each of a thousand shaders.
#if !defined(PROBE_ROUNDS)
	#define PROBE_ROUNDS PROBE_GRIDS
	#define PROBE_CORNERS 8
#endif

#define PROBE_ACROSS 24
#define PROBE_HIGH 12
#define PROBE_GRIDS 3
#define PROBE_LIGHT_SIDE 8          // texels of one picture with its border
#define PROBE_FAR_SIDE 16

float2 ProbeFold(float3 way)
{
	way /= abs(way.x) + abs(way.y) + abs(way.z);
	return way.y >= 0.0 ? way.xz : (1.0 - abs(way.zx)) * (way.xz >= 0.0 ? 1.0 : -1.0);
}

float3 ProbeUnfold(float2 flat)
{
	float3 way = float3(flat.x, 1.0 - abs(flat.x) - abs(flat.y), flat.y);
	if (way.y < 0.0)
		way.xz = (1.0 - abs(way.zx)) * (way.xz >= 0.0 ? 1.0 : -1.0);
	return normalize(way);
}

int3 ProbeWrap(int3 cell)
{
	float3 size = float3(PROBE_ACROSS, PROBE_HIGH, PROBE_ACROSS), at = (float3)cell;
	return (int3)(at - size * floor((at + 0.5) / size) + 0.25);
}

// Where a probe has its pictures: floors side by side, rows of the ground downwards, one grid below the other.

// rgb: the light that comes back from what is lit, a: how much of the sky, of 1 for a roof under the open sky.
// With PROBE_OPEN, `open` says how much of the sky is straight above: next to nothing inside of a house, whatever its windows.
float4 ProbesOfGrid(float3 place, float3 shifted, float3 normal, int grid, float4 where, inout float open PROBE_TAKES)
{
	float3 at = shifted / where.w - where.xyz;
	float3 first = floor(at), part = at - first, size = float3(PROBE_ACROSS, PROBE_HIGH, PROBE_ACROSS);
	float2 lit = ProbeFold(normal) * (0.5 * PROBE_LIGHT_SIDE - 1.0);
	#if defined(PROBE_OPEN)
		float over = 0.0;
	#endif
	float2 all_ = 1.0 / float2(PROBE_ACROSS * PROBE_HIGH, PROBE_ACROSS * PROBE_GRIDS);
	float4 sum = 0.0;
	float all = 0.0;
	int corners = PROBE_CORNERS;
	[loop] for (int i = 0; i < corners; ++i)
	{
		float3 off = float3(i & 1, (i >> 1) & 1, i >> 2);
		float3 cell = first + off + where.xyz, slot = floor(frac((cell + 0.5) / size) * size);        // as ProbeWrap has it
		float3 share = lerp(1.0 - part, part, off), probe = cell * where.w;
		float2 corner = float2(slot.y * PROBE_ACROSS + slot.x, grid * PROBE_ACROSS + slot.z) + 0.5;     // the middle of its two pictures
		float weight = max(share.x * share.y * share.z, 0.02);
		float faces = dot(normalize(probe - place + normal * (0.3 * where.w)), normal) * 0.5 + 0.5;       // one that lies in the ground itself would turn over beside itself
		weight *= faces * faces + 0.1;
		float3 from = shifted - probe;
		float away = length(from);
		float2 far = PROBE_FAR((corner + ProbeFold(from / max(away, 0.001)) * (0.5 - 1.0 / PROBE_FAR_SIDE)) * all_).xy;
		float spread = abs(far.x * far.x - far.y) + 0.0004, beyond = away - far.x;
		if (beyond > 0.0)
		{
			float seen = spread / (spread + beyond * beyond);
			weight *= max(seen * seen * seen, 0.0002);
		}
		sum += weight * PROBE_LIGHT((corner + lit / PROBE_LIGHT_SIDE) * all_);
		#if defined(PROBE_OPEN)
			over += weight * PROBE_LIGHT(corner * all_).a;           // straight up is the middle of a picture
		#endif
		all += weight;
	}
	#if defined(PROBE_OPEN)
		open = over / max(all, 0.000001);
	#endif
	return sum / max(all, 0.000001);
}

// `view`: from the place to the eye, one long. `beyond`: how much of the answer comes from no probe, for the place is too far away.
float4 ProbesSay(float3 place, float3 normal, float3 view, out float open, out float beyond PROBE_TAKES)
{
	float4 sum = 0.0;
	open = 0.0;
	float left = 1.0;
	int rounds = PROBE_ROUNDS;
	[loop] for (int grid = 0; grid < rounds && left > 0.004; ++grid)
	{
		float4 where = PROBE_GRID(grid);
		float3 shifted = place + (normal * 0.7 + view * 0.3) * (0.22 * where.w);
		float3 at = shifted / where.w - where.xyz, last = float3(PROBE_ACROSS, PROBE_HIGH, PROBE_ACROSS) - 1.0;
		float3 edge = min(at - 1.0, last - 1.0 - at);
		float part = saturate(min(edge.x, min(edge.y, edge.z)) * 0.5) * left;
		[branch] if (part > 0.004)
		{
			float over = 0.0;
			sum += part * ProbesOfGrid(place, shifted, normal, grid, where, over PROBE_GIVES);
			open += part * over;
			left -= part;
		}
	}
	sum.a += left;                      // far away nobody knows of a wall
	open += left;
	beyond = left;
	return sum;
}
