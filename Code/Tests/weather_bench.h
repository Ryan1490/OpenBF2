// [CHOSEN, not recovered] docs/weather.md: what the pictures of the weather outside the game share (weather_look.cpp, weather_ground.cpp):
// a card without a window, the engine's shaders, a way to draw with them, a bitmap.

#ifndef TESTS_WEATHER_BENCH_H
#define TESTS_WEATHER_BENCH_H

#include "../BF2/RendDX9/EngineShaderCompiler.h"
#include "../BF2/Geom/Weather/CloudPictures.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>

using namespace dice::hfe;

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

// The kinds of weather as a map sets them, all of them but the clear one: WEATHER_PARTS="hazeColor 0.7/0.5/0.3;brightness 1.3".
weather::Kinds kindsAsked()
{
    weather::Kinds kinds;
    std::stringstream parts(std::getenv("WEATHER_PARTS") ? std::getenv("WEATHER_PARTS") : "");
    for (std::string line; std::getline(parts, line, ';');)
    {
        std::string part, value, trouble;
        std::stringstream(line) >> part >> value;
        for (weather::Kind kind = 1; kind < kinds.size(); ++kind)
        {
            weather::Levels levels = kinds.levelsOf(kind);
            weather::Kind same = 0;
            if (weather::setPart(levels, part, value, trouble))
                kinds.set(kinds.nameOf(kind), levels, same);
        }
        if (!trouble.empty())
            std::printf("%s: %s\n", line.c_str(), trouble.c_str());
    }
    return kinds;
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

// As RendDX9/Effect.cpp makes the effects that have no permutation file.
ID3DXEffect* compiled(IDirect3DDevice9* device, const std::string& source, const char* what)
{
    static const D3DXMACRO macros[] = { { "OPENBF2_LOG_DEPTH", "1" }, { "OPENBF2_THERMAL", "0" }, { "FILTER_TRN_DIFF_MIN", "ANISOTROPIC" },
                                        { "FILTER_TRN_DIFF_MAG", "LINEAR" }, { "HIGHTERRAIN", "1" }, { "MIDTERRAIN", "0" }, { 0, 0 } };
    static const CreateEffect create = reinterpret_cast<CreateEffect>(GetProcAddress(LoadLibraryA("d3dx9_25.dll"), "D3DXCreateEffect"));
    Files files;
    ID3DXEffect* effect = 0;
    ID3DXBuffer* errors = 0;
    ID3DXBuffer* const code = dx9rend::engineshader::compile(source.c_str(), source.size(), macros, &files, 0x120, &errors);
    if (errors)
    {
        std::printf("%s: %s\n", what, static_cast<const char*>(errors->GetBufferPointer()));
        errors->Release();
        errors = 0;
    }
    HRESULT made = E_FAIL;
    if (create && code)
        made = create(device, code->GetBufferPointer(), code->GetBufferSize(), 0, 0, 0x120, 0, &effect, 0);
    if (create && FAILED(made))
        made = create(device, source.c_str(), static_cast<UINT>(source.size()), macros, &files, 0x120, 0, &effect, &errors);
    if (code)
        code->Release();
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
    bool               marked;          // the depth buffer has the mark of a sky in it

    Plain() : d3d(0), clouds(0), picture(0), marked(false) {}
    IDirect3DDevice9* device() { return d3d; }
    ID3DXEffect* effect() { return clouds; }
    void begin() { d3d->SetDepthStencilSurface(0); }
    void end() { d3d->SetRenderTarget(0, picture); }
    void target(IDirect3DSurface9* surface)
    {
        if (surface == geom::clouds::groundSurface())
            d3d->SetTexture(9, 0);                              // nothing reads it while it is drawn
        d3d->SetRenderTarget(0, surface);
    }
    void square(const char* technique) { draw(clouds, technique); }
    void draw(ID3DXEffect* effect, const char* technique)
    {
        static const float kCorners[4][3] = { { -1, 1, 0 }, { 1, 1, 0 }, { -1, -1, 0 }, { 1, -1, 0 } };
        d3d->SetFVF(D3DFVF_XYZ);
        effect->SetTechnique(technique);
        UINT passes = 0;
        effect->Begin(&passes, 0);
        effect->BeginPass(0);
        if (!marked)
            d3d->SetRenderState(D3DRS_STENCILENABLE, FALSE);
        d3d->DrawPrimitiveUP(D3DPT_TRIANGLESTRIP, 2, kCorners, sizeof(kCorners[0]));
        effect->EndPass();
        effect->End();
    }
};

IDirect3DDevice9* card()
{
    const HWND window = CreateWindowA("STATIC", "weather", WS_POPUP, 0, 0, 16, 16, 0, 0, 0, 0);
    // The extended interface: it does not mind a game that has the whole screen.
    IDirect3D9Ex* d3d9 = 0;
    Direct3DCreate9Ex(D3D_SDK_VERSION, &d3d9);
    D3DPRESENT_PARAMETERS how = {};
    how.Windowed = TRUE;
    how.SwapEffect = D3DSWAPEFFECT_DISCARD;
    how.hDeviceWindow = window;
    how.BackBufferWidth = how.BackBufferHeight = 16;
    how.BackBufferFormat = D3DFMT_X8R8G8B8;
    IDirect3DDevice9Ex* device = 0;
    const HRESULT made = d3d9 ? d3d9->CreateDeviceEx(0, D3DDEVTYPE_HAL, window, D3DCREATE_HARDWARE_VERTEXPROCESSING, &how, 0, &device) : E_FAIL;
    if (FAILED(made))
        std::printf("no graphics card: 0x%08lX\n", static_cast<unsigned long>(made));
    return device;
}

bool keep(IDirect3DDevice9* d3d, IDirect3DSurface9* picture, IDirect3DSurface9* read, int width, int height, const std::string& path)
{
    D3DLOCKED_RECT locked;
    if (FAILED(d3d->GetRenderTargetData(picture, read)) || FAILED(read->LockRect(&locked, 0, D3DLOCK_READONLY)))
        return false;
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
    std::ofstream out(path.c_str(), std::ios::binary);
    out.write(reinterpret_cast<const char*>(&file), sizeof(file));
    out.write(reinterpret_cast<const char*>(&info), sizeof(info));
    for (int y = 0; y < height; ++y)
        out.write(static_cast<const char*>(locked.pBits) + y * locked.Pitch, width * 4);
    read->UnlockRect();
    return out.good();
}

// The hills of the scenes, for the processor and for the card.
float hill(void*, float x, float z)     // Hill of the scene
{
    const float far1 = (std::min)(1.0f, (std::max)(0.0f, std::sqrt(x * x + z * z) / 900.0f - 0.5f));
    return 18.0f * std::sin(x * 0.011f + 1.0f) * std::cos(z * 0.009f) + 45.0f * far1 * (1.0f + std::sin(x * 0.004f) * std::cos(z * 0.0053f));
}
#define WEATHER_BENCH_HILL "float Hill(float2 at) { return 18.0 * sin(at.x * 0.011 + 1.0) * cos(at.y * 0.009) + 45.0 * saturate(length(at) / 900.0 - 0.5) * (1.0 + sin(at.x * 0.004) * cos(at.y * 0.0053)); }\n"

// By how much, of 255, the middle of a picture is ever brighter on the whole than a twentieth of its height above.
double arcBelow(IDirect3DDevice9* d3d, IDirect3DSurface9* picture, IDirect3DSurface9* read, int width, int height)
{
    D3DLOCKED_RECT locked;
    if (FAILED(d3d->GetRenderTargetData(picture, read)) || FAILED(read->LockRect(&locked, 0, D3DLOCK_READONLY)))
        return 999.0;
    std::vector<double> rows(height, 0.0);
    for (int row = 0; row < height; ++row)
        for (int x = 3 * width / 8; x < 5 * width / 8; ++x)
        {
            const unsigned char* const texel = static_cast<const unsigned char*>(locked.pBits) + row * locked.Pitch + 4 * x;
            rows[row] += (0.15 * texel[0] + 0.55 * texel[1] + 0.3 * texel[2]) / (width / 4);
        }
    read->UnlockRect();
    double most = 0.0;
    for (int row = 0; row + height / 20 < height; ++row)
        most = (std::max)(most, rows[row + height / 20] - rows[row]);
    return most;
}

// The horizon of who flies, in the row `horizon`: what lies on either side of it, against `ends`, or the one side against the other, and the
// two rows between them. In sixteenths of the picture, the worst of them or the middle one: some of a view over the clouds may lie behind
// one that is close.
double lineAt(IDirect3DDevice9* d3d, IDirect3DSurface9* picture, IDirect3DSurface9* read, int width, int horizon, const float* ends)
{
    D3DLOCKED_RECT locked;
    if (FAILED(d3d->GetRenderTargetData(picture, read)) || FAILED(read->LockRect(&locked, 0, D3DLOCK_READONLY)))
        return 999.0;
    std::vector<double> pieces;
    const int piece = width / 16;
    for (int i = 0; i < 16; ++i)
    {
        double most = 0.0;
        for (int k = 0; k < 3; ++k)
        {
            double step = 0.0, rows[2] = { 0.0, 0.0 };
            for (int x = i * piece; x < (i + 1) * piece; ++x)
            {
                const unsigned char* const texel = static_cast<const unsigned char*>(locked.pBits) + horizon * locked.Pitch + 4 * x + k;
                step += (static_cast<double>(texel[locked.Pitch]) - (ends ? 255.0 * ends[2 - k] : texel[-2 * locked.Pitch])) / piece;
                for (int row = 0; row < 2; ++row)
                    rows[row] += (texel[(row - 1) * locked.Pitch] - 0.5 * (texel[locked.Pitch] + texel[-2 * locked.Pitch])) / piece;
            }
            most = (std::max)((std::max)(most, std::fabs(step)), (std::max)(std::fabs(rows[0]), std::fabs(rows[1])));
        }
        pieces.push_back(most);
    }
    read->UnlockRect();
    std::sort(pieces.begin(), pieces.end());
    return ends ? pieces[8] : pieces.back();
}

} // namespace

#endif // TESTS_WEATHER_BENCH_H
