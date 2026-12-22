// OpenBF2 engine shaders: what the two kinds of roads share. docs/engine-shaders.md

#if !defined(OPENBF2_ROADS_FXH)
#define OPENBF2_ROADS_FXH

// What a road looks like: `paint` in the light of the ground under it, `light` as that wrote it, sun in a.
float3 RoadIn(float3 paint, float4 light, float3 sunColor, float3 world, float3 eye, DropPlace place, float3 normal, float3 bent)
{
	float3 sun = sunColor * light.a;
	OpenSurface s;
	s.paint = paint;
	s.sky = light.rgb;
	s.sun = sun;
	s.position = world;
	s.smooth = normal;
	s.normal = bent;
	s.view = normalize(eye - world);
	s.toSun = TowardsSun();
	s.height = saturate(dot(paint, 0.6));
	s.drinks = 0.6;
	s.counts = 1.0;
	s.place = place;
	float covered;
	return WeatheredOpen(s, true, covered);
}

// A road lies flat on the ground: its normal is that of the triangle.
float3 RoadNormal(float3 position)
{
	float3 normal = normalize(cross(ddx(position), ddy(position)));
	return normal.y < 0.0 ? -normal : normal;
}

#endif
