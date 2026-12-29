// OpenBF2 engine shaders: the depth of the finished scene. docs/contact-shadows.md, docs/sun-rays.md

#if !defined(OPENBF2_SCENEDEPTH_FXH)
#define OPENBF2_SCENEDEPTH_FXH

#include "shaders/openbf2_common.fxh"

// A quad from edge to edge misses some samples of the first row and column of an antialiased picture: the passes draw it a little larger.
#define WHOLE_SCREEN 1.02

// A value of the depth buffer as the projection makes it: metres = projection.y / (value - projection.x). The value of a plane is then
// linear on the screen. A mod with a logarithmic depth (openbf2_common.fxh, SurfaceDepth) has its own converted, a reversed one is
// turned back: `projection` is always that of Direct3D 9.
float ProjectedDepth(float value, float2 projection)
{
	#if OPENBF2_DEPTH == 2
		return 1.0 - value;
	#elif OPENBF2_DEPTH == 1
		return projection.x + projection.y / max(exp2(value * log2(10001.0)) - 1.0, 0.01);
	#else
		return value;
	#endif
}

#endif
