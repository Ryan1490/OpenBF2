// OpenBF2 engine shaders: a line through the level, for programs of the graphics card. docs/lamps.md
//
// The faces lie in a tree of boxes whose nodes come one after the other: inside of a box is the next node, and each says where to go on when the line misses it
// (Geom/Lamps/FaceTree.h). It stands before the program that uses it, which has its own buffer at u0.

struct TreeNode
{
	float3 low;
	uint faces;
	float3 high;
	uint next;
};
struct TreeFace
{
	float3 corner;
	uint colour;
	float3 a;
	float b0;
	float3 b;
	float b1;
};
RWStructuredBuffer<TreeNode> Nodes : register(u1);
RWStructuredBuffer<TreeFace> Faces : register(u2);

static uint Passes = 0;              // 1: the ground and the water are not there. They have fewer corners in the tree than in the picture. 2: only the water is not

// A way out of its place in a square, that of an octahedron laid flat: bf2_lampFold of openbf2_lamps.hlsl is the way there.
float3 Unfolded(float2 at)
{
	// beyond an edge the square goes on with itself, turned round
	if (at.x < 0.0 || at.x > 1.0)
		at = float2(at.x < 0.0 ? -at.x : 2.0 - at.x, 1.0 - at.y);
	if (at.y < 0.0 || at.y > 1.0)
		at = float2(1.0 - at.x, at.y < 0.0 ? -at.y : 2.0 - at.y);
	float2 flat = at * 2.0 - 1.0;
	float3 way = float3(flat.x, 1.0 - abs(flat.x) - abs(flat.y), flat.y);
	if (way.y < 0.0)
		way.xz = (1.0 - abs(way.zx)) * (way.xz >= 0.0 ? 1.0 : -1.0);
	return normalize(way);
}

// The first face that the line meets, metres, or `most`. The tree is the nodes from `begins` until `nodes`. `any`: one is enough, whichever.
float Meets(float3 from, float3 way, float least, float most, uint begins, uint nodes, bool any, out uint face)
{
	float3 over = 1.0 / (abs(way) > 1e-7 ? way : (way < 0.0 ? -1e-7 : 1e-7));
	uint at = begins, steps = 0;
	face = 0xffffffff;
	[loop] while (at < nodes && ++steps < 6000)         // and never back: a line without an end loses the card
	{
		TreeNode node = Nodes[at];
		node.next = max(node.next, at + 1);
		float3 one = (node.low - from) * over, two = (node.high - from) * over;
		float3 first = min(one, two), last = max(one, two);
		if (max(max(first.x, first.y), max(first.z, least)) > min(min(last.x, last.y), min(last.z, most)))
		{
			at = node.next;
			continue;
		}
		if (node.faces == 0)
		{
			++at;
			continue;
		}
		uint end = (node.faces >> 4) + (node.faces & 15);
		[loop] for (uint i = node.faces >> 4; i < end; ++i)
		{
			TreeFace f = Faces[i];
			if (((f.colour >> 24) & Passes) != 0)
				continue;
			float3 p = cross(way, f.b);
			float det = dot(f.a, p);
			float3 t = from - f.corner;
			float3 q = cross(t, f.a);
			float scale = abs(det) > 1e-9 ? 1.0 / det : 0.0;
			float u = dot(t, p) * scale, v = dot(way, q) * scale, away = dot(f.b, q) * scale;
			if (scale != 0.0 && u >= 0.0 && v >= 0.0 && u + v <= 1.0 && away > least && away < most)
			{
				most = away;
				face = i;
			}
		}
		if (any && face != 0xffffffff)
			break;
		at = node.next;
	}
	return most;
}
