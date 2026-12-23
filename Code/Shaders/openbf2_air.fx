// OpenBF2 engine shaders: the mist on the ground, the sand of a storm, the clouds that one flies into, and the light in them.
// docs/weather.md
//
// A volume before the camera, as wide as the picture and cut into slices that lie beside each other in a texture: first how thick the
// air is in each place and what light it has there, then what all of it between the camera and each slice adds and leaves. Every
// surface reads that for the place where it is (MistBefore of openbf2_weather.fxh): no depth of the picture is needed.

#undef OPENBF2_SHORT_SHADERS            // a card that takes the short ones shows no weather, and never sees this
#include "shaders/openbf2_common.fxh"
#include "shaders/openbf2_sunshadows.fxh"
#include "shaders/openbf2_cloudfield.fxh"

float4 AirPart : AirPart;                       // of the target that is drawn now, in its clip space: scale, offset
float4 AirTiles : AirTiles;                     // of slices, beside each other and below; 1 / the sides of the target
float4 AirRays[3] : AirRays;                    // the camera's right and up at the edge of the picture, and forward
float4 AirDrift : AirDrift;                     // xyz: metres that the banks have gone; w: how uneven they are, 0 to 1
float4 AirWarm : AirWarm;                       // the colour of the sun, around 1
float4 AirClouds : AirClouds;                   // around the camera: how closed they are, how much of a storm; w: how many lamps
#define AIR_LAMPS 8
float4 AirLamps[AIR_LAMPS] : AirLamps;          // where they are; 1 / the square of the metres that they reach
float4 AirLampLights[AIR_LAMPS] : AirLampLights;        // their colours

#define AIR_MAP(NAME, KIND, SOURCE, FILTER, ADDRESS) \
	texture SOURCE : SOURCE; \
	KIND NAME = sampler_state \
	{ \
		Texture = (SOURCE); \
		MinFilter = FILTER; \
		MagFilter = FILTER; \
		MipFilter = FILTER; \
		AddressU = ADDRESS; \
		AddressV = ADDRESS; \
		AddressW = ADDRESS; \
	};

AIR_MAP(PlacesSampler, sampler, AirPlaces, POINT, CLAMP)        // rgb: the light in each place, a: what is lost there per metre

struct Corner
{
	float4 clip : POSITION;
	float2 at : TEXCOORD0;
};

Corner PartVertex(float3 corner : POSITION)
{
	Corner output;
	output.clip = float4(corner.xy * AirPart.xy + AirPart.zw, 0.0, 1.0);
	output.at = float2(corner.x, -corner.y) * 0.5 + 0.5 + 0.5 * AirTiles.zw;
	return output;
}

// The sun in this place: one look at the finest map that has it.
float SunThere(float3 place)
{
	float lit = 1.0;
	if (SunData[3].w > 0.0 && SUN_LEVEL_DRAWN)
	{
		float3 sun = SunSpace(place);
		float depth = saturate(sun.z * SunData[3].x + SunData[3].y);
		float2 nearUv = sun.xy * SunData[4].xy + SunData[4].zw, farUv = sun.xy * SunData[5].xy + SunData[5].zw;
		float2 levelUv = sun.xy * SunData[6].xy + SunData[6].zw;
		if (SunReach(nearUv) < SUN_NEAR_EDGE)
			lit = SunTap(SunNearMap, nearUv, depth);
		else if (SunReach(farUv) < SUN_FAR_EDGE)
			lit = SunTap(SunFarMap, farUv, depth);
		else if (SunReach(levelUv) < 1.0)
			lit = SunTap(SunLevelMap, levelUv, depth);
	}
	return lit;
}

// The same for all of a cell and some of its neighbours: one look alone draws a column wherever the edge of a shadow lies between two. Close
// to the eye a cell is small, and the shade of one bough after another would go over the whole picture as one runs: five metres there.
float SunAround(float2 at, float along)
{
	float2 cell = AirTiles.zw * AirTiles.xy * 3.0;              // one and a half of them: `at` goes from -1 to 1
	float lit = 0.0;
	for (int k = 0; k < 8; k++)
	{
		float3 off = frac(k * float3(0.125, 0.375, 0.625) + 0.0625) - 0.5;
		float2 there = at + off.xy * cell;
		float deep = max(along + off.z * 1.5 / WeatherData[20].w, 0.0);
		float3 way = normalize(AirRays[0].xyz * there.x + AirRays[1].xyz * there.y + AirRays[2].xyz);
		float far = deep * deep / WeatherData[16].w;
		lit += SunThere(WeatherData[16].xyz + way * far + off.zxy * (5.0 * saturate(1.2 - far / 50.0)));
	}
	return lit * 0.125;
}

// How much of the sky a slice sees, `wide` metres around its middle: half of that is all of it, for a tree is no roof for a mist. And a
// roof ends at a line: by one look the whole slice would be under it or not, and whatever stands there would beat, lighter and darker, as
// one runs up to it.
float OpenAround(float3 place, float wide)
{
	float open = 0.0;
	for (int k = 0; k < 8; k++)
	{
		float close, known;
		float2 turn;
		sincos(k * 2.4, turn.x, turn.y);
		float4 at = FromAbove(place + float3(turn.x, 0.0, turn.y) * (wide * sqrt((k + 0.5) * 0.125)), close, known);
		open += max(RoofLook(at), 1.0 - known) * 0.25;
	}
	return max(saturate(open), CarriedIn(place));
}

// So far into the volume: how much of the mist there is, against that on the ground, and the wisp that lies there. `shows`: of the wisps.
float2 MistThere(float3 way, float deep, float shows)
{
	float3 there = WeatherData[16].xyz + way * (deep * deep / WeatherData[16].w);
	float2 mist = float2(exp(-max((there.y - LandAt(there).y) * WeatherData[21].y, -1.0)), 0.5);
	if (AirDrift.w > 0.0)
	{
		float here = tex3Dlod(ShapeSampler, float4((there + AirDrift.xyz * 1.4) / float3(130.0, 60.0, 130.0) + 0.37, 0.0)).r;
		mist.x *= 1.0 + shows * (1.6 * smoothstep(0.15, 0.85, here) - 0.8);
		mist.y = lerp(0.5, here, shows);
	}
	return mist;
}

float4 PlacePixel(Corner input, uniform bool shafts) : COLOR0
{
	float2 at = input.at * AirTiles.xy, tile = floor(at);
	float slice = tile.x + tile.y * AirTiles.x;
	at = (at - tile) * float2(2.0, -2.0) + float2(-1.0, 1.0);
	float3 way = normalize(AirRays[0].xyz * at.x + AirRays[1].xyz * at.y + AirRays[2].xyz);
	float along = (slice + 0.5) / WeatherData[20].w;
	float3 place = WeatherData[16].xyz + way * (along * along / WeatherData[16].w);

	float open = OpenAround(place, max(1.2 * (2.0 * slice + 1.0) / (WeatherData[20].w * WeatherData[20].w * WeatherData[16].w), 6.0));
	float above = place.y - LandAt(place).y;
	// Wisps are for the distance: what is close to the eye lies over all of the picture, and whoever ran from one to the next would see
	// everything beat with it.
	float shows = saturate(along * along / (60.0 * WeatherData[16].w) - 0.15);
	// Three places in the depth of a slice: they are not much larger than that, and it goes through them as one walks.
	float third = 1.0 / (3.0 * WeatherData[20].w);
	float2 before = MistThere(way, along - third, shows), middle = MistThere(way, along, shows), beyond = MistThere(way, along + third, shows);
	float fog = (before.x + middle.x + beyond.x) * WeatherData[21].x / 3.0, bank = 0.5, wisp = middle.y;
	if (AirDrift.w > 0.0)
	{
		// Banks as long as a street, and wisps in them. On the whole there is as much of it as without, and never so little that somebody
		// would see much further than those who are spared this.
		bank = tex3Dlod(ShapeSampler, float4((place + AirDrift.xyz) / float3(620.0, 150.0, 620.0), 0.0)).r;
		fog *= 1.0 + (0.3 + 0.7 * shows) * (0.7 * smoothstep(0.1, 0.9, bank) - 0.35);
	}
	float sand = 0.0, bright = 1.0;
	if (WeatherData[26].w > 0.5)
	{
		// The wall that it comes in bulges.
		float behind = dot(place.xz, WeatherData[24].xy) + WeatherData[24].z + 0.5 + (bank + wisp - 1.0);
		float tall = WeatherData[24].w;
		#if defined(OPENBF2_COMPILER)
			// It is not the same all the way in: that would show as rays.
			float deep = dot(place.xz, float2(-WeatherData[25].w, WeatherData[25].z));
			float2 look = lerp(WallLook(float2(dot(place.xz, WeatherData[25].zw) + 0.8 * deep, above + 0.5 * deep)), 1.0, saturate(behind - 0.5));
			tall /= look.x;
			bright = look.y;
		#endif
		sand = (WeatherData[25].x + WeatherData[25].y * saturate(behind)) * exp(-max(above * tall, -1.0)) * (0.55 + 0.9 * wisp);
	}
	float cloud = 0.0;
	float high = (place.y - WeatherData[27].x) * WeatherData[27].w;
	if (WeatherData[28].w > 0.5 && high > 0.0 && high < 1.0)
		cloud = CloudLayer.w * Density(place, high, FieldAt(place.xz + CloudDrift.xz), AirClouds, 0.0, true)
		      * saturate((CLOUDS_NEAR - along * along / WeatherData[16].w) / (0.8 * CLOUDS_NEAR));
	// Under a roof there is little of it, and little light.
	float thick = (fog + sand) * (0.25 + 0.75 * open) + cloud;
	float3 color = lerp(WeatherData[22].rgb, WeatherData[26].rgb * bright, sand / max(fog + sand, 0.0000001));
	color = lerp(color, WeatherData[28].rgb, cloud / max(thick, 0.0000001));

	// As MistAlong, with what stands between the sun and this place.
	float share = WeatherData[23].w;
	float lit = CloudsOver(place) / WeatherData[6].w;
	if (shafts)
		lit *= SunAround(at, along);
	// In thick air the light comes from all around: neither the shade of a tree nor that of a cloud shows in it.
	lit = lerp(lit, 1.0, saturate(20.0 * (fog + sand)));
	float3 sun = MistSun(way) * lit * AirWarm.rgb;
	float3 light = color * (1.0 - share + share * sun) * (0.6 + 0.4 * open);
	if (shafts && AirClouds.w > 0.5)
	{
		// What lamps, fires and explosions light of it.
		for (int i = 0; i < AIR_LAMPS; i++)
		{
			float near = PointFalloff(AirLamps[i].xyz - place, AirLamps[i].w);
			light += AirLampLights[i].rgb * (near * near);
		}
	}
	return float4(light, thick);
}

#define AIR_SLICES 54                           // at most: AirPictures.cpp

// What is between the camera and the far side of each slice.
float4 GatherPixel(Corner input) : COLOR0
{
	float2 at = input.at * AirTiles.xy, tile = floor(at);
	float last = tile.x + tile.y * AirTiles.x;
	at -= tile;
	float scale = 1.0 / (WeatherData[20].w * WeatherData[20].w * WeatherData[16].w);
	float clear = 1.0;
	float3 light = 0.0;
	for (int i = 0; i < AIR_SLICES; i++)
	{
		if (i <= last + 0.5)
		{
			float row = floor((i + 0.5) / AirTiles.x);
			float4 here = tex2Dlod(PlacesSampler, float4((float2(i - row * AirTiles.x, row) + at) / AirTiles.xy, 0.0, 0.0));
			float part = 1.0 - exp(-here.a * (2.0 * i + 1.0) * scale);
			light += clear * part * here.rgb;
			clear *= 1.0 - part;
		}
	}
	return float4(light, clear);
}

// ---- what comes in beside a roof ----------------------------------------------------------------------------

// The level from a look that comes from the side, one after the other (Geom/Weather/ShelterPictures.cpp).
float4 ShelterLook : ShelterLook;               // how far it goes aside along x and z with each metre upwards, in halves of its map; 2 / how
                                                // many there are; the ground that is asked for, in halves of that map
float4 ShelterDepth : ShelterDepth;             // the depth of the ground in the middle, and of a metre upwards; half a texel
AIR_MAP(ShelterGround, sampler, ShelterHeights, LINEAR, CLAMP)  // how much higher than in the middle it is
texture ShelterRoofs : ShelterRoofs;
sampler ShelterMap = sampler_state { Texture = (ShelterRoofs); MinFilter = LINEAR; MagFilter = LINEAR; MipFilter = NONE; AddressU = CLAMP; AddressV = CLAMP; };

// Is this place seen, `high` metres over the ground in the middle?
float ShelterSees(float2 place, float high)
{
	float2 at = place * ShelterLook.w - ShelterLook.xy * high;
	return tex2Dlod(ShelterMap, float4(at * float2(0.5, -0.5) + 0.5 + ShelterDepth.z, ShelterDepth.x + ShelterDepth.y * high, 0.0)).r
	     * step(max(abs(at.x), abs(at.y)), 0.995);
}

float4 ShelterPixel(Corner input, uniform bool first) : COLOR0
{
	float ground = tex2Dlod(ShelterGround, float4(input.at, 0.0, 0.0)).r;
	float2 place = input.at * 2.0 - 1.0;
	// Over the ground, which is not as even as its heights, and over a floor that was built on it.
	float open = max(ShelterSees(place, ground + 0.4), ShelterSees(place, ground + 1.4));
	// Less and less in the last twelve metres, and nothing at the edge: CarriedIn of openbf2_weather.fxh reads that for all that lies
	// around the map.
	return float4(open * saturate(8.0 * (0.997 - max(abs(place.x), abs(place.y)))) * ShelterLook.z, first ? ground : 0.0, 0.0, 0.0);
}

#define AIR_PASS(PIXEL, ADDS) \
	pass P0 \
	{ \
		CullMode = NONE; \
		ZEnable = FALSE; \
		ZWriteEnable = FALSE; \
		AlphaTestEnable = FALSE; \
		AlphaBlendEnable = ADDS; \
		BlendOp = ADD; \
		SrcBlend = ONE; \
		DestBlend = ONE; \
		ColorWriteEnable = 15; \
		StencilEnable = FALSE; \
		FogEnable = FALSE; \
		VertexShader = compile vs_3_0 PartVertex(); \
		PixelShader = compile ps_3_0 PIXEL; \
	}

technique AirPlace { AIR_PASS(PlacePixel(false), FALSE) }
technique AirPlaceShafts { AIR_PASS(PlacePixel(true), FALSE) }
technique AirGather { AIR_PASS(GatherPixel(), FALSE) }
technique ShelterBegins { AIR_PASS(ShelterPixel(true), FALSE) }
technique ShelterLooks { AIR_PASS(ShelterPixel(false), TRUE) }
