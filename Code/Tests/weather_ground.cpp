// [CHOSEN, not recovered] docs/weather.md: the ground under the weather without the game: earth, grass, a road and walls as a soldier sees
// them, drawn with the numbers and the shaders of the game, off the screen, for the eye of whoever changes them.
//   weather_ground.exe <folder of the shaders> <folder for the pictures> <detail 1-4> [-paints <folder>] [name ...]
// The detail is that of the ground and of the mist.
// <folder> of the paints: soil.dds, grass.dds, road.dds, wall.dds; without it all is plain.
#define BF2_IMAGE_RENDDX9 1
#include "../BF2/Game/Weather/Weather.cpp"
#include "../BF2/Game/Weather/WeatherFile.cpp"
#include "../BF2/Game/Weather/WeatherLand.cpp"
#include "../BF2/Game/Weather/WeatherPattern.cpp"
#include "../BF2/Geom/Weather/CloudField.cpp"
#include "../BF2/Geom/Weather/CloudPictures.cpp"
#include "../BF2/Geom/Weather/AirPictures.cpp"
#include "../BF2/Geom/Weather/ShelterPictures.cpp"
#include "../BF2/Geom/Weather/SurfacePictures.cpp"
#include "../BF2/Geom/Weather/TrackPictures.cpp"
#include "../BF2/Geom/Weather/WeatherConstants.h"
#include "weather_bench.h"

#include <chrono>
#include <cstring>

using dice::hfe::geom::clouds::Field;
namespace fx = dice::hfe::geom::weatherfx;

namespace {

const char kScene[] = R"(
#include "shaders/openbf2_common.fxh"
float4 Eye;                     // w: 1 with paints
float4 Flash;                   // of a rifle: where, and how bright
float4 Rays[3];
float4 SkyLight, SunLight, ToSun;
float4 Haze;                    // w: 1 / the metres of sight
float GroundEnds;               // metres: nothing is drawn beyond that
texture Soil, Grass, Road, Wall;
#define PAINT(NAME, SOURCE) sampler NAME = sampler_state { Texture = (SOURCE); MinFilter = ANISOTROPIC; MaxAnisotropy = 16; MagFilter = LINEAR; MipFilter = LINEAR; AddressU = WRAP; AddressV = WRAP; };
PAINT(SoilPaint, Soil) PAINT(GrassPaint, Grass) PAINT(RoadPaint, Road) PAINT(WallPaint, Wall)
struct V { float4 clip : POSITION; float3 way : TEXCOORD0; };
V Corner(float3 corner : POSITION)
{
	V o; o.clip = float4(corner.xy, 0.5, 1.0);
	o.way = Rays[0].xyz * corner.x + Rays[1].xyz * corner.y + Rays[2].xyz;
	return o;
}
)" WEATHER_BENCH_HILL R"(
float HeightAt(float2 at) { return Hill(at) * 0.4 + 0.45 * sin(at.x * 0.21) * sin(at.y * 0.17); }
float4 SkyColor(V i) : COLOR0
{
	float3 way = normalize(i.way);
	float3 color = lerp(Haze.rgb, WeatherData[12].rgb, pow(saturate(way.y), 0.45));
	float near = saturate(dot(way, ToSun.xyz));
	return float4(color + pow(near, 900.0) * 4.0 + pow(near, 12.0) * 0.12, 1.0);
}
// The way to a block that stands on the ground, 100000 beside it. `side`: the normal there.
float Block(float3 from, float3 way, float3 low, float3 high, out float3 side)
{
	float3 a = (low - from) / way, b = (high - from) / way, first = min(a, b), last = max(a, b);
	float in1 = max(first.x, max(first.y, first.z)), out1 = min(last.x, min(last.y, last.z));
	side = -sign(way) * step(first.yzx, first.xyz) * step(first.zxy, first.xyz);
	return in1 < out1 && in1 > 0.0 ? in1 : 100000.0;
}
static const float kFoot = HeightAt(0.0);
float4 Low[15], High[15];       // kBoxes of them
float4 GroundColor(V i) : COLOR0
{
	float3 way = normalize(i.way);
	float at = 0.5, before = 0.0, hit = 0.0;
	for (int k = 0; k < 220; k++)
	{
		float3 place = Eye.xyz + way * at;
		float above = place.y - HeightAt(place.xz);
		if (above > 0.0 && hit < 0.5) { before = at; at += max(above * 0.6, 0.04 + at * 0.012); } else hit = 1.0;
	}
	for (int m = 0; m < 9; m++)
	{
		float between = 0.5 * (before + at);
		float3 place = Eye.xyz + way * between;
		if (place.y > HeightAt(place.xz)) before = between; else at = between;
	}
	at = hit > 0.5 && at < GroundEnds ? at : 100000.0;
	float3 normal = float3(0, 1, 0), side;
	float wall = 0.0;
	for (int n = 0; n < 15; n++)
	{
		float block = Block(Eye.xyz, way, Low[n].xyz, High[n].xyz, side);
		if (block < at) { at = block; normal = side; wall = 1.0; }
	}
	clip(50000.0 - at);
	float3 place = Eye.xyz + way * at;
	if (wall < 0.5)
		normal = normalize(float3(HeightAt(place.xz - float2(0.3, 0)) - HeightAt(place.xz + float2(0.3, 0)), 0.6, HeightAt(place.xz - float2(0, 0.3)) - HeightAt(place.xz + float2(0, 0.3))));
	float shown = 1.0;
	for (int s = 0; s < 15; s++)
		shown *= step(50000.0, Block(place + normal * 0.03, ToSun.xyz, Low[s].xyz, High[s].xyz, side));

	DropPlace drops = PlaceDrops(place);
	float2 flat = wall > 0.5 ? (abs(normal.y) > 0.5 ? place.xz : abs(normal.x) > 0.5 ? place.zy : place.xy) : place.xz;
	float road = saturate((3.0 - abs(place.x - 1.5 - 2.5 * sin(place.z * 0.06))) * 5.0) * (1.0 - wall);
	float mix = smoothstep(0.42, 0.6, 0.5 + 0.28 * sin(place.x * 0.31 + sin(place.z * 0.23)) + 0.28 * sin(place.z * 0.19 + 2.0 * sin(place.x * 0.11)));
	float3 paint = lerp(tex2D(SoilPaint, flat / 3.0).rgb, tex2D(GrassPaint, flat / 3.5).rgb, mix);
	paint = lerp(paint, tex2D(RoadPaint, flat / 4.0).rgb, road);
	paint = lerp(paint, tex2D(WallPaint, flat / 3.0).rgb, wall);
	if (Eye.w < 0.5)
		paint = lerp(lerp(lerp(float3(0.42, 0.38, 0.27), float3(0.27, 0.33, 0.17), mix), 0.3, road), 0.45, wall);
	else
		// The detail of a ground goes over its colour map, which makes it earth or grass.
		paint *= lerp(lerp(lerp(float3(0.62, 0.5, 0.34), float3(0.46, 0.56, 0.26), mix), 0.62, road), 0.8, wall);
	float grain = dot(paint, float3(0.3, 0.55, 0.15));
	float3 bent = BentBy(grain * 0.012, place, normal);
	OpenSurface surface;
	surface.paint = paint;
	surface.sky = SkyLight.rgb * SkyFrom(normal);
	float3 toLamp = Flash.xyz - place;              // LampPassPixel of terrainshader.fx, into the same light
	surface.sky += LampOnSnow(float3(1.0, 0.9, 0.7) * (Flash.w * saturate(dot(normal, normalize(toLamp))) * saturate(1.0 - dot(toLamp, toLamp) / 25.0)), place);
	surface.sun = SunLight.rgb * (saturate(dot(bent, ToSun.xyz)) * shown * BesideCamera(CloudsOver(place)));
	surface.position = place;
	surface.smooth = normal;
	surface.normal = bent;
	surface.view = -way;
	surface.toSun = ToSun.xyz;
	surface.height = saturate(grain * 1.6 - 0.2);
	surface.drinks = lerp(1.0, 0.6, max(road, wall));
	surface.counts = 1.0;
	surface.open = 0.87 * OpenGround(surface.sky);
	surface.onSnow = surface.sun * GROUND_SNOW_SUN;
	surface.place = drops;
	float covered;
	float3 color = lerp(Haze.rgb, WeatheredOpen(surface, true, covered), exp(-3.0 * at * Haze.w));
	if (WeatherData[22].w > 0.5)                // ThroughAir of openbf2_common.fxh
	{
		float4 mist = MistBefore(place, true);
		color = color * mist.a + mist.rgb;
	}
	return float4(color, 1.0);
}
technique Sky { pass P0 { ZEnable = FALSE; CullMode = NONE; AlphaBlendEnable = FALSE; VertexShader = compile vs_3_0 Corner(); PixelShader = compile ps_3_0 SkyColor(); } }
technique Ground { pass P0 { ZEnable = FALSE; CullMode = NONE; AlphaBlendEnable = FALSE; VertexShader = compile vs_3_0 Corner(); PixelShader = compile ps_3_0 GroundColor(); } }
)";

float ground(void*, float x, float z) { return 0.4f * hill(0, x, z) + 0.45f * std::sin(x * 0.21f) * std::sin(z * 0.17f); }

struct View
{
    const char* name;
    const char* first;                  // the weather since the map began, for `minutes` of it
    float minutes;
    const char* then;                   // and one after it, or 0
    float after;
    float turn, up;                     // degrees
    bool  tracks;
    float lift;                         // metres over the eyes of a man
};
const View kViews[] = {
    { "sec", "clear", 1, 0, 0, 12, -9, false },              { "bruine", "clear", 1, "lightrain", 4, 12, -9, false },
    { "pluie", "clear", 1, "rain", 5, 12, -9, false },       { "orage", "clear", 1, "storm", 6, 12, -9, false },
    { "apres", "rain", 8, "clear", 3, 12, -9, false },       { "seche", "rain", 8, "clear", 7, 12, -9, false },
    { "flaque", "clear", 1, "rain", 6, -22, -24, false },    { "flaque_soleil", "rain", 8, "clear", 1.5f, -22, -14, false },
    { "neige_debut", "clear", 1, "snow", 1.5f, 12, -9, false }, { "neige_peu", "clear", 1, "snow", 3, 12, -9, false },
    { "neige", "clear", 1, "snow", 9, 12, -9, true },        { "neige_soleil", "snow", 12, "clear", 2, 12, -9, true },
    { "neige_bas", "snow", 12, "cloudy", 2, 2, -42, true },  { "neige_bas_soleil", "snow", 12, "clear", 2, 2, -42, true },
    { "traces", "snow", 12, "clear", 2, -20, -26, true },
    { "neige_tir", "clear", 1, "snow", 9, 12, -16, false },
    { "neige_haut", "clear", 1, "blizzard", 9, 12, -25, false, 12 }, { "neige_haut_soleil", "snow", 12, "clear", 2, 12, -25, false, 12 },
    { "brume", "clear", 1, "fog", 0.45f, 12, -3, false },    { "brume_soleil", "clear", 1, "fog", 0.6f, 50, 6, false },
    { "brouillard", "clear", 1, "fog", 3, 12, -3, false },   { "brouillard_dos", "clear", 1, "fog", 3, 192, 0, false },
    { "sable", "clear", 1, "sandstorm", 3, 12, -3, false },
    { "toit", "clear", 1, "fog", 3, 12, -10, false, 15 },    { "helico", "clear", 1, "fog", 3, 12, -20, false, 60 },
    { "avion", "clear", 1, "fog", 0.6f, 12, -14, false, 250 }, { "avion_soleil", "clear", 1, "fog", 3, 54, -8, false, 250 },
    { "avion_carte", "clear", 1, "fog", 3, 35, -20, false, 266 },           // a map with a low sun, where one sees no further than 610 metres
    { "halo", "clear", 1, "fog", 3, 8, 2, false },
    // Into a shed that stands on posts.
    { "hangar_neige", "snow", 12, "clear", 2, -84, -9, false },    { "hangar_debut", "clear", 1, "snow", 3, -84, -9, false },
    { "hangar_pluie", "clear", 1, "rain", 5, -84, -9, false },     { "hangar_apres", "rain", 8, "clear", 3, -84, -9, false },
    // Under a closed cover, into it, out of it on top, and over it.
    { "nuages_sous", "rain", 1, 0, 0, 12, 4, false, 540 },         { "nuages_dans", "rain", 1, 0, 0, 12, 0, false, 700 },
    { "nuages_sortie", "rain", 1, 0, 0, 40, 6, false, 1010 },      { "nuages_dessus", "rain", 1, 0, 0, 12, -9, false, 1120 },
    { "nuages_soleil", "overcast", 1, 0, 0, 54, -6, false, 1200 }, { "nuages_plongee", "rain", 1, 0, 0, 12, -35, false, 1300 },
    { "nuages_bas", "rain", 1, 0, 0, 12, -30, false, 560 },        { "nuages_orage", "storm", 1, 0, 0, 12, 3, false, 440 },
    // Towards the wall of a storm of sand, that comes or that has gone by.
    { "mur_loin", "clear", 1, "sandstorm", 0.27f, 0, 8, false },   { "mur", "clear", 1, "sandstorm", 0.4f, 25, 10, false },
    { "mur_pres", "clear", 1, "sandstorm", 0.46f, 0, 14, false },  { "mur_helico", "clear", 1, "sandstorm", 0.38f, -20, -4, false, 120 },
    { "mur_parti", "sandstorm", 1, "clear", 0.6f, 180, 6, false }, { "sable_haut", "clear", 1, "sandstorm", 3, 12, -14, false, 250 },
};

// The blocks of the scene: three that are solid, a shed with a wall at its back, a house without a door. Their heights are over the ground in the middle.
struct Box { float low[3], high[3]; };
const int kBoxes = 15;                                      // Low and High of the scene
const float kShed[4] = { -22, -6, -10, 6 }, kHouse[4] = { -22, -24, -10, -12 };     // x and z
const Box kScenery[kBoxes] = {
    { { -17, -9, 15 }, { -9, 5.6f, 25 } }, { { 6.5f, -9, 9 }, { 10, 3.05f, 12.5f } }, { { -3, -9, 44 }, { 4, 6.5f, 48 } },
    { { -22, 3.4f, -6 }, { -10, 3.6f, 6 } }, { { -22, -9, -6 }, { -21.8f, 3.5f, 6 } },
    { { -10.3f, -9, -6 }, { -10, 3.5f, -5.7f } }, { { -10.3f, -9, 5.7f }, { -10, 3.5f, 6 } },
    { { -16.3f, -9, -6 }, { -16, 3.5f, -5.7f } }, { { -16.3f, -9, 5.7f }, { -16, 3.5f, 6 } },
    { { -22, 3.4f, -24 }, { -10, 3.6f, -12 } }, { { -22, -9, -24 }, { -21.8f, 3.5f, -12 } }, { { -10.2f, -9, -24 }, { -10, 3.5f, -12 } },
    { { -22, -9, -24 }, { -10, 3.5f, -23.8f } }, { { -22, -9, -12.2f }, { -10, 3.5f, -12 } },
    { { -21.9f, -9, 0.5f }, { -10, 0.4f, 5.9f } },         // half of the shed has a floor, a metre high
};
const int kFaces[36] = { 0,1,3, 0,3,2, 4,6,7, 4,7,5, 0,4,5, 0,5,1, 2,3,7, 2,7,6, 0,2,6, 0,6,4, 1,5,7, 1,7,3 };

// The map of the sun over them, as Geom/SunShadows.cpp has it, and what its shaders have to know.
struct SunMap
{
    IDirect3DTexture9* depth;
    float data[8][4];
};

SunMap sunMapOf(IDirect3DDevice9* d3d, const Box* boxes, int count, const Vec3& sun, const Vec3& eye)
{
    const int side = 1024;
    const float half = 60.0f, deep = 200.0f;
    SunMap map = {};
    IDirect3DSurface9* depth = 0, *colour = 0;
    d3d->CreateTexture(side, side, 1, D3DUSAGE_DEPTHSTENCIL, D3DFMT_D24X8, D3DPOOL_DEFAULT, &map.depth, 0);
    map.depth->GetSurfaceLevel(0, &depth);
    d3d->CreateRenderTarget(side, side, D3DFMT_A8R8G8B8, D3DMULTISAMPLE_NONE, 0, FALSE, &colour, 0);
    const float flat = std::sqrt(sun.x * sun.x + sun.z * sun.z);
    const float right[3] = { sun.z / flat, 0.0f, -sun.x / flat };
    const float up[3] = { -sun.y * sun.x / flat, flat, -sun.y * sun.z / flat };
    const float down[3] = { -sun.x, -sun.y, -sun.z };
    const float* const ways[3] = { right, up, down };
    // SunSpace: a point times these three columns.
    for (int k = 0; k < 3; ++k)
    {
        for (int i = 0; i < 3; ++i)
            map.data[k][i] = ways[k][i];
        map.data[k][3] = -(ways[k][0] * eye.x + ways[k][1] * eye.y + ways[k][2] * eye.z);
    }
    map.data[3][0] = 0.5f / deep;
    map.data[3][1] = 0.5f;
    map.data[3][3] = 1.0f;
    for (int i = 4; i < 7; ++i)
    {
        map.data[i][0] = 0.5f / half;
        map.data[i][1] = -0.5f / half;
        map.data[i][2] = map.data[i][3] = 0.5f + 0.5f / side;
    }
    std::vector<float> corners;
    for (int b = 0; b < count; ++b)
        for (int i = 0; i < 36; ++i)
        {
            const float at[3] = { (kFaces[i] & 1 ? boxes[b].high : boxes[b].low)[0], (kFaces[i] & 2 ? boxes[b].high : boxes[b].low)[1],
                                  (kFaces[i] & 4 ? boxes[b].high : boxes[b].low)[2] };
            for (int k = 0; k < 3; ++k)
            {
                const float along = ways[k][0] * at[0] + ways[k][1] * at[1] + ways[k][2] * at[2] + map.data[k][3];
                corners.push_back(k < 2 ? along / half : 0.5f * along / deep + 0.5f);
            }
        }
    static const float kSame[16] = { 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1 };
    for (int i = 0; i < 3; ++i)
        d3d->SetTransform(i == 0 ? D3DTS_WORLD : i == 1 ? D3DTS_VIEW : D3DTS_PROJECTION, reinterpret_cast<const D3DMATRIX*>(kSame));
    d3d->SetRenderTarget(0, colour);
    d3d->SetDepthStencilSurface(depth);
    d3d->Clear(0, 0, D3DCLEAR_ZBUFFER, 0, 1.0f, 0);
    d3d->SetRenderState(D3DRS_ZENABLE, TRUE);
    d3d->SetRenderState(D3DRS_ZWRITEENABLE, TRUE);
    d3d->SetRenderState(D3DRS_ZFUNC, D3DCMP_LESSEQUAL);
    d3d->SetRenderState(D3DRS_CULLMODE, D3DCULL_NONE);
    d3d->SetRenderState(D3DRS_LIGHTING, FALSE);
    d3d->SetFVF(D3DFVF_XYZ);
    d3d->DrawPrimitiveUP(D3DPT_TRIANGLELIST, count * 12, &corners[0], 12);
    d3d->SetDepthStencilSurface(0);
    depth->Release();
    colour->Release();
    return map;
}

// The map from above that tells what lies under a roof: the walls in its near half and in the one of the level, with what the shaders read it by.
IDirect3DTexture9* roofsOf(IDirect3DDevice9* d3d, const Box* boxes, int count, const fx::Constants& from)
{
    const int side = 2048;
    IDirect3DTexture9* map = 0;
    IDirect3DSurface9* depth = 0, *colour = 0;
    d3d->CreateTexture(2 * side, side, 1, D3DUSAGE_DEPTHSTENCIL, D3DFMT_D24X8, D3DPOOL_DEFAULT, &map, 0);
    map->GetSurfaceLevel(0, &depth);
    d3d->CreateRenderTarget(2 * side, side, D3DFMT_A8R8G8B8, D3DMULTISAMPLE_NONE, 0, FALSE, &colour, 0);
    d3d->SetRenderTarget(0, colour);
    d3d->SetDepthStencilSurface(depth);
    d3d->Clear(0, 0, D3DCLEAR_ZBUFFER, 0, 1.0f, 0);
    d3d->SetRenderState(D3DRS_ZENABLE, TRUE);
    d3d->SetRenderState(D3DRS_ZWRITEENABLE, TRUE);
    d3d->SetRenderState(D3DRS_ZFUNC, D3DCMP_LESSEQUAL);
    d3d->SetRenderState(D3DRS_CULLMODE, D3DCULL_NONE);
    d3d->SetRenderState(D3DRS_LIGHTING, FALSE);
    d3d->SetRenderState(D3DRS_ALPHABLENDENABLE, FALSE);
    d3d->SetVertexShader(0);
    d3d->SetPixelShader(0);
    d3d->SetFVF(D3DFVF_XYZRHW);
    for (int half = 0; half < 2; ++half)
        for (int b = 0; b < count; ++b)
        {
            const float place[4] = { from[0][2 * half], from[0][2 * half + 1], from[1][2 * half], from[1][2 * half + 1] };
            const float y = boxes[b].high[1] * from[2][0] + from[2][1];
            float corners[4][4];
            for (int i = 0; i < 4; ++i)
            {
                corners[i][0] = ((i & 1 ? boxes[b].high : boxes[b].low)[0] * place[0] + place[2]) * 2 * side - 0.5f;
                corners[i][1] = ((i & 2 ? boxes[b].high : boxes[b].low)[2] * place[1] + place[3]) * side - 0.5f;
                corners[i][2] = y;
                corners[i][3] = 1.0f;
            }
            d3d->DrawPrimitiveUP(D3DPT_TRIANGLESTRIP, 2, corners, sizeof(corners[0]));
        }
    d3d->SetRenderState(D3DRS_ZENABLE, FALSE);
    d3d->SetDepthStencilSurface(0);
    depth->Release();
    colour->Release();
    return map;
}

// What ShelterPictures.h looks at from the side: the blocks, and the ground between them.
class Scenery : public geom::shelter::Level
{
public:
    IDirect3DDevice9* d3d;
    std::vector<float> corners;
    int looks;

    Scenery(IDirect3DDevice9* device, const Box* boxes, int count) : d3d(device), looks(0)
    {
        for (int b = 0; b < count; ++b)
            for (int i = 0; i < 36; ++i)
                for (int k = 0; k < 3; ++k)
                    corners.push_back((kFaces[i] & 1 << k ? boxes[b].high : boxes[b].low)[k]);
        static const int kX[6] = { 0, 1, 1, 0, 1, 0 }, kZ[6] = { 0, 0, 1, 0, 1, 1 };
        for (int z = -110; z < 110; z += 2)
            for (int x = -110; x < 110; x += 2)
                for (int i = 0; i < 6; ++i)
                {
                    const float at[2] = { static_cast<float>(x + 2 * kX[i]), static_cast<float>(z + 2 * kZ[i]) };
                    corners.push_back(at[0]);
                    corners.push_back(ground(0, at[0], at[1]));
                    corners.push_back(at[1]);
                }
    }
    float heightAt(float x, float z) { return ground(0, x, z); }
    bool draw(IDirect3DSurface9* colour, IDirect3DSurface9* depth, const Mat4& matrix, const float*, const float*, float)
    {
        static const float kSame[16] = { 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1 };
        ++looks;
        d3d->SetTransform(D3DTS_WORLD, reinterpret_cast<const D3DMATRIX*>(kSame));
        d3d->SetTransform(D3DTS_VIEW, reinterpret_cast<const D3DMATRIX*>(kSame));
        d3d->SetTransform(D3DTS_PROJECTION, reinterpret_cast<const D3DMATRIX*>(matrix.m));
        d3d->SetRenderTarget(0, colour);
        d3d->SetDepthStencilSurface(depth);
        d3d->Clear(0, 0, D3DCLEAR_ZBUFFER, 0, 1.0f, 0);
        d3d->SetRenderState(D3DRS_ZENABLE, TRUE);
        d3d->SetRenderState(D3DRS_ZWRITEENABLE, TRUE);
        d3d->SetRenderState(D3DRS_ZFUNC, D3DCMP_LESSEQUAL);
        d3d->SetRenderState(D3DRS_CULLMODE, D3DCULL_NONE);
        d3d->SetRenderState(D3DRS_LIGHTING, FALSE);
        d3d->SetRenderState(D3DRS_ALPHABLENDENABLE, FALSE);
        d3d->SetVertexShader(0);
        d3d->SetPixelShader(0);
        d3d->SetFVF(D3DFVF_XYZ);
        for (size_t first = 0; first < corners.size() / 9; first += 10000)
            d3d->DrawPrimitiveUP(D3DPT_TRIANGLELIST, static_cast<UINT>((std::min)(static_cast<size_t>(10000), corners.size() / 9 - first)), &corners[9 * first], 12);
        d3d->SetRenderState(D3DRS_ZENABLE, FALSE);
        d3d->SetRenderState(D3DRS_COLORWRITEENABLE, 0);     // what openbf2_suncaster.fx leaves behind
        d3d->SetDepthStencilSurface(0);
        return true;
    }
};

// How much of it comes in beside the roofs: all there is outside, less and less under the shed from its open sides, nothing at its back and
// nothing in the house.
int shelterIsRight(IDirect3DDevice9* d3d)
{
    const int all = geom::clouds::kGroundSide;
    IDirect3DSurface9* read = 0;
    D3DLOCKED_RECT locked;
    if (FAILED(d3d->CreateOffscreenPlainSurface(all, all, D3DFMT_A16B16G16R16F, D3DPOOL_SYSTEMMEM, &read, 0))
        || FAILED(d3d->GetRenderTargetData(geom::clouds::groundSurface(), read)) || FAILED(read->LockRect(&locked, 0, D3DLOCK_READONLY)))
        return 1;
    float place[4];
    geom::shelter::place(place);
    const auto number = [&](float x, float z, int which) {
        const int i = static_cast<int>((x * place[2] + place[0]) * all), j = static_cast<int>((z * place[2] + place[1]) * all);
        const unsigned half = reinterpret_cast<const unsigned short*>(static_cast<const char*>(locked.pBits) + j * locked.Pitch)[4 * i + which];
        const float value = half & 0x7C00u ? std::ldexp(1.0f + (half & 1023u) / 1024.0f, static_cast<int>(half >> 10 & 31u) - 15) : 0.0f;
        return half & 0x8000u ? -value : value;
    };
    const auto carried = [&](float x, float z) { return (std::min)(1.0f, number(x, z, 0)); };
    int wrong = place[3] > -1.0e4f ? 0 : 1;
    const auto check = [&](const char* what, float value, float least, float most) {
        const bool good = value >= least && value <= most;
        wrong += !good;
        std::printf("%-42s %.2f%s\n", what, value, good ? "" : "   WRONG");
    };
    check("in the open", carried(5.0f, -5.0f), 0.99f, 1.0f);
    check("before the shed", carried(kShed[2] + 0.5f, 0.0f), 0.95f, 1.0f);
    check("a step into it", carried(kShed[2] - 0.5f, 0.0f), 0.6f, 0.98f);
    check("two steps", carried(kShed[2] - 1.5f, 0.0f), 0.15f, 0.7f);
    check("in its middle", carried(kShed[2] - 5.0f, 0.0f), 0.0f, 0.01f);
    check("inside at its back", carried(kShed[0] + 0.7f, 0.0f), 0.0f, 0.01f);
    check("outside at its back", carried(kShed[0] - 0.7f, 0.0f), 0.6f, 1.0f);
    float before = 1.0f, rises = 0.0f, most = 0.0f;
    for (float x = kShed[2]; x > kShed[0] + 0.7f; x -= 0.375f)
    {
        rises = (std::max)(rises, carried(x, 0.0f) - before);
        before = carried(x, 0.0f);
    }
    check("nowhere more of it further in", rises, 0.0f, 0.02f);
    for (float x = kHouse[0] + 0.6f; x < kHouse[2] - 0.5f; x += 0.375f)
        for (float z = kHouse[1] + 0.6f; z < kHouse[3] - 0.5f; z += 0.375f)
            most = (std::max)(most, carried(x, z));
    check("anywhere in the house", most, 0.0f, 0.01f);
    check("the ground there", std::fabs(place[3] - 2.5f + number(-16.0f, 0.0f, 1) - ground(0, -16.0f, 0.0f)), 0.0f, 0.1f);
    check("a step into it, on its floor", carried(kShed[2] - 0.5f, 3.0f), 0.6f, 0.98f);
    check("in the middle of the floor", carried(kShed[2] - 6.0f, 2.0f), 0.0f, 0.01f);
    read->UnlockRect();
    read->Release();
    return wrong;
}

// A low plane, so many metres further with each picture: either it gets its maps, or nothing is drawn for them.
int shelterOfAPlane(geom::clouds::Canvas& canvas, Scenery& scenery, float top, float scale, float metres)
{
    const int before = scenery.looks;
    int maps = 0;
    float last = 0.0f, place[4];
    for (int k = 0; k < 200; ++k)
    {
        const Vec3 eye = { 1000.0f + k * metres, 20.0f, 0.0f };
        geom::shelter::advance(canvas, scenery, eye, top, scale);
        geom::shelter::place(place);
        maps += k && place[0] != last;
        last = place[0];
    }
    const int looks = scenery.looks - before;
    const bool good = maps ? looks >= 16 * maps && looks < 16 * (maps + 1) : looks == 0;
    std::printf("%4.1f metres with each picture: %d maps from %d looks%s\n", metres, maps, looks, good ? "" : "   WRONG");
    return !good;
}

class Snow : public geom::tracks::Canvas
{
public:
    IDirect3DDevice9* d3d;
    ID3DXEffect* effect;

    IDirect3DDevice9* device() { return d3d; }
    void begin(IDirect3DSurface9* target)
    {
        d3d->SetDepthStencilSurface(0);
        d3d->SetRenderTarget(0, target);
        d3d->SetRenderState(D3DRS_SCISSORTESTENABLE, TRUE);
    }
    void end() { d3d->SetRenderState(D3DRS_SCISSORTESTENABLE, FALSE); }
    void triangles(const char* technique, const geom::tracks::Corner* corners, int count, float share)
    {
        const D3DXVECTOR4 all(share, share, share, share);
        effect->SetVector("WeatherTrackShare", &all);
        effect->SetTechnique(technique);
        d3d->SetFVF(D3DFVF_XYZ | D3DFVF_TEX2 | D3DFVF_TEXCOORDSIZE4(0) | D3DFVF_TEXCOORDSIZE4(1));
        UINT passes = 0;
        effect->Begin(&passes, 0);
        effect->BeginPass(0);
        d3d->DrawPrimitiveUP(D3DPT_TRIANGLELIST, count / 3, corners, sizeof(corners[0]));
        effect->EndPass();
        effect->End();
        d3d->SetRenderState(D3DRS_BLENDOP, D3DBLENDOP_ADD);
    }
};

void add(weather::Tracks& all, weather::Shape shape, float x, float z, float alongX, float alongZ, float across, float deep, float way)
{
    const weather::Track track = { x, z, alongX, alongZ, across, deep, way, 0.0f, shape };
    all.ring[all.count++ % weather::Tracks::kMost] = track;
}

// Somebody who walks, a car, a tank, a shell, bullets: with the numbers of WeatherTracks.cpp.
void makeTracks(weather::Tracks& all)
{
    for (int i = 0; i < 60; ++i)
    {
        const float turn = 0.35f + 0.25f * std::sin(i * 0.12f), x = std::sin(turn), z = std::cos(turn), side = i % 2 ? 1.0f : -1.0f;
        static float px, pz;
        if (!i)
            px = -0.6f, pz = 0.5f;
        px += 0.72f * x;
        pz += 0.72f * z;
        add(all, weather::Sole, px + 0.105f * side * z, pz - 0.105f * side * x, 0.155f * x, 0.155f * z, 0.062f, 0.8f, side);
    }
    for (int wheel = 0; wheel < 4; ++wheel)
    {
        const bool chain = wheel > 1;
        const float beside = chain ? (wheel == 2 ? -6.4f : -3.6f) : (wheel ? 2.7f : 1.2f);
        float x = beside, z = -6.0f, way = 0.0f;
        for (int i = 0; i < 160; ++i, way += 0.45f)
        {
            const float turn = 0.18f * std::sin(way * 0.09f) + (chain ? -0.12f : 0.1f), dx = 0.45f * std::sin(turn), dz = 0.45f * std::cos(turn);
            add(all, chain ? weather::Chain : weather::Tyre, x + 0.5f * dx, z + 0.5f * dz, 0.5f * dx, 0.5f * dz, chain ? 0.26f : 0.11f, chain ? 1.0f : 0.85f, way);
            x += dx;
            z += dz;
        }
    }
    add(all, weather::Crater, -2.0f, 7.0f, 1.28f, 0.0f, 1.28f, 1.0f, 1.1f);
    add(all, weather::Crater, 4.0f, 15.0f, 0.0f, 2.5f, 2.5f, 1.0f, 4.1f);
    add(all, weather::Belly, 1.6f, 3.4f, 0.4f, 0.38f, 0.27f, 0.55f, 0.0f);
    for (int i = 0; i < 12; ++i)
    {
        const float turn = i * 2.4f, away = 0.13f * std::sqrt(i + 0.5f), reach = 0.05f + 0.004f * (i % 5);
        add(all, weather::Shot, 0.55f + away * std::sin(turn), 2.3f + 2.2f * away * std::cos(turn), reach * std::sin(turn), reach * std::cos(turn), reach, 0.65f, turn);
    }
}

const float kHighest = 120.0f;                              // ground, somewhere on the map

fx::Look lookAt(const weather::Weather& weather, const Vec3& eye, const Vec3& sun, const float fog[3], const float sunColor[3])
{
    fx::Look look = {};
    const weather::State& state = weather.state();
    const float fallen = weather.fallenAt(0.0f, 0.0f);
    const weather::Weather::Place place = { 0.0f, 0.0f, eye.y, eye.y - kHighest };
    look.levels = weather.levelsAt(place);
    look.layer = weather.layerAt(0.0f, 0.0f);
    look.over = weather.over(place);
    look.wet = state.wetBefore + (state.wet - state.wetBefore) * fallen;
    look.cover = state.coverBefore + (state.cover - state.coverBefore) * fallen;
    look.windX = 3.0f;
    look.sun = sun;
    look.field.weather = &weather;
    look.field.half = 1024.0f;
    look.field.drift[0] = 900.0f;
    geom::clouds::place(look.field, look.layer, kHighest, eye.y);
    look.sunLeft = geom::clouds::sunThrough(look.field, eye, sun);
    for (int i = 0; i < 64; ++i)
    {
        const Vec3 place = { (std::fmod(i * 0.754877666f, 1.0f) - 0.5f) * 8000.0f, 0.0f, (std::fmod(i * 0.569840291f, 1.0f) - 0.5f) * 8000.0f };
        look.sunMean += geom::clouds::sunThrough(look.field, place, sun) / 64.0f;
    }
    look.sunInSand = geom::clouds::sunThroughSand(look.levels);
    look.colours = geom::clouds::coloursFor(look.levels, fog, sunColor, look.over);
    std::memcpy(look.haze, look.colours.haze, sizeof(look.haze));
    look.skyShare = 0.45f;
    look.sunShare = 0.55f;
    return look;
}

void bind(IDirect3DDevice9* d3d, DWORD sampler, IDirect3DBaseTexture9* texture, D3DTEXTUREFILTERTYPE between, D3DTEXTUREADDRESS beyond)
{
    d3d->SetTexture(sampler, texture);
    d3d->SetSamplerState(sampler, D3DSAMP_MINFILTER, D3DTEXF_LINEAR);
    d3d->SetSamplerState(sampler, D3DSAMP_MAGFILTER, D3DTEXF_LINEAR);
    d3d->SetSamplerState(sampler, D3DSAMP_MIPFILTER, between);
    d3d->SetSamplerState(sampler, D3DSAMP_ADDRESSU, beyond);
    d3d->SetSamplerState(sampler, D3DSAMP_ADDRESSV, beyond);
}

typedef HRESULT (WINAPI* LoadTexture)(IDirect3DDevice9*, LPCSTR, UINT, UINT, UINT, DWORD, D3DFORMAT, D3DPOOL, DWORD, DWORD, D3DCOLOR, void*, void*,
                                      IDirect3DTexture9**);

// Two texels of one picture after whiten, r g b a of each: is that what they are?
int whitens(const char* what, std::vector<unsigned char> texels, const int (&wanted)[8])
{
    geom::surfaces::whiten(texels, 1.0f);
    for (int i = 0; i < 8; ++i)
        if (std::abs(texels[i] - wanted[i]) > 1)
            return std::printf("FAILED whiten, %s: %d is %d, not %d\n", what, i, texels[i], wanted[i]), 1;
    return 0;
}

// Snow with patches a third darker and with grains of six hundredths: the patches fade, the grains stay.
int keepsGrains()
{
    const int side = 128;
    std::vector<unsigned char> texels(side * side * 4);
    for (int i = 0; i < side * side; ++i)
        texels[4 * i] = texels[4 * i + 1] = texels[4 * i + 2] = static_cast<unsigned char>((i / side < side / 2 ? 120.0f : 80.0f) * ((i % side + i / side) % 2 ? 1.06f : 0.94f) + 0.5f),
        texels[4 * i + 3] = 255;
    geom::surfaces::whiten(texels, 1.0f);
    const auto at = [&](int x, int y) { return static_cast<float>(texels[(y * side + x) * 4 + 1]) + texels[(y * side + x + 1) * 4 + 1]; };
    const auto between = [&](int x, int y) { return std::fabs(static_cast<float>(texels[(y * side + x) * 4 + 1]) - texels[(y * side + x + 1) * 4 + 1]); };
    const float patches = std::fabs(at(40, 32) - at(40, 96)) / (at(40, 32) + at(40, 96)) * 2.0f, grains = between(40, 32) / at(40, 32) * 2.0f;
    if (patches < 0.16f && patches > 0.04f && grains > 0.1f && grains < 0.14f)
        return 0;
    return std::printf("FAILED whiten: patches %.3f (0.04 to 0.16), grains %.3f (0.10 to 0.14)\n", patches, grains), 1;
}

// The engine's own snow, or that of a mod: WEATHER_SNOW="c:/snow.dds 4.5 1", with the metres that it covers and its strength.
IDirect3DTexture9* snowAsked(IDirect3DDevice9* d3d, LoadTexture load, float& metres)
{
    std::stringstream asked(std::getenv("WEATHER_SNOW") ? std::getenv("WEATHER_SNOW") : "");
    std::string file = s_shaders + "/openbf2_snow.dds";
    float strength = 1.0f;
    metres = 3.0f;
    asked >> file >> metres >> strength;
    IDirect3DTexture9* plain = 0;
    D3DSURFACE_DESC desc;
    D3DLOCKED_RECT lock;
    if (FAILED(load(d3d, file.c_str(), 0, 0, 1, 0, D3DFMT_A8R8G8B8, D3DPOOL_SYSTEMMEM, 1, 1, 0, 0, 0, &plain)) || FAILED(plain->GetLevelDesc(0, &desc))
        || desc.Width != desc.Height || FAILED(plain->LockRect(0, &lock, 0, 0)))
        return 0;
    std::vector<unsigned char> texels(static_cast<size_t>(desc.Width) * desc.Width * 4);
    for (size_t i = 0; i < texels.size() / 4; ++i)
    {
        const unsigned char* const from = static_cast<const unsigned char*>(lock.pBits) + i / desc.Width * lock.Pitch + i % desc.Width * 4;
        for (int k = 0; k < 4; ++k)
            texels[4 * i + k] = from[k < 3 ? 2 - k : 3];
    }
    plain->UnlockRect(0);
    plain->Release();
    geom::surfaces::whiten(texels, strength);
    return geom::surfaces::makeSnow(d3d, static_cast<int>(desc.Width), texels);
}

} // namespace

int main(int count, char** words)
{
    if (count < 4)
        return 2;
    s_shaders = words[1];
    const int detail = std::atoi(words[3]);
    fx::Settings settings = { geom::clouds::Full, true, 1.0f, true, detail, 3, detail };
    const geom::clouds::Detail clouds = static_cast<geom::clouds::Detail>(detail - 1);
    settings.clouds = clouds;
    // OPENBF2_BENCH_WIDE=1: as large as a wide screen, for what is seen of a texture from near.
    const bool wide = std::getenv("OPENBF2_BENCH_WIDE") != 0;
    const int width = wide ? 3440 : 1280, height = wide ? 1440 : 536;
    std::string paints;
    int first = 4;
    if (count > 5 && std::strcmp(words[4], "-paints") == 0)
        paints = words[5], first = 6;

    Plain canvas;
    Snow snow;
    canvas.d3d = snow.d3d = card();
    if (!canvas.d3d)
        return 3;
    IDirect3DDevice9* const d3d = canvas.d3d;
    canvas.clouds = compiled(d3d, textOf(s_shaders + "/openbf2_clouds.fx"), "openbf2_clouds.fx");
    snow.effect = compiled(d3d, textOf(s_shaders + "/openbf2_weather.fx"), "openbf2_weather.fx");
    Plain mist = canvas;
    mist.clouds = compiled(d3d, textOf(s_shaders + "/openbf2_air.fx"), "openbf2_air.fx");
    ID3DXEffect* const scene = compiled(d3d, kScene, "the scene");
    static const char* const kPaints[4][2] = { { "Soil", "soil.dds" }, { "Grass", "grass.dds" }, { "Road", "road.dds" }, { "Wall", "wall.dds" } };
    const LoadTexture load = reinterpret_cast<LoadTexture>(GetProcAddress(LoadLibraryA("d3dx9_25.dll"), "D3DXCreateTextureFromFileExA"));
    for (int i = 0; i < 4 && !paints.empty(); ++i)
    {
        IDirect3DTexture9* texture = 0;
        if (FAILED(load(d3d, (paints + "/" + kPaints[i][1]).c_str(), 0, 0, 0, 0, D3DFMT_UNKNOWN, D3DPOOL_DEFAULT, 5, 5, 0, 0, 0, &texture)))      // triangle, mirrored nowhere
            return std::printf("no %s\n", kPaints[i][1]), 6;
        scene->SetTexture(kPaints[i][0], texture);
    }
    IDirect3DTexture9* target = 0;
    IDirect3DSurface9* read = 0;
    d3d->CreateTexture(width, height, 1, D3DUSAGE_RENDERTARGET, D3DFMT_A8R8G8B8, D3DPOOL_DEFAULT, &target, 0);
    target->GetSurfaceLevel(0, &canvas.picture);
    mist.picture = canvas.picture;
    d3d->CreateOffscreenPlainSurface(width, height, D3DFMT_A8R8G8B8, D3DPOOL_SYSTEMMEM, &read, 0);

    weather::Land land;
    land.begin(1024.0f);
    while (!land.step(&ground, 0, 64)) {}
    float snowMetres;
    IDirect3DTexture9* const drops = geom::surfaces::makeDrops(d3d), *const pattern = geom::surfaces::makePattern(d3d), *const flakes = snowAsked(d3d, load, snowMetres);
    geom::clouds::shapes();                         // here and now, not beside the game
    geom::clouds::details();
    if (!geom::clouds::groundReady(d3d, &land) || !geom::clouds::ready(canvas, clouds, true, true) || !drops || !pattern || !flakes)
        return 4;
    IDirect3DTexture9* roofs = 0;

    static weather::Tracks tracks;
    makeTracks(tracks);
    const float fog[3] = { 0.62f, 0.68f, 0.74f }, sunColor[3] = { 1.0f, 0.93f, 0.8f };
    // WEATHER_LIGHT=0.7: a darker map. White comes near to the end of the scale in the light of this one, which hides what is wrong with it.
    const char* const asked = std::getenv("WEATHER_LIGHT");
    const float light = asked ? static_cast<float>(std::atof(asked)) : 1.0f;
    const float ownSky[3] = { 0.55f * light, 0.6f * light, 0.68f * light }, ownSun[3] = { 1.35f * light, 1.25f * light, 1.08f * light };
    const float above[3] = { 0.27f, 0.42f, 0.66f };
    const float length = std::sqrt(0.55f * 0.55f + 0.62f * 0.62f + 0.4f * 0.4f);
    const Vec3 sun = { 0.55f / length, 0.62f / length, 0.4f / length };
    const float foot = ground(0, 0.0f, 0.0f);
    Box boxes[kBoxes];
    D3DXVECTOR4 ends[2][kBoxes];
    for (int b = 0; b < kBoxes; ++b)
    {
        boxes[b] = kScenery[b];
        boxes[b].low[1] += foot;
        boxes[b].high[1] += foot;
        ends[0][b] = D3DXVECTOR4(boxes[b].low[0], boxes[b].low[1], boxes[b].low[2], 0);
        ends[1][b] = D3DXVECTOR4(boxes[b].high[0], boxes[b].high[1], boxes[b].high[2], 0);
    }
    scene->SetVectorArray("Low", ends[0], kBoxes);
    scene->SetVectorArray("High", ends[1], kBoxes);
    const Vec3 middle = { 0.0f, foot, 0.0f };
    const SunMap shadows = sunMapOf(d3d, boxes, kBoxes, sun, middle);
    d3d->SetRenderTarget(0, canvas.picture);
    mist.clouds->SetVectorArray("SunData", reinterpret_cast<const D3DXVECTOR4*>(&shadows.data[0][0]), 8);
    IDirect3DTexture9* large = 0;
    Scenery scenery(d3d, boxes, kBoxes);
    int wrong = whitens("dark and blue", { 40, 60, 90, 255, 60, 90, 135, 255 }, { 192, 192, 192, 85, 216, 216, 216, 170 })
              + keepsGrains() + whitens("grey, and how high it is", { 100, 100, 100, 0, 200, 200, 200, 255 }, { 189, 192, 196, 0, 219, 216, 212, 255 });
    const auto bindMaps = [&]() {
        bind(d3d, 12, roofs, D3DTEXF_NONE, D3DTADDRESS_CLAMP);
        bind(d3d, 11, drops, D3DTEXF_LINEAR, D3DTADDRESS_WRAP);
        bind(d3d, 10, pattern, D3DTEXF_LINEAR, D3DTADDRESS_WRAP);
        bind(d3d, 9, geom::clouds::ground().texture, D3DTEXF_NONE, D3DTADDRESS_CLAMP);
        bind(d3d, 8, flakes, D3DTEXF_LINEAR, D3DTADDRESS_WRAP);
        d3d->SetSamplerState(8, D3DSAMP_MINFILTER, D3DTEXF_ANISOTROPIC);
        d3d->SetSamplerState(8, D3DSAMP_MAXANISOTROPY, 16);
        bind(d3d, 7, geom::tracks::texture(), D3DTEXF_NONE, D3DTADDRESS_WRAP);
        for (DWORD sampler = 13; sampler < 16; ++sampler)
            bind(d3d, sampler, shadows.depth, D3DTEXF_NONE, D3DTADDRESS_CLAMP);
    };
    for (const View& view : kViews)
    {
        bool wanted = count <= first;
        for (int i = first; i < count; ++i)
            wanted = wanted || std::strcmp(words[i], view.name) == 0;
        if (!wanted)
            continue;
        weather::Kind kind = 0;
        weather::kindOf(view.first, kind);
        weather::Weather weather;
        weather.setKinds(kindsAsked());
        weather.begin(weather::Fixed, kind, weather::Climate(), 5);
        for (int i = 0; i < static_cast<int>(view.minutes * 240.0f); ++i)
            weather.advance(0.25);
        if (view.then)
        {
            weather::kindOf(view.then, kind);
            weather.call(kind, 60.0f);
            for (int i = 0; i < static_cast<int>(view.after * 240.0f); ++i)
                weather.advance(0.25);
        }
        const Vec3 eye = { 0.0f, ground(0, 0.0f, 0.0f) + 1.7f + view.lift, 0.0f };
        const bool hazy = std::strcmp(view.name, "avion_carte") == 0, flies = hazy || std::strcmp(view.name, "avion_soleil") == 0;
        const Vec3 low = { 0.527f, 0.368f, 0.766f };
        const Vec3& toLight = hazy ? low : sun;
        fx::Look look = lookAt(weather, eye, toLight, fog, sunColor);
        if (flies)
            look.sunLeft = 1.0f;                            // it comes through a gap in the clouds: the mist is brightest then

        const float turn = (view.turn + (std::strncmp(view.name, "mur", 3) ? 0.0f : weather.state().after.from)) * 3.14159265f / 180.0f, tilt = view.up * 3.14159265f / 180.0f;
        const float forward[3] = { std::sin(turn) * std::cos(tilt), std::sin(tilt), std::cos(turn) * std::cos(tilt) };
        const float half = 0.5f, wide = half * width / height;
        const float right[3] = { std::cos(turn) * wide, 0.0f, -std::sin(turn) * wide };
        const float up[3] = { -std::sin(turn) * std::sin(tilt) * half, std::cos(tilt) * half, -std::cos(turn) * std::sin(tilt) * half };
        const D3DXVECTOR4 rays[3] = { D3DXVECTOR4(right[0], right[1], right[2], 0), D3DXVECTOR4(up[0], up[1], up[2], 0),
                                      D3DXVECTOR4(forward[0], forward[1], forward[2], 0) };

        fx::Scene all = {};
        all.look = &look;
        all.weather = &weather;
        all.half = 1024.0f;
        all.settings = settings;
        all.roofs[0].half = 60.0f;
        all.roofs[1].half = 1024.0f;
        all.roofSide = 2048;
        all.roofScale = 0.001f;
        all.roofTop = 500.0f;
        all.shade = true;
        all.shadeHeight = 5.0f;
        all.snowMetres = snowMetres;
        all.seconds = 37.3;
        all.sea = -100.0f;
        all.skyAbove = above;

        d3d->BeginScene();
        geom::clouds::advance(canvas, look.field, eye, toLight, all.shadeHeight, true);
        if (view.tracks)
            geom::tracks::advance(snow, geom::tracks::Far, tracks, eye);
        else
            geom::tracks::forget();
        geom::tracks::place(all.tracks);
        all.ground = &geom::clouds::ground();
        const weather::Weather::Wall wall = weather.wall();
        float lost = weather::mistIn(look.levels).lost + weather::sandIn(look.levels).lost, most = (std::max)(wall.before, wall.after);
        if (look.layer.lost > 0.0f && eye.y > look.field.base - 300.0f)             // placeMist of WeatherDraw.cpp
        {
            const float away = (std::max)(look.field.base - eye.y, eye.y - look.field.base - look.field.thickness);
            lost += look.layer.lost * (std::max)(0.0f, (std::min)(1.0f, 1.0f - away / 150.0f));
            most = (std::max)(most, look.layer.lost);
        }
        if (!geom::air::ready(d3d, static_cast<geom::air::Detail>(detail), lost, (std::max)(lost, most), all.mist))
            return 7;
        all.eye = eye;
        std::memcpy(all.right, right, sizeof(right));
        std::memcpy(all.up, up, sizeof(up));
        std::memcpy(all.forward, forward, sizeof(forward));
        all.level = land.levelAt(eye.x, eye.z);
        fx::Constants constants;
        if (!roofs)
        {
            fx::fillConstants(all, constants);
            roofs = roofsOf(d3d, boxes, kBoxes, constants);
            wrong += shelterOfAPlane(mist, scenery, all.roofTop, all.roofScale, 2.5f) + shelterOfAPlane(mist, scenery, all.roofTop, all.roofScale, 3.5f);
            for (int k = 0; k < 60; ++k)
                geom::shelter::advance(mist, scenery, middle, all.roofTop, all.roofScale);
            d3d->SetRenderState(D3DRS_COLORWRITEENABLE, 15);
            wrong += shelterIsRight(d3d);
            d3d->SetRenderTarget(0, canvas.picture);
        }
        geom::shelter::place(all.shelter);
        fx::fillConstants(all, constants);
        bindMaps();
        const double blown[3] = { -400.0, 0.0, 0.0 };
        const float warm[3] = { 1.09f, 1.0f, 0.85f };
        // An explosion in the road, a lamp on the one side and a fire on the other.
        const geom::air::Lamp lamps[3] = { { { 1.0f, foot + 1.5f, 24.0f }, 22.0f, { 1.0f, 0.62f, 0.3f } },
                                           { { -6.0f, foot + 4.5f, 14.0f }, 9.0f, { 0.55f, 0.55f, 0.45f } },
                                           { { 14.0f, foot + 0.8f, 30.0f }, 11.0f, { 0.7f, 0.32f, 0.1f } } };
        const int shines = std::strncmp(view.name, "halo", 4) ? 0 : 3;
        const auto drawMist = [&]() { geom::air::draw(mist, all.mist, constants, fx::kConstants, look.field, eye, right, up, forward, blown, warm, lamps, shines); };
        drawMist();
        for (DWORD sampler = 7; sampler < 16; ++sampler)
            d3d->SetTexture(sampler, 0);
        d3d->SetRenderTarget(0, canvas.picture);

        const float cloud = look.levels.cloud, grey = 0.3f * ownSky[0] + 0.55f * ownSky[1] + 0.15f * ownSky[2];
        const float sunny = 0.5f * (0.3f * ownSun[0] + 0.55f * ownSun[1] + 0.15f * ownSun[2]);
        const float strength = geom::clouds::skyGain(look.levels, grey, sunny, look.colours.night);
        const float share = 0.78f * (std::max)(cloud, look.levels.sand), direct = look.sunLeft * look.sunInSand;    // `under` and `lighted` of WeatherFx.cpp
        const float* const light = look.colours.light;
        const float sight = weather::sightIn(look.levels) > 0.0f ? (std::min)(1600.0f, weather::sightIn(look.levels)) : hazy ? 610.0f : 1600.0f;
        const D3DXVECTOR4 eyeOf(eye.x, eye.y, eye.z, paints.empty() ? 0.0f : 1.0f), toSun(toLight.x, toLight.y, toLight.z, 0),
            sky((ownSky[0] + (grey - ownSky[0]) * share) * strength * light[0], (ownSky[1] + (grey - ownSky[1]) * share) * strength * light[1],
                (ownSky[2] + (grey - ownSky[2]) * share) * strength * light[2], 0),
            sunLight(ownSun[0] * direct * light[0], ownSun[1] * direct * light[1], ownSun[2] * direct * light[2], 0), haze(look.haze[0], look.haze[1], look.haze[2], 1.0f / sight);
        constants[29][3] = 1.0f / (0.3f * sky.x + 0.55f * sky.y + 0.15f * sky.z);
        if (hazy)
            constants[23][3] = 0.9f;                        // nearly all its light is the sun's
        scene->SetVector("Eye", &eyeOf);
        const D3DXVECTOR4 flash(0.8f, foot + 1.4f, 4.5f, std::strcmp(view.name, "neige_tir") == 0 ? 0.9f : 0.0f);
        scene->SetVector("Flash", &flash);
        scene->SetVectorArray("Rays", rays, 3);
        scene->SetVector("SkyLight", &sky);
        scene->SetVector("SunLight", &sunLight);
        scene->SetVector("ToSun", &toSun);
        scene->SetVector("Haze", &haze);
        scene->SetFloat("GroundEnds", hazy ? 534.0f : 3000.0f);
        const D3DXVECTOR4 air(look.haze[0], look.haze[1], look.haze[2], 0), seen(1.0f / sight, 0, 0, 1);
        for (ID3DXEffect* const effect : { scene, canvas.clouds })
        {
            effect->SetVector("FogColor", &air);
            effect->SetVector("FogRange", &seen);
        }
        scene->SetVectorArray("WeatherData", reinterpret_cast<const D3DXVECTOR4*>(&constants[0][0]), fx::kConstants);
        canvas.draw(scene, "Sky");
        bindMaps();
        canvas.clouds->SetVectorArray("WeatherData", reinterpret_cast<const D3DXVECTOR4*>(&constants[0][0]), fx::kConstants);
        geom::clouds::drawSky(canvas, look.field, eye, toLight, right, up, forward, look.colours, 0, 0, width, height);
        bindMaps();
        canvas.draw(scene, "Ground");
        const float depths[2] = { 1.0f, 0.0f };
        geom::clouds::drawBelow(canvas, look.field, eye, toLight, right, up, forward, look.colours, 0, 0, width, height, depths);
        for (DWORD sampler = 7; sampler < 16; ++sampler)
            d3d->SetTexture(sampler, 0);
        d3d->EndScene();
        if (!keep(d3d, canvas.picture, read, width, height, std::string(words[2]) + "/" + view.name + ".bmp"))
            return 5;
        std::printf("%-17s cloud %.2f  wet %.2f  snow %.2f  sun %.2f  sight %.0f\n", view.name, cloud, look.wet, look.cover, look.sunLeft,
                    weather::sightAt(look.levels, eye.y - all.level));
        if (flies)
        {
            // Some rows below it: the mist is not looked for further than twenty kilometres away.
            const int horizon = height / 2 + static_cast<int>(std::tan(tilt) / half * 0.5f * height);
            double line = 0.0;
            for (int row = horizon; row < horizon + 16; ++row)
                line = (std::max)(line, lineAt(d3d, canvas.picture, read, width, row, 0));
            std::printf("    a line of %.1f where the mist ends at the horizon\n", line);
            wrong += line > 6.0;
        }
        if (hazy)
        {
            const double arc = arcBelow(d3d, canvas.picture, read, width, height);
            std::printf("    %.1f brighter within a twentieth of the picture where the mist ends in the haze\n", arc);
            wrong += arc > 6.0;
        }
        if (std::getenv("WEATHER_PARTS"))
            std::printf("    snow painted %.2f %.2f %.2f, its light from the sky %.2f %.2f %.2f, the sun %.2f %.2f %.2f\n", constants[31][0], constants[31][1], constants[31][2],
                        constants[29][0], constants[29][1], constants[29][2], sunLight.x, sunLight.y, sunLight.z);
        if (!std::getenv("OPENBF2_BENCH_TIME"))
            continue;
        // What the water and the snow cost on a screen of 3440 x 1440 that shows nothing else: with them, and without.
        float took[2] = {};
        if (!large)
            d3d->CreateTexture(3440, 1440, 1, D3DUSAGE_RENDERTARGET, D3DFMT_A8R8G8B8, D3DPOOL_DEFAULT, &large, 0);
        IDirect3DSurface9* whole = 0;
        large->GetSurfaceLevel(0, &whole);
        IDirect3DQuery9* done = 0;
        d3d->CreateQuery(D3DQUERYTYPE_EVENT, &done);
        const auto finish = [&]() { done->Issue(D3DISSUE_END); while (done->GetData(0, 0, D3DGETDATA_FLUSH) == S_FALSE) {} };
        if (all.mist.mode == 2)
        {
            float best = 1000.0f;
            for (int again = 0; again < 6; ++again)
            {
                d3d->BeginScene();
                bindMaps();
                drawMist();
                finish();
                const auto begun = std::chrono::steady_clock::now();
                for (int i = 0; i < 20; ++i)
                {
                    bindMaps();
                    drawMist();
                }
                finish();
                best = (std::min)(best, std::chrono::duration<float, std::milli>(std::chrono::steady_clock::now() - begun).count() / 20.0f);
                d3d->EndScene();
            }
            std::printf("                  %.3f ms for the mist\n", best);
        }
        for (int off = 0; off < 2; ++off)
        {
            fx::Constants used;
            std::memcpy(used, constants, sizeof(used));
            if (off)
                used[2][3] = 1.0f;
            scene->SetVectorArray("WeatherData", reinterpret_cast<const D3DXVECTOR4*>(&used[0][0]), fx::kConstants);
            float best = 1000.0f;
            for (int again = 0; again < 6; ++again)
            {
                d3d->BeginScene();
                d3d->SetRenderTarget(0, whole);
                bindMaps();
                canvas.draw(scene, "Ground");
                finish();
                const auto begun = std::chrono::steady_clock::now();
                for (int i = 0; i < 20; ++i)
                    canvas.draw(scene, "Ground");
                finish();
                best = (std::min)(best, std::chrono::duration<float, std::milli>(std::chrono::steady_clock::now() - begun).count() / 20.0f);
                d3d->EndScene();
            }
            took[off] = best;
        }
        d3d->SetRenderTarget(0, canvas.picture);
        whole->Release();
        done->Release();
        std::printf("                  %.2f ms on a whole screen, %.2f without water and snow: %.2f\n", took[0], took[1], took[0] - took[1]);
    }
    if (wrong)
        std::printf("%d wrong\n", wrong);
    return wrong ? 8 : 0;
}
