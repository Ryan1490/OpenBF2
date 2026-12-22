// OpenBF2 engine shaders: the clouds of the weather, in volume. docs/weather.md
//
// A picture of half the sky is worked out a piece at a time and looked up as the sky is drawn: red, the light of the sun in the
// clouds; green, that of the sky; blue, how open they are to a flash inside; alpha, how much one sees through them. The same
// clouds, seen along the sun, give the shade that openbf2_weather.fxh reads.

#include "shaders/openbf2_common.fxh"

float4 CloudEye : CloudEye;                     // the camera when the picture was begun; w: 1 / twice the radius of the earth
float4 CloudLayer : CloudLayer;                 // the height of its base, its thickness, 1 / that, the share of light lost per metre
float4 CloudDrift : CloudDrift;                 // xyz: metres the clouds have gone; w: 1 / half the width of the map
float4 CloudFrom : CloudFrom;                   // xy: where a change of the weather comes in; z: another number for each picture
float4 CloudSun : CloudSun;                     // the way to the sun; w: how much of it a shade keeps
float4 CloudPart : CloudPart;                   // of the target that is drawn now, in its clip space: scale, offset
float4 CloudShadeArea : CloudShadeArea;         // the middle of the ground that the shade covers, half its width; the height of the ground
float4 CloudTexel : CloudTexel;                 // 1 / the sides of the target; the seconds of the weather

float4 WeatherRays[3] : WeatherRays;            // the camera's right and up at the edge of the picture, and forward
float4 CloudShift[2] : CloudShift;              // of the older and the newer picture: from its eye to this one, less the way of the clouds;
                                                // w: how far above the eye they are; how much the newer one counts
float4 CloudSunLight : CloudSunLight;           // the colour of the clouds in the sun; w: the side of a picture in texels
float4 CloudSkyLight : CloudSkyLight;           // and under the sky
float4 CloudHaze : CloudHaze;                   // of the air at the horizon; w: how much of it is the weather's
float4 CloudHazeUp : CloudHazeUp;               // x: how much air there is straight above; yzw: what colours it on the side of the sun
float4 CloudFlash[2] : CloudFlash;              // the two brightest: x and z from the eye; 1 / their size squared; how bright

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
CLOUD_MAP(FrontSampler, sampler, CloudFront, CLAMP)   // cloud, storm, rain or snow, how far the change has come: from horizon to horizon
CLOUD_MAP(OlderSampler, sampler, CloudOlder, CLAMP)
CLOUD_MAP(NewerSampler, sampler, CloudNewer, CLAMP)

// ---- the clouds; Geom/Weather/CloudField.cpp works out the same for the processor ----------------------------

#define SHAPE_ACROSS 5200.0     // metres that the volume of the shapes covers
#define SHAPE_HIGH 2600.0
#define DETAIL_SIZE 640.0
#define FRONT_FAR 3.0           // Weather::changeAt

float4 LevelsOver(float2 place)
{
	float along = dot(place, CloudFrom.xy) * CloudDrift.w;
	return tex2Dlod(FrontSampler, float4(along / (abs(along) + FRONT_FAR) * 0.5 + 0.5, 0.5, 0.0, 0.0));
}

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
float Density(float3 place, float high, float field, float4 levels, float coarse, uniform bool fine)
{
	float shape = ShapeAt(place + CloudDrift.xyz, coarse);
	// Heaps have a flat base and grow narrow upwards. A closed cover is even, a storm reaches the top everywhere.
	float cover = levels.r;
	float closed = saturate(max(cover * 3.0 - 1.7, levels.g));
	float narrow = high / lerp(0.45 + 0.35 * field, 1.0, levels.g);
	float least = 1.02 - cover * (0.55 + 0.45 * field) - 0.55 * closed + narrow * narrow * lerp(0.5, 0.3, closed);
	// The base of a closed cover hangs lower where it is thick.
	float under = high - closed * 0.16 * (1.0 - shape);
	float dense = saturate((shape - least) * lerp(3.4, 2.4, closed)) * lerp(1.0, 0.12 + 0.88 * shape * shape, closed)
	            * saturate(under * 14.0) * saturate((1.0 - narrow) * 5.0);
	if (fine)
	{
		float worn = tex3Dlod(DetailSampler, float4((place + CloudDrift.xyz * 1.3) / DETAIL_SIZE, coarse)).r;
		dense = saturate(dense - worn * lerp(0.45, 0.18, closed) * (1.0 - dense));
	}
	return dense;
}

struct Corner
{
	float4 clip : POSITION;
	float2 at : TEXCOORD0;
};

Corner PartVertex(float3 corner : POSITION)
{
	Corner output;
	output.clip = float4(corner.xy * CloudPart.xy + CloudPart.zw, 0.0, 1.0);
	output.at = float2(output.clip.x, -output.clip.y) * 0.5 + 0.5 + 0.5 * CloudTexel.xy;
	return output;
}

// A part of a larger picture that is all of what is drawn.
Corner PieceVertex(float3 corner : POSITION)
{
	Corner output;
	output.clip = float4(corner.xy * CloudPart.xy + CloudPart.zw, 0.0, 1.0);
	output.at = float2(corner.x, -corner.y) * 0.5 + 0.5 + 0.5 * CloudTexel.xy;
	return output;
}

// Half of a sphere on a square, the horizon along its edge.
float3 WayOf(float2 at)
{
	at = at * 2.0 - 1.0;
	float2 across = float2(at.x + at.y, at.x - at.y) * 0.5;
	return normalize(float3(across.x, 1.0 - abs(across.x) - abs(across.y), across.y));
}

float2 PlaceOf(float3 way)
{
	float2 across = way.xz / (abs(way.x) + abs(way.y) + abs(way.z));
	return float2(across.x + across.y, across.x - across.y) * 0.5 + 0.5;
}

float Phase(float cosine, float bend)
{
	return (1.0 - bend * bend) / pow(1.0 + bend * bend - 2.0 * bend * cosine, 1.5);
}

float Grain(float2 pixel)
{
	return frac(52.9829189 * frac(dot(pixel, float2(0.06711056, 0.00583715))));
}

float4 Clouds(Corner input, uniform int steps)
{
	float3 way = WayOf(input.at);
	way.y = max(way.y, 0.004);
	way = normalize(way);
	// Where the ray enters the layer and leaves it: the earth is round.
	float2 above = max(CloudLayer.x - CloudEye.y + float2(0.0, CloudLayer.y), float2(1.0, 2.0));
	float2 far = (sqrt(way.y * way.y + 4.0 * CloudEye.w * above) - way.y) / (2.0 * CloudEye.w);
	float longest = min(far.y - far.x, CloudLayer.y * 5.0);
	float stride = longest / steps;             // twice that through empty air, and half of it inside
	float at = far.x + stride * Grain(floor(input.at / CloudTexel.xy) + CloudFrom.z * 17.0);

	float facing = dot(way, CloudSun.xyz);
	float glow = 0.6 * Phase(facing, 0.5) + 0.4 * Phase(facing, -0.1);
	float2 middle = CloudEye.xz + way.xz * (far.x + 0.3 * longest);
	float4 levels = LevelsOver(middle);
	float coarse = clamp(log2(stride / 90.0), 0.0, 4.0);
	float clear = 1.0, empty = 1.0;
	float3 light = 0.0;
	for (int i = 0; i < steps; i++)
	{
		if (clear > 0.02 && at < far.x + longest)
		{
			float3 place = CloudEye.xyz + way * at;
			float high = (place.y + at * at * CloudEye.w - CloudLayer.x) * CloudLayer.z;
			float field = FieldAt(place.xz + CloudDrift.xz);
			float dense = Density(place, high, field, levels, coarse, true);
			float step = stride * 0.5;
			if (dense <= 0.004)
			{
				step = stride * 2.0;
				empty = 1.0;
			}
			else if (empty > 0.5)
			{
				// Into a cloud: back to where it was not there yet, and on in small steps.
				step = -stride * 1.5;
				empty = 0.0;
			}
			else
			{
				// Towards the sun, in steps that grow, and straight up.
				float toSun = 0.0, reach = 45.0;
				for (int k = 0; k < 4; k++)
				{
					toSun += Density(place + CloudSun.xyz * reach, high + CloudSun.y * reach * CloudLayer.z, field, levels, 1.0 + k * 0.5, false)
					       * reach;
					reach *= 2.1;
				}
				float up = Density(place + float3(0.0, 160.0, 0.0), high + 160.0 * CloudLayer.z, field, levels, 1.0, false) * 200.0
				         + Density(place + float3(0.0, 480.0, 0.0), high + 480.0 * CloudLayer.z, field, levels, 2.0, false) * 420.0;
				toSun *= CloudLayer.w;
				up *= CloudLayer.w;
				float part = 1.0 - exp(-dense * CloudLayer.w * step);
				float3 here;
				here.r = (exp(-toSun) * 0.7 + exp(-toSun * 0.22) * 0.3) * glow;
				here.g = 0.22 + 0.78 * exp(-up * 0.2) + 0.2 * high * (1.0 - levels.g);
				here.b = exp(-dense * 3.5) * 1.6;
				light += clear * part * here;
				clear *= 1.0 - part;
			}
			at += step;
		}
	}
	// Where it rains no blue is left: another sheet lies above.
	float veil = smoothstep(0.7, 0.95, levels.r);
	light = light * float3(1.0 - 0.85 * veil, 1.0, 1.0) + float3(0.0, 0.62, 0.3) * (clear * veil);
	clear *= 1.0 - veil;
	// What falls out of them, in shafts, is nearer than they are.
	float2 under = CloudEye.xz + way.xz * far.x * 0.6;
	float shaft = ShapeAt(float3(under.x + CloudDrift.x, 1500.0, under.y + CloudDrift.z) * float3(0.6, 1.0, 0.6), 0.0);
	float open = exp(-LevelsOver(under).b * far.x * 0.0002 * (0.2 + 1.6 * shaft * shaft));
	light = light * open + float3(0.0, 0.5, 0.15) * (1.0 - open);
	return float4(light, clear * open);
}

float4 CloudsFew(Corner input) : COLOR0 { return Clouds(input, 32); }
float4 CloudsMany(Corner input) : COLOR0 { return Clouds(input, 64); }

// What of the sun comes through to each place on the ground. Green: how far the change of the weather has come there.
float4 ShadePixel(Corner input) : COLOR0
{
	float2 ground = CloudShadeArea.xy + (input.at * 2.0 - 1.0) * CloudShadeArea.z;
	float3 sun = float3(CloudSun.x, max(CloudSun.y, 0.2), CloudSun.z);
	float3 low = float3(ground.x, CloudShadeArea.w, ground.y) + sun * ((CloudLayer.x - CloudShadeArea.w) / sun.y);
	float3 through = sun * (CloudLayer.y / sun.y);
	float4 levels = LevelsOver(low.xz + 0.3 * through.xz);
	float field = FieldAt(low.xz + 0.3 * through.xz + CloudDrift.xz);
	float all = 0.0;
	for (int i = 0; i < 8; i++)
	{
		float high = (i + 0.5) / 8.0;
		all += Density(low + through * high, high, field, levels, 1.0, false);
	}
	float left = exp(-all * 0.125 * CloudLayer.y / sun.y * CloudLayer.w * 0.45);
	return float4(lerp(CloudSun.w, 1.0, left), 0.0, 0.0, 1.0);
}

// ---- the sky ------------------------------------------------------------------------------------------------

struct SkyVertex
{
	float4 clip : POSITION;
	float3 way : TEXCOORD0;
	float2 pixel : TEXCOORD1;
};

SkyVertex SkyCorner(float3 corner : POSITION)
{
	SkyVertex output;
	corner.xy *= 1.02;                          // the outermost pixels too, which lie half outside
	output.clip = float4(corner.xy, 0.0, 1.0);
	output.way = WeatherRays[0].xyz * corner.x + WeatherRays[1].xyz * corner.y + WeatherRays[2].xyz;
	output.pixel = corner.xy * 0.5 / CloudTexel.xy;
	return output;
}

// A picture is a few pixels coarser than the screen: read with a curve through sixteen texels, by four taps of the card.
float4 Curved(sampler map, float2 at)
{
	float2 texels = at * CloudSunLight.w - 0.5;
	float2 cell = floor(texels), f = texels - cell;
	float2 far = f * f * f / 6.0;
	float2 near = (1.0 - f) * (1.0 - f) * (1.0 - f) / 6.0;
	float2 right = (1.0 + 3.0 * f + 3.0 * f * f - 3.0 * f * f * f) / 6.0 + far;
	float2 left = 1.0 - right;
	float4 place = float4(cell - 0.5 + (left - near) / left, cell + 1.5 + far / right) / CloudSunLight.w;
	return (tex2Dlod(map, float4(place.xy, 0.0, 0.0)) * left.x + tex2Dlod(map, float4(place.zy, 0.0, 0.0)) * right.x) * left.y
	     + (tex2Dlod(map, float4(place.xw, 0.0, 0.0)) * left.x + tex2Dlod(map, float4(place.zw, 0.0, 0.0)) * right.x) * right.y;
}

// For the cards that are to be spared: a sheet of clouds instead of a volume, worked out where it is seen.
float4 Sheet(float2 place)
{
	float4 levels = LevelsOver(place);
	float field = FieldAt(place + CloudDrift.xz);
	float2 at = place + CloudDrift.xz;
	float shape = ShapeAt(float3(at.x, 300.0, at.y), 0.0) * 0.72 + ShapeAt(float3(at.y * 3.1, 1100.0, at.x * 3.1), 0.0) * 0.28;
	float toSun = ShapeAt(float3(at.x + CloudSun.x * 220.0, 420.0, at.y + CloudSun.z * 220.0), 1.0);
	float closed = saturate(max(levels.r * 3.0 - 1.7, levels.g));
	float least = 1.02 - levels.r * (0.55 + 0.45 * field) - 0.55 * closed;
	float dense = saturate((shape - least) * lerp(4.0, 2.0, closed));
	float thick = saturate(toSun - least), solid = saturate(dense * 3.0), veil = smoothstep(0.7, 0.95, levels.r);
	float4 cloud = float4(float3((1.0 - closed) * exp(-thick * 3.0), 0.35 + 0.65 * exp(-dense * lerp(0.8, 1.6, closed)), 0.7 - 0.4 * dense) * solid,
	                      1.0 - solid);
	cloud.g += cloud.a * veil * 0.62;
	cloud.a *= 1.0 - veil;
	return cloud;
}

float4 SkyPixel(SkyVertex input, uniform bool volume) : COLOR0
{
	float3 way = normalize(input.way);
	float up = max(way.y, 0.0);
	float3 far = way * (CloudShift[0].w / (up + 0.02));
	float4 cloud;
	if (volume)
		cloud = lerp(Curved(OlderSampler, PlaceOf(normalize(far + CloudShift[0].xyz))),
		             Curved(NewerSampler, PlaceOf(normalize(far + CloudShift[1].xyz))), CloudShift[1].w);
	else
		cloud = Sheet(CloudEye.xz + far.xz);

	float3 color = cloud.r * CloudSunLight.rgb + cloud.g * CloudSkyLight.rgb;
	for (int i = 0; i < 2; i++)
	{
		float2 away = far.xz - CloudFlash[i].xy;
		float near = exp(-dot(away, away) * CloudFlash[i].z);
		color += float3(0.78, 0.84, 1.0) * (CloudFlash[i].w * cloud.b * (0.14 + 1.7 * near));
	}
	// Bright ones go towards white without reaching it.
	float solid = max(1.0 - cloud.a, 0.001);
	float3 over = max(color - 0.55 * solid, 0.0) / (0.42 * solid);
	color = min(color, 0.55 * solid) + 0.42 * solid * (1.0 - exp(-over));
	// The air in front of them. At the horizon there is nothing else: the ground ends in the same colour.
	float air = 1.0 - exp(-CloudHazeUp.x / (up + 0.008));
	float side = saturate(dot(way.xz, CloudSun.xz) * 0.5 + 0.5);
	float3 haze = CloudHaze.rgb * (1.0 + CloudHazeUp.yzw * (side * side * up * 4.0 / (1.0 + up * 4.0)));
	float alpha = lerp(1.0 - cloud.a, CloudHaze.w, air);
	color = lerp(color, haze * CloudHaze.w, air);
	if (WeatherData[22].w > 0.5)
	{
		float4 mist = MistBefore(WeatherData[16].xyz + way * 20000.0);
		color = color * mist.a + mist.rgb;
		alpha = 1.0 - (1.0 - alpha) * mist.a;
	}
	color += (Grain(input.pixel) - 0.5) * (1.5 / 255.0) * alpha;
	#if OPENBF2_THERMAL
		if (ThermalSight())
		{
			color = 0.0;
			alpha = 0.0;
		}
	#endif
	return float4(color, alpha);
}

// ---- passes ---------------------------------------------------------------------------------------------------

#define PLAIN_PASS(VERTEX, PIXEL) \
	pass P0 \
	{ \
		CullMode = NONE; \
		ZEnable = FALSE; \
		ZWriteEnable = FALSE; \
		AlphaTestEnable = FALSE; \
		AlphaBlendEnable = FALSE; \
		StencilEnable = FALSE; \
		FogEnable = FALSE; \
		VertexShader = compile vs_3_0 VERTEX; \
		PixelShader = compile ps_3_0 PIXEL; \
	}

technique CloudFew { PLAIN_PASS(PartVertex(), CloudsFew()) }
technique CloudMany { PLAIN_PASS(PartVertex(), CloudsMany()) }
technique CloudShade { PLAIN_PASS(PieceVertex(), ShadePixel()) }

// Only where the sky was drawn: the engine marks it.
#define SKY_PASS(VOLUME) \
	pass P0 \
	{ \
		CullMode = NONE; \
		ZEnable = FALSE; \
		ZWriteEnable = FALSE; \
		AlphaTestEnable = FALSE; \
		AlphaBlendEnable = TRUE; \
		SrcBlend = ONE; \
		DestBlend = INVSRCALPHA; \
		FogEnable = FALSE; \
		StencilEnable = TRUE; \
		StencilFunc = EQUAL; \
		StencilRef = 128; \
		StencilMask = 128; \
		StencilWriteMask = 128; \
		StencilPass = KEEP; \
		StencilFail = KEEP; \
		StencilZFail = KEEP; \
		VertexShader = compile vs_3_0 SkyCorner(); \
		PixelShader = compile ps_3_0 SkyPixel(VOLUME); \
	}

technique CloudSky { SKY_PASS(true) }
technique CloudSheet { SKY_PASS(false) }
