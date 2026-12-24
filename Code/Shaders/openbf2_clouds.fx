// OpenBF2 engine shaders: the clouds of the weather, in volume. docs/weather.md
//
// A picture of half the sky is worked out a piece at a time and looked up as the sky is drawn: red, the light of the sun in the
// clouds; green, that of the sky; blue, how open they are to a flash inside; alpha, how much one sees through them. For who flies
// into them or above them there is another one of what lies below the horizon. The same clouds, seen along the sun, give the shade
// that openbf2_weather.fxh reads.

#undef OPENBF2_SHORT_SHADERS            // a card that takes the short ones shows no weather, and never sees this
#include "shaders/openbf2_common.fxh"
#include "shaders/openbf2_cloudfield.fxh"

float4 CloudEye : CloudEye;                     // the camera when the picture was begun; w: 1 / twice the radius of the earth
float4 CloudFrom : CloudFrom;                   // xy: where a change of the weather comes in; z: another number for each picture
float4 CloudSun : CloudSun;                     // the way to the sun; w: how much of it a shade keeps
float4 CloudPart : CloudPart;                   // of the target that is drawn now, in its clip space: scale, offset
float4 CloudShadeArea : CloudShadeArea;         // the middle of the ground that the shade covers, half its width; the height of the ground
float4 CloudTexel : CloudTexel;                 // 1 / the sides of the target; the seconds of the weather

float4 WeatherRays[3] : WeatherRays;            // the camera's right and up at the edge of the picture, and forward
float4 CloudShift[2] : CloudShift;              // of the older and the newer picture: from its eye to this one, less the way of the clouds;
                                                // w: how far above the eye they are; how much the newer one counts
float4 CloudOther[2] : CloudOther;              // the same of the half on the other side of the horizon
float4 CloudMeet : CloudMeet;                   // x: whether that is there and seen too
float4 CloudSunLight : CloudSunLight;           // the colour of the clouds in the sun; w: the side of a picture in texels
float4 CloudSkyLight : CloudSkyLight;           // and under the sky; w: how much of a sheet there is from here
float4 CloudFloor : CloudFloor;                 // how far below the eye the clouds are when one looks down on them; depth of a pixel: what is
                                                // added, times 1 / metres; how much air there is before them: none for who is among them
float4 CloudHaze : CloudHaze;                   // of the air at the horizon; w: how much of it is the weather's
float4 CloudAir : CloudAir;                     // the same air above the clouds, as light of the sun and of the sky; w: what a metre of it takes, 0
                                                // for who is below them
float4 CloudFar : CloudFar;                     // what those two lack of its colour; w: that times how far below the eye the clouds are
float4 CloudHazeUp : CloudHazeUp;               // x: how much air there is straight above; yzw: what colours it on the side of the sun
float4 CloudHazeBend : CloudHazeBend;           // x: how fast that gets less above. Worked out before: the older compilers do not take it from here
float4 CloudFlash[2] : CloudFlash;              // the two brightest: x and z from the eye; 1 / their size squared; how bright

CLOUD_MAP(FrontSampler, sampler, CloudFront, CLAMP)   // cloud, storm, rain or snow, how far the change has come: from horizon to horizon
CLOUD_MAP(OlderSampler, sampler, CloudOlder, CLAMP)
CLOUD_MAP(NewerSampler, sampler, CloudNewer, CLAMP)
CLOUD_MAP(OtherOlderSampler, sampler, CloudOtherOlder, CLAMP)
CLOUD_MAP(OtherNewerSampler, sampler, CloudOtherNewer, CLAMP)

// ---- the clouds ---------------------------------------------------------------------------------------------

#define FRONT_FAR 3.0           // Weather::changeAt

float4 LevelsOver(float2 place)
{
	float along = dot(place, CloudFrom.xy) * CloudDrift.w;
	return tex2Dlod(FrontSampler, float4(along / (abs(along) + FRONT_FAR) * 0.5 + 0.5, 0.5, 0.0, 0.0));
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

// Sixteen steps in each square of four by four: Curved reads as many texels at once, and nothing is left of them.
float Ordered(float2 pixel)
{
	float2 coarse = floor(pixel * 0.5);
	return frac(coarse.x * 0.5 + coarse.y * coarse.y * 0.75) * 0.25 + frac(pixel.x * 0.5 + pixel.y * pixel.y * 0.75);
}

#define CLOUD_MARGIN 700.0              // metres for each 1 of Density's margin

// `side`: 1 for what is above the horizon, -1 for what is below it.
float4 Clouds(Corner input, uniform int steps, uniform int most, uniform float side)
{
	float3 way = WayOf(input.at);
	way.y = max(way.y, 0.004);
	way = normalize(way);
	float steep = 0.5 * way.y;
	way.y *= side;
	// Where the ray enters the layer and leaves it: the earth is round. Downwards it comes in from above, or goes by over the horizon.
	float2 edges = CloudLayer.x - CloudEye.y + (side > 0.0 ? float2(0.0, CloudLayer.y) : float2(CloudLayer.y, 0.0));
	float2 away = max(side * edges, 0.0);
	float2 bent = steep * steep + side * CloudEye.w * away;
	float2 far = away / (steep + sqrt(max(bent, 0.0)));
	// From above they are seen as far as the horizon, from below there is rain and haze before that.
	float longest = away.y > 0.0 && bent.x > 0.0 ? min(far.y - far.x, CloudLayer.y * (side > 0.0 ? 5.0 : 20.0)) : 0.0;
	float stride = longest / steps;             // up to twice that through empty air, and half of it inside
	float at = far.x + stride * frac(Ordered(floor(input.at / CloudTexel.xy)) + 0.5 * CloudFrom.z);

	float facing = dot(way, CloudSun.xyz);
	float glow = 0.6 * Phase(facing, 0.5) + 0.4 * Phase(facing, -0.1);
	float2 middle = CloudEye.xz + way.xz * (far.x + 0.3 * longest);
	float4 levels = LevelsOver(middle);
	float coarse = clamp(log2(max(stride, 1.0) / 90.0), 0.0, 4.0);
	float thin = min(CloudLayer.y / 850.0, 1.0);
	float clear = 1.0, last = stride;           // the step before this one, 0 inside
	float3 light = 0.0;
	for (int i = 0; i < most; i++)
	{
		if (clear > 0.02 && at < far.x + longest)
		{
			float3 place = CloudEye.xyz + way * at;
			float high = (place.y + at * at * CloudEye.w - CloudLayer.x) * CloudLayer.z;
			float field = FieldAt(place.xz + CloudDrift.xz);
			float margin;
			float dense = Density(place, high, field, levels, coarse, true, margin);
			float step = stride * 0.5;
			if (margin <= 0.0)
			{
				// As far as the next one may be.
				step = clamp(margin * -CLOUD_MARGIN, stride * 0.5, stride * 2.0);
				last = step;
			}
			else if (last > 0.0)
			{
				// Into a cloud: back to where it was hardly there yet, and on in small steps.
				step = last * -0.5;
				last = 0.0;
			}
			else if (dense > 0.004)
			{
				// Towards the sun, in steps that grow, and straight up.
				float toSun = 0.0, reach = 45.0;
				for (int k = 0; k < 4; k++)
				{
					toSun += Density(place + CloudSun.xyz * reach, high + CloudSun.y * reach * CloudLayer.z, field, levels, 1.0 + k * 0.5, false)
					       * reach;
					reach *= 2.1;
				}
				float2 higher = float2(160.0, 480.0) * thin;
				float up = Density(place + float3(0.0, higher.x, 0.0), high + higher.x * CloudLayer.z, field, levels, 1.0, false) * 200.0
				         + Density(place + float3(0.0, higher.y, 0.0), high + higher.y * CloudLayer.z, field, levels, 2.0, false) * 420.0;
				toSun *= CloudLayer.w;
				up *= CloudLayer.w * thin;
				float part = 1.0 - exp(-dense * CloudLayer.w * step);
				float3 here;
				here.r = (exp(-toSun) * 0.7 + exp(-toSun * 0.22) * 0.3) * glow;
				here.g = 0.22 + 0.78 * exp(-up * 0.2) + 0.2 * high * (1.0 - levels.g);
				here.b = exp(-dense * 3.5) * 1.6;
				light += clear * part * lerp(CloudAir.xyz, here, exp(-at * CloudAir.w));
				clear *= 1.0 - part;
			}
			at += step;
		}
	}
	// Where it rains no blue is left: another sheet lies above, and no sun comes through. Who gets up there has the sky over him again,
	// and no gap to look down.
	float inside = saturate((side > 0.0 ? 0.0 : 1.0) - edges.x * CloudLayer.z);          // how much of them is below the eye
	float shut = smoothstep(0.7, 0.95, levels.r);
	float veil = shut * (side > 0.0 ? 1.0 - inside : saturate(2.5 * inside));
	float3 sheet = float3(0.0, 0.62, 0.3);
	if (side < 0.0)
	{
		// Far away they are as bright as the others.
		float2 deep = CloudEye.xz + way.xz * min(far.y, 20000.0) + CloudDrift.xz;
		sheet.g = 0.4 + 0.45 * ShapeAt(float3(deep.x * 1.7, 500.0, deep.y * 1.7), 1.0);
		sheet = lerp(sheet, float3(0.6 * glow, 1.05, 0.3), saturate(far.y / 3000.0 - 1.0));
	}
	sheet = lerp(CloudAir.xyz, sheet, exp(-far.y * CloudAir.w));
	light = light * float3(1.0 - 0.85 * shut * (1.0 - saturate(2.0 * inside)), 1.0, 1.0) + sheet * (clear * veil);
	clear *= 1.0 - veil;
	float open = 1.0;
	if (side > 0.0)
	{
		// What falls out of them, in shafts, is nearer than they are.
		float2 under = CloudEye.xz + way.xz * far.x * 0.6;
		float shaft = ShapeAt(float3(under.x + CloudDrift.x, 1500.0, under.y + CloudDrift.z) * float3(0.6, 1.0, 0.6), 0.0);
		open = exp(-LevelsOver(under).b * far.x * 0.0002 * (0.2 + 1.6 * shaft * shaft));
	}
	light = light * open + float3(0.0, 0.5, 0.15) * (1.0 - open);
	return float4(light, clear * open);
}

float4 CloudsFew(Corner input, uniform float side) : COLOR0 { return Clouds(input, 32, 44, side); }
float4 CloudsMany(Corner input, uniform float side) : COLOR0 { return Clouds(input, 64, 80, side); }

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
	output.clip = float4(corner.xy, FARTHEST, 1.0);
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

// And from above, where the thick ones are the bright ones and the sun lies on them.
float4 SheetBelow(float3 way, float2 place)
{
	float4 cloud = lerp(float4(0.0, 0.0, 0.0, 1.0), Sheet(place), CloudSkyLight.w);
	float solid = 1.0 - cloud.a, facing = dot(way, CloudSun.xyz);
	cloud.rgb = float3(solid * (0.36 * Phase(facing, 0.5) + 0.24 * Phase(facing, -0.1)), max(1.25 * solid - 0.5 * cloud.g, 0.0), 0.3 * solid);
	return cloud;
}

// A sheet does not surround who is in it: how much of what he sees, so steeply up or down, is hidden by the cloud he is in.
float Surrounds(float steep)
{
	float below = WeatherData[16].y - WeatherData[27].x, above = WeatherData[27].y - WeatherData[16].y;
	return (1.0 - exp(-60.0 * WeatherData[27].z / (steep + 0.002))) * saturate(below / 60.0) * saturate(above / 60.0 - 0.3);
}

// The light of the clouds in this direction, `far` metres away.
float3 CloudLight(float4 cloud, float3 far)
{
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
	return min(color, 0.55 * solid) + 0.42 * solid * (1.0 - exp(-over));
}

float4 CloudsSeen(float3 way, float3 far, uniform bool volume)
{
	float4 cloud;
	if (volume)
	{
		cloud = lerp(Curved(OlderSampler, PlaceOf(normalize(far + CloudShift[0].xyz))),
		             Curved(NewerSampler, PlaceOf(normalize(far + CloudShift[1].xyz))), CloudShift[1].w);
		// Each half is worked out for itself. Where they meet it goes over into the other one: along the horizon both show the same.
		float meet = saturate(1.0 - abs(way.y) * 40.0) * CloudMeet.x;
		if (meet > 0.0)
		{
			float3 level = float3(way.x, 0.0, way.z) * (CloudOther[0].w * 50.0);
			float4 other = lerp(Curved(OtherOlderSampler, PlaceOf(normalize(level + CloudOther[0].xyz))),
			                    Curved(OtherNewerSampler, PlaceOf(normalize(level + CloudOther[1].xyz))), CloudOther[1].w);
			cloud = lerp(cloud, other, 0.5 * meet * meet * (3.0 - 2.0 * meet));
		}
	}
	else
		cloud = lerp(float4(0.0, 0.0, 0.0, 1.0), Sheet(CloudEye.xz + far.xz), CloudSkyLight.w);
	return cloud;
}

// The air in front of them. At the horizon there is nothing else: the ground ends in the same colour.
float3 HazeSeen(float3 way, float up)
{
	float side = saturate(dot(way.xz, CloudSun.xz) * 0.5 + 0.5);
	return CloudHaze.rgb * (1.0 + CloudHazeUp.yzw * (side * side * up * 4.0 / (1.0 + up * 4.0)));
}

// How much of that air there is at this height. Rain hangs low: it closes the sky down there, where mountains are lost in it already, and leaves
// the clouds overhead as they are.
float AirAt(float up)
{
	return 1.0 - exp(-pow(CloudHazeUp.x / (up + 0.008), CloudHazeBend.x));
}

// Above the clouds each of them is behind as much air as it is far away. Its colour comes from the pictures, but for a little.
float3 FarLeft(float steep)
{
	return CloudFar.rgb * (1.0 - exp(-CloudFar.w / (steep + 0.0005)));
}

float4 SkyPixel(SkyVertex input, uniform bool volume) : COLOR0
{
	float3 way = normalize(input.way);
	float up = max(way.y, 0.0);
	float3 far = way * (CloudShift[0].w / (up + 0.02));
	float4 cloud = CloudsSeen(way, far, volume);
	// Below the horizon the other half has them, over the same air.
	cloud = lerp(cloud, float4(0.0, 0.0, 0.0, 1.0), CloudMeet.x * step(way.y, -0.0005));
	// Who is among them has it behind them, in the gaps, as the ground there has.
	float there = AirAt(up), air = there * CloudFloor.w, behind = cloud.a * (there - air) * CloudHaze.w;
	float3 haze = HazeSeen(way, up);
	float alpha = lerp(1.0 - cloud.a + behind, CloudHaze.w, air);
	float3 color = lerp(CloudLight(cloud, far) + FarLeft(up) * (1.0 - cloud.a) + haze * behind, haze * CloudHaze.w, air);
	if (WeatherData[22].w > 0.5)
	{
		// Down there it ends where the ground would be: beside that, as it is drawn, nothing is to be seen of an end.
		float high = max(WeatherData[16].y - WeatherData[21].z, 2.0 / WeatherData[21].y);
		float4 mist = MistBefore(WeatherData[16].xyz + way * min(high / max(-way.y, 0.00001), 20000.0), false);
		color = color * mist.a + mist.rgb;
		alpha = 1.0 - (1.0 - alpha) * mist.a;
	}
	if (!volume)
	{
		float hides = Surrounds(up);
		color = lerp(color, WeatherData[28].rgb, hides);
		alpha = lerp(alpha, 1.0, hides);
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

struct FloorOut
{
	float4 color : COLOR0;
	float depth : DEPTH;
};

// The clouds from above. They hide what is below them, and what flies above them hides them.
FloorOut FloorPixel(SkyVertex input, uniform bool volume)
{
	float3 way = normalize(input.way);
	clip(ThermalSight() ? -1.0 : -way.y - 0.0005);
	float down = max(-way.y, 0.0005);
	float3 far = way * (CloudFloor.x / (down + 0.02));
	float4 cloud;
	if (volume)
		cloud = CloudsSeen(way, far, true);
	else
		cloud = SheetBelow(way, CloudEye.xz + far.xz);
	float there = AirAt(down), air = there * CloudFloor.w;
	float3 haze = HazeSeen(way, down);
	float alpha = lerp(1.0 - cloud.a, 1.0, air);
	float3 color;
	if (volume)
		color = CloudLight(cloud, far) + FarLeft(down) * (1.0 - cloud.a) + haze * (cloud.a * air);
	else
		color = lerp(CloudLight(cloud, far), haze, air);
	if (WeatherData[22].w > 0.5)
	{
		float4 mist = MistBefore(WeatherData[16].xyz + way * min(CloudFloor.x / down, 20000.0), false);
		color = (color * mist.a + mist.rgb * alpha);
	}
	// They hide at least as much as the engine counts (CloudBetween): the ground ends somewhere under them, and that must not show.
	float hides = 1.0 - exp(-WeatherData[27].z * (min(WeatherData[16].y, WeatherData[27].y) - WeatherData[27].x) / down);
	color += lerp(WeatherData[28].rgb, haze, there) * max(hides - alpha, 0.0);
	alpha = max(alpha, hides);
	if (!volume)
	{
		float near = Surrounds(down);
		color = lerp(color, WeatherData[28].rgb, near);
		alpha = lerp(alpha, 1.0, near);
	}
	clip(alpha - 0.004);
	color += (Grain(input.pixel) - 0.5) * (1.5 / 255.0) * alpha;
	FloorOut output;
	output.color = float4(color, alpha);
	float metres = CloudFloor.x / down * dot(way, WeatherRays[2].xyz);
	#if OPENBF2_DEPTH == 1
		output.depth = SurfaceDepth(metres + 1.0);
	#else
		output.depth = min(CloudFloor.y + CloudFloor.z / max(metres, 0.1), 0.99999);
	#endif
	return output;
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

technique CloudFew { PLAIN_PASS(PartVertex(), CloudsFew(1.0)) }
technique CloudMany { PLAIN_PASS(PartVertex(), CloudsMany(1.0)) }
technique CloudFewBelow { PLAIN_PASS(PartVertex(), CloudsFew(-1.0)) }
technique CloudManyBelow { PLAIN_PASS(PartVertex(), CloudsMany(-1.0)) }
technique CloudShade { PLAIN_PASS(PieceVertex(), ShadePixel()) }

// Only where the sky was drawn: the engine marks it. The dome of a map leaves a depth there that is closer than many of the clouds below
// who flies: it is put as far away as there is. With a reversed depth it is there from the start, and nothing else is (RenderView.cpp).
#if OPENBF2_DEPTH == 2
	#define SKY_ZFUNC LESSEQUAL
	#define SKY_STENCIL FALSE
#else
	#define SKY_ZFUNC ALWAYS
	#define SKY_STENCIL TRUE
#endif

#define SKY_PASS(VOLUME) \
	pass P0 \
	{ \
		CullMode = NONE; \
		ZEnable = TRUE; \
		ZWriteEnable = TRUE; \
		ZFunc = SKY_ZFUNC; \
		AlphaTestEnable = FALSE; \
		AlphaBlendEnable = TRUE; \
		SrcBlend = ONE; \
		DestBlend = INVSRCALPHA; \
		FogEnable = FALSE; \
		StencilEnable = SKY_STENCIL; \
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

#define FLOOR_PASS(VOLUME) \
	pass P0 \
	{ \
		CullMode = NONE; \
		ZEnable = TRUE; \
		ZWriteEnable = TRUE; \
		ZFunc = LESSEQUAL; \
		AlphaTestEnable = FALSE; \
		AlphaBlendEnable = TRUE; \
		SrcBlend = ONE; \
		DestBlend = INVSRCALPHA; \
		FogEnable = FALSE; \
		StencilEnable = FALSE; \
		VertexShader = compile vs_3_0 SkyCorner(); \
		PixelShader = compile ps_3_0 FloorPixel(VOLUME); \
	}

technique CloudsBelow { FLOOR_PASS(true) }
technique CloudSheetBelow { FLOOR_PASS(false) }
