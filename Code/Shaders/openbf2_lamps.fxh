// OpenBF2 engine shaders: the lamps that reach a place. docs/lamps.md
//
// OPENBF2_LAMPS is a number of its own for each text of openbf2_lamps.hlsl, which has the function, and 0 or missing where there is none: with Direct3D 9, and with a mod that has not asked
// for many lamps (openbf2.lamps.many). The passes of the original for its three nearest lamps go on there.

#if !defined(OPENBF2_LAMPS_FXH)
#define OPENBF2_LAMPS_FXH

#if !defined(OPENBF2_LAMPS)
	#define OPENBF2_LAMPS 0
#endif

#if OPENBF2_LAMPS
	float3 bf2_lamps(float3 place, float3 normal, float3 view, float3 paint, float gloss, float power, float whom);
	float3 bf2_lampsRound(float3 place, float3 normal, float3 view, float3 sky, float share, sampler filter);
	float bf2_lampsKeepMap();
#endif

// A function that needs a sampler for bf2_lampsRound, and whoever calls it. Any will do that reads between texels.
#if OPENBF2_LAMPS
	#define LAMPS_FILTER_TAKEN , sampler lampsFilter
	#define LAMPS_FILTER(S) , S
#else
	#define LAMPS_FILTER_TAKEN
	#define LAMPS_FILTER(S)
#endif

// How much of the sky a light map says there is, when it does not say so.
#define LAMPS_NO_MAP -1.0
#define LAMPS_IN_IT_ALREADY 2.0
#if OPENBF2_LAMPS
	#define LAMPS_SHARE lerp(LAMPS_NO_MAP, LAMPS_IN_IT_ALREADY, bf2_lampsKeepMap())     // of ground and roads, whose first pass works it in
	#define LAMPS_KEEP(X) lerp(1.0, (X), bf2_lampsKeepMap())
#else
	#define LAMPS_KEEP(X) (X)
#endif

#define LAMPS_OF_MAPPED 1.0     // a surface whose light map has the lamps of the level already
#define LAMPS_OF_MOVERS 2.0

#endif
