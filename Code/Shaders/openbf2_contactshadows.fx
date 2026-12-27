// OpenBF2 engine shaders: contact shadows, the soft shade where things touch the ground or a wall. docs/contact-shadows.md
//
// The work of Andreas Lauvhjell for OpenBF2CE (branch wip/maple, ccc0d034c, tools/gfx11/enhanced-shaders/openbf2_gtao.fx, GPL-3.0), after
// Jimenez et al., "Practical Real-Time Strategies for Accurate Indirect Occlusion", 2016: a horizon search along slices of the screen with the
// cosine-weighted analytic integral. Here its strongest setting at half size, and the second pass multiplies the picture instead of writing it
// anew, so that an antialiased picture stays one.
//
// It darkens ambient light only, as far as that can be seen from the picture: what is bright and faces the sun keeps most of its light.

#include "shaders/openbf2_scenedepth.fxh"

#define OBF2_GTAO_SCALE 2.0          // half size: applyPS brings it to full size along the surfaces, so edges stay sharp
#define OBF2_GTAO_SLICES 3
#define OBF2_GTAO_STEPS 5            // 3 x 5 x 2 = 30 depth reads; with 8 no point of the picture differs by more than 6 of 255
#define OBF2_GTAO_RADIUS 1.1         // metres: also the shade under eaves, vehicles and at the foot of walls and trees
#define OBF2_GTAO_FADE_START 35.0
#define OBF2_GTAO_FADE_END 60.0
#define OBF2_GTAO_FALLOFF 0.4        // from this share of the radius a sample counts less and less
#define OBF2_GTAO_STRENGTH ContactStrength.x
#define OBF2_GTAO_FLOOR 0.4          // never darker than this share of the light
#define OBF2_GTAO_IGNORE 0.02        // occlusion below this is taken as noise
#define OBF2_GTAO_LIFT 0.05          // a sample must stand this far above the surface (sine of the angle; full effect at twice the value). So open ground stays exactly as it was
#define OBF2_GTAO_THIN 3.0           // things that lie in front of the surface (along the view) count less: grass blades, a soldier in front of a wall
#define OBF2_GTAO_BELOW 0.5          // see gtaoPS: share of the distance that counts for the ground below a wall
#define OBF2_GTAO_SUPPORT (OBF2_GTAO_SCALE > 1.0 ? float2(2.0, 9.0) : float2(4.0, 12.0))   // of the 16 filter samples: fewer on the same surface = grass, leaves, wires = no effect; from the second number on the full effect
#define OBF2_GTAO_SUNKEEP 0.85       // share of the effect that goes away in direct sun: grass, leaves, open ground
#define OBF2_GTAO_SUNKEEP_SOLID 0.30 // the same at the foot of houses and vehicles, on their walls and in their corners (see applyPS)
#define OBF2_GTAO_SOLID float2(11.0, 15.0)   // of the 16 filter samples on one plane: from the first number on a surface counts as solid, from the second fully
#define OBF2_GTAO_DEEP float2(0.08, 0.25)    // occlusion from which an upright solid surface (wall, vehicle side) counts as a corner
#define OBF2_GTAO_DEEP_GROUND float2(0.45, 0.70)   // the same for flat ground: the ground between grass blades reaches 0.4 and must stay bright in the sun
#define OBF2_GTAO_DEPTH_RANGE 64.0   // metres in the 16 bit depth of the target; must be above OBF2_GTAO_FADE_END
#define OBF2_PI 3.14159265


// The engine finds the parameters of an effect that has no permutation file by their semantics.
float4 GtaoParams : GtaoParams;             // a pixel of the picture, tangent of half the field of view across and up
float4 GtaoDepth : GtaoDepth;               // metres = y / (depth - x); a pixel of the small picture
float4 GtaoSun : GtaoSun;                   // the way to the sun as the camera sees it
float4 GtaoUp : GtaoUp;                     // the same of the world's up
float4 ContactStrength : ContactStrength;   // how dark, 0 to 1

texture SceneDepth : SceneDepth;
texture ScenePicture : ScenePicture;
texture Occlusion : Occlusion;
#define POINT_SAMPLER(NAME, TEXTURE) \
	sampler NAME = sampler_state \
	{ \
		Texture = (TEXTURE); \
		MinFilter = POINT; \
		MagFilter = POINT; \
		MipFilter = NONE; \
		AddressU = CLAMP; \
		AddressV = CLAMP; \
	};
POINT_SAMPLER(DepthSampler, SceneDepth)
POINT_SAMPLER(SceneSampler, ScenePicture)
POINT_SAMPLER(OcclusionSampler, Occlusion)
sampler OcclusionMean = sampler_state
{
	Texture = (Occlusion);
	MinFilter = LINEAR;
	MagFilter = LINEAR;
	MipFilter = NONE;
	AddressU = CLAMP;
	AddressV = CLAMP;
};

struct VS_OUT { float4 Pos : POSITION; float2 Tex : TEXCOORD0; };
float4 TargetPixel : TargetPixel;           // of the picture that is drawn to

VS_OUT WholeScreen(float3 corner : POSITION)
{
	VS_OUT o;
	float2 place = corner.xy * WHOLE_SCREEN;
	o.Pos = float4(place, 0.0, 1.0);
	o.Tex = place * float2(0.5, -0.5) + 0.5 + 0.5 * TargetPixel.xy;
	return o;
}

float rawDepth(float2 uv) { return ProjectedDepth(tex2Dlod(DepthSampler, float4(uv, 0, 0)).r, GtaoDepth.xy); }
// raw 1 (nothing drawn) gives the far plane. The sky dome WRITES depth, with another projection (z - near, far 2500), but it must lie behind the farthest terrain or
// it would cover it: read with this formula it is always hundreds of metres away.
float linearZ(float raw) { return GtaoDepth.y / (raw - GtaoDepth.x); }
float3 viewPos(float2 uv, float z) { return float3(float2(uv.x * 2.0 - 1.0, 1.0 - uv.y * 2.0) * GtaoParams.zw * z, z); }

// The plane of the surface at a pixel. The raw depth of a plane is linear on the screen, so its slope per pixel is exact also on ground that is seen at a flat
// angle. On each axis the side with the smaller step is used: the other one may lie across an edge. The normal faces the camera (view space looks along +z).
void surfacePlane(float2 uv, float raw, float3 p, out float2 slope, out float3 normal)
{
	float2 px = GtaoParams.xy;
	float l = raw - rawDepth(uv - float2(px.x, 0)), r = rawDepth(uv + float2(px.x, 0)) - raw;
	float u = raw - rawDepth(uv - float2(0, px.y)), d = rawDepth(uv + float2(0, px.y)) - raw;
	slope = float2(abs(l) < abs(r) ? l : r, abs(u) < abs(d) ? u : d);
	float3 dx = viewPos(uv + float2(px.x, 0), linearZ(min(raw + slope.x, 1.0))) - p;
	float3 dy = viewPos(uv + float2(0, px.y), linearZ(min(raw + slope.y, 1.0))) - p;       // points down on the screen
	normal = normalize(cross(dx, dy));                                                       // (1,0,0) x (0,-1,0) = (0,0,-1)
}

float2 packDepth(float z)
{
	float v = saturate(z / OBF2_GTAO_DEPTH_RANGE) * 255.0;
	return float2(floor(v) / 255.0, frac(v));
}
float unpackDepth(float2 v) { return (v.x + v.y / 255.0) * OBF2_GTAO_DEPTH_RANGE; }

float4 OcclusionPixel(VS_OUT i) : COLOR0
{
	float2 own = floor(i.Tex / GtaoDepth.zw);                     // the pixel of this target. Counted in ITS size: i.Tex * full size can lie exactly between two pixels
	float2 pixel = own * OBF2_GTAO_SCALE;                         // full-size pixel (at half size: every second one). applyPS counts in the same way
	float2 uv = (pixel + 0.5) * GtaoParams.xy;
	float raw = rawDepth(uv);
	float z = linearZ(raw);
	if (z >= OBF2_GTAO_FADE_END) return float4(1, 1, 1, 1);        // far away and sky
	float3 p = viewPos(uv, z);
	float2 slope;
	float3 nrm;
	surfacePlane(uv, raw, p, slope, nrm);
	float3 v = normalize(-p);
	// the world radius in uv units; limited, so that near things do not search the whole screen
	float2 radiusUv = min(OBF2_GTAO_RADIUS / z / GtaoParams.zw * 0.5, float2(0.25, 0.25));
	// pattern of 4 x 4 pixels: 16 slice angles and 4 step offsets. The 4 x 4 filter of the second draw sees each of them once.
	float2 cell = fmod(own, 4.0);
	float turn = (fmod(cell.x + cell.y, 4.0) * 4.0 + cell.x + 0.5) / 16.0;
	float shift = (fmod(cell.y - cell.x + 4.0, 4.0) + 0.5) / 4.0;
	float visibility = 0.0;
	float upright = saturate(2.0 - 2.5 * abs(dot(nrm, GtaoUp.xyz)));      // 1 = wall, vehicle side; 0 = ground
	// A soldier must not get darker than before: on something narrower than about two metres with free space on both sides (soldier, pole, trunk), or with free
	// space 0.7 metres higher up (lying soldier), this rule is off.
	if (upright > 0.0)
	{
		float metre = 0.5 / (z * GtaoParams.z);
		float2 one = float2(metre * 0.6, 0.0), two = float2(metre * 1.2, 0.0);
		float free1 = min(linearZ(rawDepth(uv - one)), linearZ(rawDepth(uv + one))), free2 = min(linearZ(rawDepth(uv - two)), linearZ(rawDepth(uv + two)));
		float above = linearZ(rawDepth(uv - float2(0.0, 0.35 / (z * GtaoParams.w))));
		upright *= saturate(1.5 - (max(max(free1, free2), above) - z) * 2.0);
	}
	float open = 0.0;                                              // the same sum with nothing in the way: 1 in the mean, but not exactly 1 at the side of the screen
	for (int s = 0; s < OBF2_GTAO_SLICES; ++s)
	{
		float phi = (float(s) + turn) * (OBF2_PI / OBF2_GTAO_SLICES);
		float2 dir = float2(cos(phi), sin(phi));
		float3 dirV = float3(dir.x, -dir.y, 0.0);                   // the slice direction in view space (uv y points down)
		float3 orthoDir = dirV - v * dot(dirV, v);
		float3 axis = normalize(cross(dirV, v));
		float3 projN = nrm - axis * dot(nrm, axis);
		float projLen = max(length(projN), 1e-4);
		float cosN = clamp(dot(projN, v) / projLen, -1.0, 1.0);
		float n = (dot(orthoDir, projN) < 0.0 ? -1.0 : 1.0) * acos(cosN);
		float2 horizon = float2(-1.0, -1.0);                        // cosine of the horizon angle on each side, -1 = nothing in the way
		for (int k = 0; k < OBF2_GTAO_STEPS; ++k)
		{
			float t = (float(k) + shift) / OBF2_GTAO_STEPS;
			float2 offset = dir * radiusUv * (t * t) / GtaoParams.xy + dir;       // in pixels: dense near the pixel, and never the pixel itself
			offset = floor(offset + 0.5) * GtaoParams.xy;           // whole pixels, so that the depth that is read belongs to the place that is used
			float2 uvA = uv - offset, uvB = uv + offset;
			float3 a = viewPos(uvA, linearZ(rawDepth(uvA))) - p;
			float3 b = viewPos(uvB, linearZ(rawDepth(uvB))) - p;
			float2 dist = max(float2(length(a), length(b)), 1e-4);
			float2 along = float2(dot(a, v), dot(b, v));
			// The ground before a wall lies towards the camera too, but it is no thin thing. Seen at a flat angle one metre of it is only a few pixels, so the search hardly
			// finds it near the wall. For what lies BELOW a point of an upright surface the height above it counts, not the way to it: the foot of a wall gets its shade
			// also from far away. Half of the distance keeps things out that stand more than two metres before the wall.
			float2 height = -float2(dot(a, GtaoUp.xyz), dot(b, GtaoUp.xyz));
			float2 below = saturate(height / dist * 5.0) * upright;
			float2 reach = lerp(sqrt(dist * dist + along * along * OBF2_GTAO_THIN), max(height, dist * OBF2_GTAO_BELOW), below);
			float2 fall = saturate((OBF2_GTAO_RADIUS - reach) / (OBF2_GTAO_RADIUS * (1.0 - OBF2_GTAO_FALLOFF)));
			float2 lift = float2(dot(a, nrm), dot(b, nrm)) / dist;  // 0 on the plane of this pixel
			fall *= saturate((lift - OBF2_GTAO_LIFT) / OBF2_GTAO_LIFT);
			horizon = max(horizon, lerp(float2(-1.0, -1.0), along / dist, fall));
		}
		// horizons to the half sphere round the normal, then the arc on both sides
		float h1 = n + max(-acos(clamp(horizon.x, -1.0, 1.0)) - n, -OBF2_PI * 0.5);
		float h2 = n + min( acos(clamp(horizon.y, -1.0, 1.0)) - n,  OBF2_PI * 0.5);
		float arc1 = 0.25 * (-cos(2.0 * h1 - n) + cosN + 2.0 * h1 * sin(n));
		float arc2 = 0.25 * (-cos(2.0 * h2 - n) + cosN + 2.0 * h2 * sin(n));
		visibility += projLen * (arc1 + arc2);
		open += projLen * (cosN + n * sin(n));
	}
	return float4(saturate(visibility / open), packDepth(z), 1.0);    // open is above 0: cos n + n sin n is 1 or more
}

float4 ApplyPixel(VS_OUT i) : COLOR0
{
	float2 pixel = floor(i.Tex / GtaoParams.xy);
	float2 uv = (pixel + 0.5) * GtaoParams.xy;
	float4 scene = tex2Dlod(SceneSampler, float4(uv, 0, 0));
	float raw = rawDepth(uv);
	float z = linearZ(raw);
	// Nothing is mixed into the picture where nothing changes: in an antialiased one each point of it is eight.
	clip(OBF2_GTAO_FADE_END - z);
	if (z >= OBF2_GTAO_FADE_END) return 1.0;
	float2 centre = floor(pixel / OBF2_GTAO_SCALE);
	// Four looks at the mean of four points each: where all sixteen of them are open there is nothing to find out.
	float2 corner = (centre + 0.5) * GtaoDepth.zw, wide = GtaoDepth.zw;
	float open4 = min(min(tex2Dlod(OcclusionMean, float4(corner + wide * float2(-1.5, -1.5), 0, 0)).r, tex2Dlod(OcclusionMean, float4(corner + wide * float2(0.5, -1.5), 0, 0)).r),
	                  min(tex2Dlod(OcclusionMean, float4(corner + wide * float2(-1.5, 0.5), 0, 0)).r, tex2Dlod(OcclusionMean, float4(corner + wide * float2(0.5, 0.5), 0, 0)).r));
	if (open4 > 1.0 - 0.5 * OBF2_GTAO_IGNORE) { clip(-1.0); return 1.0; }
	float2 slope;
	float3 nrm;
	surfacePlane(uv, raw, viewPos(uv, z), slope, nrm);
	float tolerance = 0.03 + 0.01 * z;                              // metres off the plane of this pixel
	float2 sum = float2(1e-4, 1e-4);                                // no neighbour on the same surface: no darkening
	// Every cell of the 4 x 4 pattern counts once, and the middle of the window is this pixel. At half size a pixel lies either on a pixel of the target (then 5 samples,
	// the outer two count half) or between two (4 samples). With 4 for both the window jumped from pixel to pixel: fine stripes on slopes and grass blades.
	float2 between = OBF2_GTAO_SCALE > 1.0 ? pixel - centre * OBF2_GTAO_SCALE : float2(0.0, 0.0);
	for (int y = -2; y <= 2; ++y)
	{
		for (int x = -2; x <= 2; ++x)
		{
			float2 place = abs(float2(x, y)), low = float2(x, y);
			float2 share = between > 0.5 ? (low > -1.5 ? 1.0 : 0.0) : (place > 1.5 ? 0.5 : 1.0);
			if (share.x * share.y == 0.0) continue;
			float2 at = centre + float2(x, y);
			float3 o = tex2Dlod(OcclusionSampler, float4((at + 0.5) * GtaoDepth.zw, 0, 0)).rgb;
			float expected = linearZ(min(raw + dot(slope, at * OBF2_GTAO_SCALE - pixel), 1.0));
			float weight = saturate(1.0 - abs(unpackDepth(o.gb) - expected) / tolerance) * share.x * share.y;
			sum += float2(o.r, 1.0) * weight;
		}
	}
	float occlusion = saturate((1.0 - sum.x / sum.y - OBF2_GTAO_IGNORE) / (1.0 - OBF2_GTAO_IGNORE));
	float2 support = OBF2_GTAO_SUPPORT;
	occlusion *= saturate((sum.y - support.x) / (support.y - support.x));
	// What is bright in the picture stands in the sun, also when its shape does not face the sun: grass is made of upright cards, it would get dark roots like logs.
	float light = dot(scene.rgb, float3(0.299, 0.587, 0.114));
	float sunlit = smoothstep(0.18, 0.5, light) * max(smoothstep(0.0, 0.3, dot(nrm, GtaoSun.xyz)), smoothstep(0.3, 0.5, light));
	float clear = AirClarity(z);                                    // 1 = no fog. The fog itself is not darkened.
	float fade = saturate((OBF2_GTAO_FADE_END - z) / (OBF2_GTAO_FADE_END - OBF2_GTAO_FADE_START));
	// What kind of surface: there is no list of materials here, but the shape tells it. Walls, vehicles and bare ground are planes, so (almost) all filter samples lie on one plane; grass and
	// leaves never do. And only a wall or a vehicle hides a large part of the sky from the ground beside it. Such corners keep most of their shade in the sun, all the rest loses it.
	float2 deep = lerp(OBF2_GTAO_DEEP_GROUND, OBF2_GTAO_DEEP, saturate(2.0 - 2.5 * abs(dot(nrm, GtaoUp.xyz))));
	float solid = smoothstep(OBF2_GTAO_SOLID.x, OBF2_GTAO_SOLID.y, sum.y) * smoothstep(deep.x, deep.y, occlusion);
	float strength = OBF2_GTAO_STRENGTH * (1.0 - lerp(OBF2_GTAO_SUNKEEP, OBF2_GTAO_SUNKEEP_SOLID, solid) * sunlit) * clear * fade;
	float left = max(1.0 - occlusion * strength, OBF2_GTAO_FLOOR);
	clip(0.998 - left);
	return float4(left, left, left, 1.0);
}

#define SCREEN_STATES \
	ZEnable = FALSE; \
	ZWriteEnable = FALSE; \
	AlphaTestEnable = FALSE; \
	StencilEnable = FALSE; \
	FogEnable = FALSE; \
	ScissorTestEnable = FALSE; \
	CullMode = NONE;

technique ContactOcclusion
{
	pass Search
	{
		SCREEN_STATES
		AlphaBlendEnable = FALSE;
		VertexShader = compile vs_3_0 WholeScreen();
		PixelShader = compile ps_3_0 OcclusionPixel();
	}
}

technique ContactApply
{
	pass Apply
	{
		SCREEN_STATES
		AlphaBlendEnable = TRUE;
		SrcBlend = DESTCOLOR;
		DestBlend = ZERO;
		VertexShader = compile vs_3_0 WholeScreen();
		PixelShader = compile ps_3_0 ApplyPixel();
	}
}
