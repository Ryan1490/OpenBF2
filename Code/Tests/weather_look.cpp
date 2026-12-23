// [CHOSEN, not recovered] docs/weather.md: the sky of the weather without the game. Draws its clouds, the shade they cast and the air
// over a bare ground, off the screen, and writes what it sees as bitmaps: for the eye of whoever changes them.
//   weather_look.exe <folder of the shaders> <folder for the pictures> [detail 0-3] [name ...]
// Checks too that the processor and the card agree about how much sun there is, that the sky ends in the colour that the ground fades into,
// that who flies over the clouds sees no line where they end, that no picture is drawn while it is shown, and says what a picture costs.
#define BF2_IMAGE_RENDDX9 1
#include "../BF2/Game/Weather/Weather.cpp"
#include "../BF2/Game/Weather/WeatherFile.cpp"
#include "../BF2/Game/Weather/WeatherLand.cpp"
#include "../BF2/Geom/Weather/CloudField.cpp"
#include "../BF2/Geom/Weather/CloudPictures.cpp"
#include "weather_bench.h"

#include <chrono>

using namespace dice::hfe;
using dice::hfe::geom::clouds::Field;

namespace {

// A sky without clouds and a ground with a few hills, in the light that the weather leaves them.
const char kScene[] = R"(
float4 WeatherRays[3];
float4 Eye;             // w: 1 when the shade is drawn
float4 Sun;
float4 Zenith, Horizon, Haze;   // Haze.w: 1 / the metres of sight
float4 ShadePlace;
texture Shade;
sampler ShadeSampler = sampler_state { Texture = (Shade); MinFilter = LINEAR; MagFilter = LINEAR; AddressU = CLAMP; AddressV = CLAMP; };
struct V { float4 clip : POSITION; float3 way : TEXCOORD0; };
V Corner(float3 corner : POSITION)
{
	V o; o.clip = float4(corner.xy, 0.5, 1.0);
	o.way = WeatherRays[0].xyz * corner.x + WeatherRays[1].xyz * corner.y + WeatherRays[2].xyz;
	return o;
}
)" WEATHER_BENCH_HILL R"(
float4 SkyColor(V i) : COLOR0
{
	float3 way = normalize(i.way);
	float3 color = lerp(Horizon.rgb, Zenith.rgb, pow(saturate(way.y), 0.45));
	float near = saturate(dot(way, Sun.xyz));
	return float4(color + pow(near, 900.0) * 4.0 + pow(near, 12.0) * 0.12, 1.0);
}
float4 GroundColor(V i) : COLOR0
{
	float3 way = normalize(i.way);
	float at = 2.0, hit = 0.0;
	for (int k = 0; k < 200; k++)
	{
		float3 place = Eye.xyz + way * at;
		float above = place.y - Hill(place.xz);
		if (above > 0.0 && hit < 0.5) at += max(above * 0.6, 0.15 + at * 0.012); else hit = 1.0;
	}
	clip(hit - 0.5 - saturate(at - 6000.0));
	float3 place = Eye.xyz + way * at;
	float3 normal = normalize(float3(Hill(place.xz - float2(2, 0)) - Hill(place.xz + float2(2, 0)), 4.0, Hill(place.xz - float2(0, 2)) - Hill(place.xz + float2(0, 2))));
	float shade = Eye.w > 0.5 ? tex2Dlod(ShadeSampler, float4(place.xz * ShadePlace.z + ShadePlace.xy, 0, 0)).r : ShadePlace.w;
	float3 paint = lerp(float3(0.42, 0.38, 0.27), float3(0.27, 0.33, 0.17), saturate(sin(place.x * 0.021) + cos(place.z * 0.017) + 0.5));
	paint *= 0.85 + 0.15 * sin(place.x * 1.7) * sin(place.z * 1.3) * saturate(1.0 - at / 120.0);
	float3 color = paint * (Zenith.www * 1.1 + Horizon.www * saturate(dot(normal, Sun.xyz)) * shade);
	return float4(lerp(Haze.rgb, color, exp(-3.0 * at * Haze.w)), 1.0);
}
technique Sky { pass P0 { ZEnable = FALSE; CullMode = NONE; AlphaBlendEnable = FALSE; VertexShader = compile vs_3_0 Corner(); PixelShader = compile ps_3_0 SkyColor(); } }
technique Ground { pass P0 { ZEnable = FALSE; CullMode = NONE; AlphaBlendEnable = FALSE; VertexShader = compile vs_3_0 Corner(); PixelShader = compile ps_3_0 GroundColor(); } }
)";

float whole(unsigned short half)
{
    const int power = half >> 10 & 31;
    return power ? std::ldexp(1.0f + (half & 1023) / 1024.0f, power - 15) : 0.0f;
}

struct View
{
    const char* name;
    const char* last;                   // the weather it comes from
    const char* kind;
    float change;                       // seconds since the change began, of 100
    float turn, up;                     // degrees: 0 north; upwards
    float flash;
    float over;                         // where the eye is: metres above the top of the clouds; 0: near the ground
};
const View kViews[] = {
    { "clair", "clear", "clear", 100, 60, 12, 0 },            { "nuageux", "clear", "cloudy", 100, 60, 12, 0 },
    { "nuageux_soleil", "clear", "cloudy", 100, 135, 25, 0 }, { "couvert", "clear", "overcast", 100, 60, 12, 0 },
    { "couvert_haut", "clear", "overcast", 100, 60, 45, 0 },  { "pluie", "clear", "rain", 100, 60, 12, 0 },
    { "orage", "clear", "storm", 100, 60, 12, 0 },            { "orage_haut", "clear", "storm", 100, 60, 45, 0 },
    { "orage_eclair", "clear", "storm", 100, 60, 18, 1 },     { "front_vient", "clear", "storm", 38, 0, 15, 0 },
    { "front_passe", "clear", "storm", 62, 0, 15, 0 },        { "front_dos", "clear", "storm", 50, 180, 15, 0 },
    { "neige", "clear", "snow", 100, 60, 12, 0 },             { "blizzard", "clear", "blizzard", 100, 60, 12, 0 },
    { "brouillard", "clear", "fog", 100, 60, 12, 0 },         { "sable", "clear", "sandstorm", 100, 60, 12, 0 },
    { "dedans", "clear", "rain", 100, 270, 0, 0, -220 },      { "sommet", "clear", "rain", 100, 270, 0, 0, -10 },
    { "dessus", "clear", "rain", 100, 270, 0, 0, 40 },        { "dessus_soleil", "clear", "rain", 100, 126, 0, 0, 40 },
    { "haut", "clear", "rain", 100, 270, -8, 0, 250 },        { "tres_haut", "clear", "storm", 100, 60, -8, 0, 700 },
};

// The pixels that are another colour than they were in `before`, which has this picture then.
int apartFrom(std::vector<unsigned char>& before, IDirect3DDevice9* d3d, IDirect3DSurface9* picture, IDirect3DSurface9* read, int width, int height)
{
    std::vector<unsigned char> now(4 * width * height);
    D3DLOCKED_RECT locked;
    if (FAILED(d3d->GetRenderTargetData(picture, read)) || FAILED(read->LockRect(&locked, 0, D3DLOCK_READONLY)))
        return width * height;
    for (int y = 0; y < height; ++y)
        std::memcpy(&now[4 * width * y], static_cast<const char*>(locked.pBits) + y * locked.Pitch, 4 * width);
    read->UnlockRect();
    int apart = 0;
    for (size_t i = 0; i < before.size(); i += 4)
        apart += std::abs(now[i] - before[i]) > 1 || std::abs(now[i + 1] - before[i + 1]) > 1 || std::abs(now[i + 2] - before[i + 2]) > 1;
    before.swap(now);
    return apart;
}

// Each of the pictures is made over many frames: it must not be one of the two that are shown.
bool madeOutOfSight()
{
    for (const geom::clouds::Half& half : geom::clouds::g_state.halves)
        if (half.any && (half.making == half.older || half.making == half.newer))
            return false;
    return true;
}

// The light under a storm of sand: warm on the bluest of maps and as bright as before, with next to none of it straight from the sun.
int lightInSand()
{
    const float blue[3] = { 0.44f, 0.67f, 0.84f }, sun[3] = { 1.0f, 0.95f, 0.85f };
    const auto bright = [](const float* color) { return 0.3f * color[0] + 0.55f * color[1] + 0.15f * color[2]; };
    weather::Levels levels;
    const geom::clouds::Colours clear = geom::clouds::coloursFor(levels, blue, sun, 0.0f);
    int wrong = clear.light[0] != 1.0f || clear.light[1] != 1.0f || clear.light[2] != 1.0f || geom::clouds::sunThroughSand(levels) != 1.0f;
    levels.cloud = 0.4f;
    levels.sand = 1.0f;
    const geom::clouds::Colours dusty = geom::clouds::coloursFor(levels, blue, sun, 0.0f);
    const float through = geom::clouds::sunThroughSand(levels), left = geom::clouds::skyGain(levels, 0.5f, 0.5f, 0.0f) * 0.5f + through * 0.5f;
    wrong += dusty.light[0] < 1.3f * dusty.light[2] || std::fabs(bright(dusty.light) - 1.0f) > 0.02f;
    wrong += through > 0.2f || left < 0.7f || left > 0.9f;
    // A map that gives the light a colour means that one.
    for (float& part : levels.paints[weather::OfLight].color)
        part = 1.0f;
    levels.paints[weather::OfLight].share = 1.0f;
    const geom::clouds::Colours own = geom::clouds::coloursFor(levels, blue, sun, 0.0f);
    wrong += own.light[0] != 1.0f || own.light[1] != 1.0f || own.light[2] != 1.0f;
    std::printf("light in sand   %.2f %.2f %.2f, %.0f%% of the sun, %.0f%% of a clear day%s\n", dusty.light[0], dusty.light[1], dusty.light[2],
                100.0f * through, 100.0f * left, wrong ? "  WRONG" : "");
    return wrong;
}

} // namespace

int main(int count, char** words)
{
    if (count < 3)
        return 2;
    s_shaders = words[1];
    const geom::clouds::Detail detail = static_cast<geom::clouds::Detail>(count > 3 ? std::atoi(words[3]) : 2);
    const int width = 1280, height = 536;           // as wide as 3440 x 1440

    Plain canvas;
    canvas.d3d = card();
    if (!canvas.d3d)
        return 3;
    canvas.clouds = compiled(canvas.d3d, textOf(s_shaders + "/openbf2_clouds.fx"), "openbf2_clouds.fx");
    ID3DXEffect* const scene = compiled(canvas.d3d, kScene, "the scene");
    IDirect3DTexture9* target = 0;
    IDirect3DSurface9* read = 0;
    canvas.d3d->CreateTexture(width, height, 1, D3DUSAGE_RENDERTARGET, D3DFMT_A8R8G8B8, D3DPOOL_DEFAULT, &target, 0);
    target->GetSurfaceLevel(0, &canvas.picture);
    canvas.d3d->CreateOffscreenPlainSurface(width, height, D3DFMT_A8R8G8B8, D3DPOOL_SYSTEMMEM, &read, 0);
    IDirect3DSurface9* dome = 0;
    canvas.d3d->CreateDepthStencilSurface(width, height, D3DFMT_D24S8, D3DMULTISAMPLE_NONE, 0, FALSE, &dome, 0);

    const auto begun = std::chrono::steady_clock::now();
    geom::clouds::shapes();
    geom::clouds::details();
    std::printf("the volumes: %.0f ms\n", std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - begun).count());
    // The hills of the scene, for the hollows between them.
    weather::Land land;
    land.begin(1024.0f);
    while (!land.step(&hill, 0, 64)) {}
    geom::clouds::shapes();                         // here and now, not beside the game
    geom::clouds::details();
    if (!geom::clouds::groundReady(canvas.d3d, &land) || !geom::clouds::ready(canvas, detail, true, false))
        return 4;

    const float fog[3] = { 0.62f, 0.68f, 0.74f }, sunColor[3] = { 1.0f, 0.93f, 0.8f };
    const float length = std::sqrt(0.55f * 0.55f + 0.62f * 0.62f + 0.4f * 0.4f);
    const Vec3 sun = { 0.55f / length, 0.62f / length, -0.4f / length };
    int wrong = lightInSand();
    for (const View& view : kViews)
    {
        bool wanted = count <= 4;
        for (int i = 4; i < count; ++i)
            wanted = wanted || std::strcmp(words[i], view.name) == 0;
        if (!wanted)
            continue;
        weather::Kind last = 0, kind = 0;
        weather::kindOf(view.last, last);
        weather::kindOf(view.kind, kind);
        weather::Weather weather;
        weather.setKinds(kindsAsked());
        weather.begin(weather::Fixed, last, weather::Climate(), 5);
        weather.call(kind, 100.0f);
        for (int i = 0; i < static_cast<int>(view.change * 10.0f) + 5; ++i)
            weather.advance(0.1);
        Vec3 eye = { 40.0f, 32.0f, -30.0f };
        weather::Levels levels = weather.levels();
        Field field;
        field.weather = &weather;
        field.half = 1024.0f;
        field.drift[0] = 900.0f;
        const bool flies = view.over != 0.0f;
        const weather::Layer layer = weather.layerAt(0.0f, 0.0f);
        if (flies)
            eye.y = 120.0f + layer.base + layer.deep + view.over;
        geom::clouds::place(field, layer, 120.0f, eye.y);
        // Up there the weather is another one, as in the game.
        const weather::Weather::Place place = { 0.0f, 0.0f, 0.0f, flies ? eye.y - 120.0f : 0.0f };
        const float below = weather.over(place);
        levels = weather.levelsAt(place);
        const geom::clouds::Colours colours = geom::clouds::coloursFor(levels, fog, sunColor, below);
        geom::clouds::seeFar(field, colours, below);
        if (!geom::clouds::ready(canvas, detail, true, flies))
            return 4;

        // What the engine tells who is among them: weatherfx::fillConstants.
        D3DXVECTOR4 data[32];
        std::memset(data, 0, sizeof(data));
        if (flies)
        {
            data[16] = D3DXVECTOR4(eye.x, eye.y, eye.z, 0.0f);
            data[27] = D3DXVECTOR4(field.base, field.base + field.thickness, layer.lost, 1.0f / field.thickness);
            data[28] = D3DXVECTOR4(colours.within[0], colours.within[1], colours.within[2], 1.0f);
        }
        canvas.clouds->SetVectorArray("WeatherData", data, 32);

        canvas.d3d->BeginScene();
        bool hidden = true;
        if (flies)
        {
            // He falls while they are made part by part, as in the game.
            const float there = eye.y;
            for (int i = 0; i < 90; ++i)
            {
                eye.y = there + 0.8f * (90 - i);
                field.drift[0] += 0.15f;
                geom::clouds::advance(canvas, field, eye, sun, 20.0f, i == 0);
                hidden = hidden && (detail == geom::clouds::Flat || madeOutOfSight());
            }
            eye.y = there;
        }
        geom::clouds::advance(canvas, field, eye, sun, 20.0f, !flies);
        if (!hidden)
        {
            std::printf("%s: a picture is drawn while it is shown\n", view.name);
            ++wrong;
        }
        const float turn = view.turn * 3.14159265f / 180.0f, tilt = view.up * 3.14159265f / 180.0f;
        const float forward[3] = { std::sin(turn) * std::cos(tilt), std::sin(tilt), std::cos(turn) * std::cos(tilt) };
        const float half = 0.62f, wide = half * width / height;     // the angle of the game: tangent of half of it
        const float right[3] = { std::cos(turn) * wide, 0.0f, -std::sin(turn) * wide };
        const float up[3] = { -std::sin(turn) * std::sin(tilt) * half, std::cos(tilt) * half, -std::cos(turn) * std::sin(tilt) * half };
        const D3DXVECTOR4 rays[3] = { D3DXVECTOR4(right[0], right[1], right[2], 0), D3DXVECTOR4(up[0], up[1], up[2], 0),
                                      D3DXVECTOR4(forward[0], forward[1], forward[2], 0) };
        const geom::clouds::Ground& sees = geom::clouds::ground();
        const float* const at = sees.shade;
        IDirect3DTexture9* const shade = at[2] > 0.0f ? sees.texture : 0;
        scene->SetVectorArray("WeatherRays", rays, 3);
        const D3DXVECTOR4 eyeOf(eye.x, eye.y, eye.z, shade ? 1.0f : 0.0f), sunOf(sun.x, sun.y, sun.z, 0),
            zenith(0.27f, 0.42f, 0.66f, 0.62f * (1.0f - 0.25f * levels.storm)), horizon(fog[0], fog[1], fog[2], 1.1f),
            haze(colours.haze[0], colours.haze[1], colours.haze[2], 1.0f / (weather::sightIn(levels) > 0.0f ? (std::min)(1600.0f, weather::sightIn(levels)) : 1600.0f)),
            shadePlace(at[0], at[1], at[2], geom::clouds::sunThrough(field, eye, sun));
        scene->SetVector("Eye", &eyeOf);
        scene->SetVector("Sun", &sunOf);
        scene->SetVector("Zenith", &zenith);
        scene->SetVector("Horizon", &horizon);
        scene->SetVector("Haze", &haze);
        scene->SetVector("ShadePlace", &shadePlace);
        scene->SetTexture("Shade", shade);
        const geom::clouds::Flash flash = { 1500.0f * std::sin(turn + 0.25f), 1500.0f * std::cos(turn + 0.25f), view.flash };
        const auto paint = [&] {
            canvas.draw(scene, "Sky");
            geom::clouds::drawSky(canvas, field, eye, sun, right, up, forward, colours, &flash, view.flash > 0.0f ? 1 : 0, width, height);
            canvas.draw(scene, "Ground");
            const float depths[2] = { 1.0f, -0.1f };
            if (flies)
                geom::clouds::drawBelow(canvas, field, eye, sun, right, up, forward, colours, 0, 0, width, height, depths);
        };
        paint();
        canvas.d3d->EndScene();

        if (!keep(canvas.d3d, canvas.picture, read, width, height, std::string(words[2]) + "/" + view.name + ".bmp"))
            return 5;
        D3DLOCKED_RECT locked;
        if (flies)
        {
            const bool among = view.over < -100.0f;
            const double line = lineAt(canvas.d3d, canvas.picture, read, width, height / 2 + static_cast<int>(std::tan(tilt) / half * 0.5f * height), among ? 0 : fog);
            std::printf("%-15s a line of %.1f %s\n", view.name, line, among ? "where the halves meet" : "at the end of the clouds");
            wrong += line > 6.0;
            // Over the dome of a map as well, which leaves its depth behind: that of SkyDome.fx, when it has no clouds, is closer than those that
            // are a hundred metres away.
            std::vector<unsigned char> open;
            apartFrom(open, canvas.d3d, canvas.picture, read, width, height);
            canvas.d3d->SetDepthStencilSurface(dome);
            canvas.d3d->Clear(0, 0, D3DCLEAR_ZBUFFER | D3DCLEAR_STENCIL, 0, 0.999f, 128);
            canvas.marked = true;
            canvas.d3d->BeginScene();
            paint();
            canvas.d3d->EndScene();
            canvas.marked = false;
            canvas.d3d->SetDepthStencilSurface(0);
            if (const int apart = apartFrom(open, canvas.d3d, canvas.picture, read, width, height))
            {
                std::printf("%-15s the dome of the sky hides %d pixels of them\n", view.name, apart);
                ++wrong;
            }
            continue;
        }

        // Over a level whose sky and fog have the yellow of a desert, right above the horizon and away from the sun.
        const float desert[3] = { 0.64f, 0.53f, 0.34f };
        const geom::clouds::Colours there = geom::clouds::coloursFor(levels, desert, sunColor, 0.0f);
        const float ahead[3] = { -0.8f, 0.0f, 0.6f }, aside[3] = { 0.6f * wide, 0.0f, 0.8f * wide }, over[3] = { 0.0f, half, 0.0f };
        const D3DXVECTOR4 level[3] = { D3DXVECTOR4(aside[0], 0, aside[2], 0), D3DXVECTOR4(0, half, 0, 0), D3DXVECTOR4(ahead[0], 0, ahead[2], 0) },
            one(desert[0], desert[1], desert[2], 1.0f);
        canvas.d3d->BeginScene();
        scene->SetVectorArray("WeatherRays", level, 3);
        scene->SetVector("Zenith", &one);
        scene->SetVector("Horizon", &one);
        canvas.draw(scene, "Sky");
        geom::clouds::drawSky(canvas, field, eye, sun, aside, over, ahead, there, 0, 0, width, height);
        canvas.d3d->EndScene();
        double off[3] = { 0.0, 0.0, 0.0 };
        if (FAILED(canvas.d3d->GetRenderTargetData(canvas.picture, read)) || FAILED(read->LockRect(&locked, 0, D3DLOCK_READONLY)))
            return 5;
        const unsigned char* const row = static_cast<const unsigned char*>(locked.pBits) + (height / 2 - 2) * locked.Pitch;
        for (int x = 0; x < width; ++x)
            for (int k = 0; k < 3; ++k)
                off[k] += (row[4 * x + 2 - k] - 255.0 * there.haze[k]) / width;
        read->UnlockRect();
        if (std::fabs(off[0]) > 4.0 || std::fabs(off[1]) > 4.0 || std::fabs(off[2]) > 4.0)
        {
            std::printf("%s: the sky ends %.1f %.1f %.1f beside what the ground fades into\n", view.name, off[0], off[1], off[2]);
            ++wrong;
        }

        // The processor's answer against the card's, over the ground that the shade covers.
        double mean = 0.0, apart = 0.0, most = 0.0;
        if (shade)
        {
            D3DSURFACE_DESC desc;
            shade->GetLevelDesc(0, &desc);
            IDirect3DSurface9* from = 0;
            IDirect3DSurface9* to = 0;
            shade->GetSurfaceLevel(0, &from);
            canvas.d3d->CreateOffscreenPlainSurface(desc.Width, desc.Height, desc.Format, D3DPOOL_SYSTEMMEM, &to, 0);
            canvas.d3d->GetRenderTargetData(from, to);
            to->LockRect(&locked, 0, D3DLOCK_READONLY);
            const float all = static_cast<float>(desc.Width);
            const int first = static_cast<int>((sees.middle[0] - sees.half) * all + 0.5f), side = static_cast<int>(2.0f * sees.half * all + 0.5f), apartBy = side / 24;
            int points = 0;
            const auto texel = [&](int x, int y, int channel) {
                return whole(reinterpret_cast<const unsigned short*>(static_cast<const char*>(locked.pBits) + y * locked.Pitch)[4 * x + channel]);
            };
            for (int y = apartBy / 2; y < side; y += apartBy)
                for (int x = first + apartBy / 2; x < first + side; x += apartBy, ++points)
                {
                    const Vec3 place = { ((x + 0.5f) / all - at[0]) / at[2], 20.0f, ((y + 0.5f) / all - at[1]) / at[2] };
                    const double card = texel(x, y, 0), own = geom::clouds::sunThrough(field, place, sun);
                    mean += card;
                    apart += std::fabs(card - own);
                    most = (std::max)(most, std::fabs(card - own));
                }
            // And what the level is like, in the same texture.
            for (int y = 40; y < weather::kLandSide; y += 97)
                for (int x = 40; x < weather::kLandSide; x += 97)
                {
                    const float u = ((x + 0.5f) / all - 1.0f / 3.0f) / sees.land, v = ((y + 0.5f) / all - 1.0f / 3.0f) / sees.land;
                    if (std::fabs(texel(x, y, 0) - land.hollowAt(u, v)) > 0.002f || std::fabs(std::fabs(land.levelAt(u, v)) - texel(x, y, 1)) > 0.1f)
                    {
                        std::printf("the level at %.0f %.0f: %.3f %.2f instead of %.3f %.2f\n", u, v, texel(x, y, 0), texel(x, y, 1), land.hollowAt(u, v), land.levelAt(u, v));
                        ++wrong;
                    }
                }
            to->UnlockRect();
            mean /= points;
            apart /= points;
            from->Release();
            to->Release();
        }
        std::printf("%-15s cloud %.2f storm %.2f  sun %.2f, processor and card %.3f apart, %.2f at most\n", view.name, levels.cloud, levels.storm,
                    mean, apart, most);
        wrong += apart > 0.06;
    }

    // What one picture costs: many of them, until the card has done them all.
    if (count <= 4)
    {
        weather::Weather weather;
        weather.begin(weather::Fixed, weather::Storm, weather::Climate(), 5);
        Field field;
        field.weather = &weather;
        field.half = 1024.0f;
        const Vec3 eye = { 40.0f, 32.0f, -30.0f };
        geom::clouds::place(field, weather.layerAt(0.0f, 0.0f), 120.0f, eye.y);
        IDirect3DQuery9* done = 0;
        canvas.d3d->CreateQuery(D3DQUERYTYPE_EVENT, &done);
        const auto wait = [&]() {
            done->Issue(D3DISSUE_END);
            while (done->GetData(0, 0, D3DGETDATA_FLUSH) == S_FALSE) {}
        };
        wait();
        const auto start = std::chrono::steady_clock::now();
        const int pictures = 128;
        for (int i = 0; i < pictures; ++i)
        {
            field.drift[0] += 0.2f;
            canvas.d3d->BeginScene();
            geom::clouds::advance(canvas, field, eye, sun, 20.0f, false);
            canvas.d3d->EndScene();
            wait();
        }
        std::printf("detail %d: %.3f ms a picture without the sky itself\n", static_cast<int>(detail),
                    std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count() / pictures);
    }
    geom::clouds::release();
    std::printf(wrong ? "%d wrong\n" : "all right\n", wrong);
    return wrong ? 1 : 0;
}
