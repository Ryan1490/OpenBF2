// OpenBF2 engine shaders: the shapes of the clouds, for the pictures of the sky (openbf2_clouds.fx) and for whoever flies into them
// (openbf2_air.fx). Geom/Weather/CloudField.cpp works out the same for the processor. docs/weather.md

#if !defined(OPENBF2_CLOUDFIELD_FXH)
#define OPENBF2_CLOUDFIELD_FXH

float4 CloudLayer : CloudLayer;                 // the height of its base, its thickness, 1 / that, the share of light lost per metre
float4 CloudDrift : CloudDrift;                 // xyz: metres the clouds have gone; w: 1 / half the width of the map

#define CLOUD_MAP(NAME, KIND, SOURCE, ADDRESS) \
	texture SOURCE : SOURCE; \
	KIND NAME = sampler_state \
	{ \
		Texture = (SOURCE); \
		MinFilter = LINEAR; \
		MagFilter = LINEAR; \
		MipFilter = LINEAR; \
		AddressU = ADDRESS; \
		AddressV = ADDRESS; \
		AddressW = ADDRESS; \
	};

CLOUD_MAP(ShapeSampler, sampler3D, CloudShape, WRAP)    // every value equally often
CLOUD_MAP(DetailSampler, sampler3D, CloudDetail, WRAP)

#define SHAPE_ACROSS 5200.0     // metres that the volume of the shapes covers
#define SHAPE_HIGH 2600.0
#define DETAIL_SIZE 640.0

float ShapeAt(float3 at, float coarse)
{
	return tex3Dlod(ShapeSampler, float4(at / float3(SHAPE_ACROSS, SHAPE_HIGH, SHAPE_ACROSS), coarse)).r;
}

// How the sky is shared out between large fields of clouds and gaps, 0 to 1.
float FieldAt(float2 place)
{
	return ShapeAt(float3(place.x * 0.21 + 700.0, 900.0, place.y * 0.21 + 2100.0), 0.0);
}

// 0 to 1. `high`: within the layer, 0 to 1.
// `margin`: above 0 in a cloud; below it, the farther from one the less.
float Density(float3 place, float high, float field, float4 levels, float coarse, uniform bool fine, out float margin)
{
	float shape = ShapeAt(place + CloudDrift.xyz, coarse);
	// Heaps have a flat base and grow narrow upwards. A closed cover is even, a storm reaches the top everywhere.
	float cover = levels.r;
	float closed = saturate(max(cover * 3.0 - 1.7, levels.g));
	float narrow = high / lerp(0.45 + 0.35 * field, 1.0, levels.g);
	float least = 1.02 - cover * (0.55 + 0.45 * field) - 0.55 * closed + narrow * narrow * lerp(0.5, 0.3, closed);
	// The base of a closed cover hangs lower where it is thick.
	float under = high - closed * 0.16 * (1.0 - shape);
	margin = shape - least;
	float dense = saturate(margin * lerp(3.4, 2.4, closed)) * lerp(1.0, 0.12 + 0.88 * shape * shape, closed)
	            * saturate(under * 14.0) * saturate((1.0 - narrow) * 5.0);
	if (fine)
	{
		float worn = tex3Dlod(DetailSampler, float4((place + CloudDrift.xyz * 1.3) / DETAIL_SIZE, coarse)).r;
		dense = saturate(dense - worn * lerp(0.45, 0.18, closed) * (1.0 - dense));
	}
	return dense;
}

float Density(float3 place, float high, float field, float4 levels, float coarse, uniform bool fine)
{
	float margin;
	return Density(place, high, field, levels, coarse, fine, margin);
}

#endif
