// OpenBF2 engine shaders: what the two kinds of roads share. docs/engine-shaders.md

#if !defined(OPENBF2_ROADS_FXH)
#define OPENBF2_ROADS_FXH

// How bright a texture is here, 1 in the middle. `broad`: from afar, all of it run into one.
float RoadGrain(float3 here, float3 broad)
{
	return dot(here, 1.0) / max(dot(broad, 1.0), 0.05);
}

// What a road looks like: `paint` in the light of the ground under it, `light` as that wrote it, sun in a; `grain`: RoadGrain.
float3 RoadIn(float3 paint, float4 light, float3 sunColor, float3 world, float3 eye, DropPlace place, float3 normal, float3 bent, float grain LAMPS_FILTER_TAKEN)
{
	float3 sun = sunColor * light.a;
	OpenSurface s;
	s.paint = paint;
	s.sky = light.rgb;
	#if OPENBF2_LAMPS
		s.sky = bf2_lampsRound(world, bent, normalize(eye - world), s.sky, LAMPS_IN_IT_ALREADY, lampsFilter);
		s.sky += bf2_lamps(world, bent, 0.0, 1.0, 0.0, 1.0, LAMPS_OF_MAPPED);
	#endif
	s.sun = sun;
	s.position = world;
	s.smooth = normal;
	s.normal = bent;
	s.view = normalize(eye - world);
	s.toSun = TowardsSun();
	s.height = saturate(grain * 0.9 - 0.4);
	s.drinks = 0.6;
	s.counts = 1.0;
	s.open = OpenGround(light.rgb);
	s.onSnow = sun * GROUND_SNOW_SUN;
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
