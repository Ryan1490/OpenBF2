// [CHOSEN, not recovered] docs/weather.md: the sky of the weather without the game. Draws its clouds, the shade they cast and the air
// over a bare ground, off the screen, and writes what it sees as bitmaps: for the eye of whoever changes them.
//   weather_look.exe <folder of the shaders> <folder for the pictures> [detail 0-3] [name ...]
// Checks too that the processor and the card agree about how much sun there is, and says what a picture costs.
#define BF2_IMAGE_RENDDX9 1
#include "../BF2/Game/Weather/Weather.cpp"
#include "../BF2/Geom/Weather/CloudField.cpp"
#include "../BF2/Geom/Weather/CloudPictures.cpp"

#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <sstream>
#include <string>

using namespace dice::hfe;
using dice::hfe::geom::clouds::Field;

namespace {

typedef HRESULT (WINAPI* CreateEffect)(IDirect3DDevice9*, LPCVOID, UINT, const D3DXMACRO*, ID3DXInclude*, DWORD, void*, ID3DXEffect**, ID3DXBuffer**);
std::string s_shaders;

std::string textOf(const std::string& path)
{
    std::ifstream file(path.c_str(), std::ios::binary);
    std::stringstream text;
    text << file.rdbuf();
    return text.str();
}

class Files : public ID3DXInclude
{
public:
    HRESULT STDMETHODCALLTYPE Open(D3DXINCLUDE_TYPE, LPCSTR name, LPCVOID, LPCVOID* data, UINT* bytes)
    {
        const std::string text = textOf(s_shaders + "/" + std::string(name).substr(std::string(name).find_last_of('/') + 1));
        char* const copy = static_cast<char*>(std::malloc(text.size() + 1));
        std::memcpy(copy, text.c_str(), text.size() + 1);
        *data = copy;
        *bytes = static_cast<UINT>(text.size());
        return text.empty() ? E_FAIL : S_OK;
    }
    HRESULT STDMETHODCALLTYPE Close(LPCVOID data)
    {
        std::free(const_cast<void*>(data));
        return S_OK;
    }
};

ID3DXEffect* compiled(IDirect3DDevice9* device, const std::string& source, const char* what)
{
    static const D3DXMACRO macros[] = { { "OPENBF2_LOG_DEPTH", "1" }, { "OPENBF2_THERMAL", "0" }, { "FILTER_TRN_DIFF_MIN", "ANISOTROPIC" },
                                        { "FILTER_TRN_DIFF_MAG", "LINEAR" }, { "HIGHTERRAIN", "1" }, { "MIDTERRAIN", "0" }, { 0, 0 } };
    static const CreateEffect create = reinterpret_cast<CreateEffect>(GetProcAddress(LoadLibraryA("d3dx9_25.dll"), "D3DXCreateEffect"));
    Files files;
    ID3DXEffect* effect = 0;
    ID3DXBuffer* errors = 0;
    const HRESULT made = create ? create(device, source.c_str(), static_cast<UINT>(source.size()), macros, &files, 0x120, 0, &effect, &errors) : E_FAIL;
    if (FAILED(made))
    {
        std::printf("%s: 0x%08lX %s\n", what, static_cast<unsigned long>(made),
                    errors ? static_cast<const char*>(errors->GetBufferPointer()) : create ? "" : "no compiler");
        std::exit(1);
    }
    return effect;
}

class Plain : public geom::clouds::Canvas
{
public:
    IDirect3DDevice9*  d3d;
    ID3DXEffect*       clouds;
    IDirect3DSurface9* picture;

    IDirect3DDevice9* device() { return d3d; }
    ID3DXEffect* effect() { return clouds; }
    void begin() { d3d->SetDepthStencilSurface(0); }
    void end() { d3d->SetRenderTarget(0, picture); }
    void target(IDirect3DSurface9* surface) { d3d->SetRenderTarget(0, surface); }
    void square(const char* technique) { draw(clouds, technique); }
    void draw(ID3DXEffect* effect, const char* technique)
    {
        static const float kCorners[4][3] = { { -1, 1, 0 }, { 1, 1, 0 }, { -1, -1, 0 }, { 1, -1, 0 } };
        d3d->SetFVF(D3DFVF_XYZ);
        effect->SetTechnique(technique);
        UINT passes = 0;
        effect->Begin(&passes, 0);
        effect->BeginPass(0);
        d3d->SetRenderState(D3DRS_STENCILENABLE, FALSE);        // no sky of a map has been marked here
        d3d->DrawPrimitiveUP(D3DPT_TRIANGLESTRIP, 2, kCorners, sizeof(kCorners[0]));
        effect->EndPass();
        effect->End();
    }
};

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
float Hill(float2 at) { return 18.0 * sin(at.x * 0.011 + 1.0) * cos(at.y * 0.009) + 45.0 * saturate(length(at) / 900.0 - 0.5) * (1.0 + sin(at.x * 0.004) * cos(at.y * 0.0053)); }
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

struct View
{
    const char* name;
    const char* last;                   // the weather it comes from
    const char* kind;
    float change;                       // seconds since the change began, of 100
    float turn, up;                     // degrees: 0 north; upwards
    float flash;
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
};

} // namespace

int main(int count, char** words)
{
    if (count < 3)
        return 2;
    s_shaders = words[1];
    const geom::clouds::Detail detail = static_cast<geom::clouds::Detail>(count > 3 ? std::atoi(words[3]) : 2);
    const int width = 1280, height = 536;           // as wide as 3440 x 1440

    const HWND window = CreateWindowA("STATIC", "weather_look", WS_POPUP, 0, 0, 16, 16, 0, 0, 0, 0);
    // The extended interface: it does not mind a game that has the whole screen.
    IDirect3D9Ex* d3d9 = 0;
    Direct3DCreate9Ex(D3D_SDK_VERSION, &d3d9);
    D3DPRESENT_PARAMETERS how = {};
    how.Windowed = TRUE;
    how.SwapEffect = D3DSWAPEFFECT_DISCARD;
    how.hDeviceWindow = window;
    Plain canvas;
    how.BackBufferWidth = how.BackBufferHeight = 16;
    how.BackBufferFormat = D3DFMT_X8R8G8B8;
    IDirect3DDevice9Ex* device = 0;
    const HRESULT made = d3d9 ? d3d9->CreateDeviceEx(0, D3DDEVTYPE_HAL, window, D3DCREATE_HARDWARE_VERTEXPROCESSING, &how, 0, &device) : E_FAIL;
    canvas.d3d = device;
    if (FAILED(made))
    {
        std::printf("no graphics card: 0x%08lX\n", static_cast<unsigned long>(made));
        return 3;
    }
    canvas.clouds = compiled(canvas.d3d, textOf(s_shaders + "/openbf2_clouds.fx"), "openbf2_clouds.fx");
    ID3DXEffect* const scene = compiled(canvas.d3d, kScene, "the scene");
    IDirect3DTexture9* target = 0;
    IDirect3DSurface9* read = 0;
    canvas.d3d->CreateTexture(width, height, 1, D3DUSAGE_RENDERTARGET, D3DFMT_A8R8G8B8, D3DPOOL_DEFAULT, &target, 0);
    target->GetSurfaceLevel(0, &canvas.picture);
    canvas.d3d->CreateOffscreenPlainSurface(width, height, D3DFMT_A8R8G8B8, D3DPOOL_SYSTEMMEM, &read, 0);

    const auto begun = std::chrono::steady_clock::now();
    geom::clouds::shapes();
    geom::clouds::details();
    std::printf("the volumes: %.0f ms\n", std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - begun).count());
    if (!geom::clouds::ready(canvas, detail, true))
        return 4;

    const float fog[3] = { 0.62f, 0.68f, 0.74f }, sunColor[3] = { 1.0f, 0.93f, 0.8f }, tint[4] = { 0, 0, 0, 0 };
    const float length = std::sqrt(0.55f * 0.55f + 0.62f * 0.62f + 0.4f * 0.4f);
    const Vec3 sun = { 0.55f / length, 0.62f / length, -0.4f / length };
    int wrong = 0;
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
        weather.begin(weather::Fixed, last, weather::Climate(), 5);
        weather.call(kind, 100.0f);
        for (int i = 0; i < static_cast<int>(view.change * 10.0f) + 5; ++i)
            weather.advance(0.1);
        const Vec3 eye = { 40.0f, 32.0f, -30.0f };
        const weather::Levels levels = weather.levels();
        Field field;
        field.weather = &weather;
        field.half = 1024.0f;
        field.drift[0] = 900.0f;
        geom::clouds::place(field, levels, 120.0f, eye.y);
        const geom::clouds::Colours colours = geom::clouds::coloursFor(levels, fog, sunColor, tint);

        canvas.d3d->BeginScene();
        geom::clouds::advance(canvas, field, eye, sun, 20.0f, true);
        const float turn = view.turn * 3.14159265f / 180.0f, tilt = view.up * 3.14159265f / 180.0f;
        const float forward[3] = { std::sin(turn) * std::cos(tilt), std::sin(tilt), std::cos(turn) * std::cos(tilt) };
        const float half = 0.62f, wide = half * width / height;     // the angle of the game: tangent of half of it
        const float right[3] = { std::cos(turn) * wide, 0.0f, -std::sin(turn) * wide };
        const float up[3] = { -std::sin(turn) * std::sin(tilt) * half, std::cos(tilt) * half, -std::cos(turn) * std::sin(tilt) * half };
        const D3DXVECTOR4 rays[3] = { D3DXVECTOR4(right[0], right[1], right[2], 0), D3DXVECTOR4(up[0], up[1], up[2], 0),
                                      D3DXVECTOR4(forward[0], forward[1], forward[2], 0) };
        float at[3];
        IDirect3DTexture9* const shade = geom::clouds::shade(at);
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
        canvas.draw(scene, "Sky");
        const geom::clouds::Flash flash = { 1500.0f * std::sin(turn + 0.25f), 1500.0f * std::cos(turn + 0.25f), view.flash };
        geom::clouds::drawSky(canvas, field, eye, sun, right, up, forward, colours, &flash, view.flash > 0.0f ? 1 : 0, width, height);
        canvas.draw(scene, "Ground");
        canvas.d3d->EndScene();

        if (FAILED(canvas.d3d->GetRenderTargetData(canvas.picture, read)))
            return 5;
        D3DLOCKED_RECT locked;
        read->LockRect(&locked, 0, D3DLOCK_READONLY);
        BITMAPFILEHEADER file = {};
        BITMAPINFOHEADER info = {};
        file.bfType = 0x4D42;
        file.bfOffBits = sizeof(file) + sizeof(info);
        file.bfSize = file.bfOffBits + width * height * 4;
        info.biSize = sizeof(info);
        info.biWidth = width;
        info.biHeight = -height;
        info.biPlanes = 1;
        info.biBitCount = 32;
        std::ofstream out((std::string(words[2]) + "/" + view.name + ".bmp").c_str(), std::ios::binary);
        out.write(reinterpret_cast<const char*>(&file), sizeof(file));
        out.write(reinterpret_cast<const char*>(&info), sizeof(info));
        for (int y = 0; y < height; ++y)
            out.write(static_cast<const char*>(locked.pBits) + y * locked.Pitch, width * 4);
        read->UnlockRect();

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
            const int side = static_cast<int>(desc.Width), apartBy = side / 24;
            int points = 0;
            for (int y = apartBy / 2; y < side; y += apartBy)
                for (int x = apartBy / 2; x < side; x += apartBy, ++points)
                {
                    const DWORD texel = reinterpret_cast<const DWORD*>(static_cast<const char*>(locked.pBits) + y * locked.Pitch)[x];
                    const Vec3 place = { ((x + 0.5f) / side - at[0]) / at[2], 20.0f, ((y + 0.5f) / side - at[1]) / at[2] };
                    const double card = (texel >> 16 & 255) / 255.0, own = geom::clouds::sunThrough(field, place, sun);
                    mean += card;
                    apart += std::fabs(card - own);
                    most = (std::max)(most, std::fabs(card - own));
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
        geom::clouds::place(field, weather.levels(), 120.0f, eye.y);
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
