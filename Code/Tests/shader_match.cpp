// [CHOSEN, not recovered] docs/engine-shaders.md: on a clear day the shaders that the engine brings for trees, grass, roads and water
// must draw what the mod's own draw. Compares them on the card, off the screen: the same mesh, numbers and textures through both, their
// colours, their depth and the states that they set.
//   shader_match.exe <the engine's shaders> <the mod's shaders> <1: the mod writes a logarithmic depth> [name ...]
#define WIN32_LEAN_AND_MEAN
#include "../BF2/RendDX9/EngineShaderCompiler.h"

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <map>
#include <sstream>
#include <string>
#include <vector>

namespace {

typedef HRESULT (WINAPI* CreateEffect)(IDirect3DDevice9*, LPCVOID, UINT, const D3DXMACRO*, ID3DXInclude*, DWORD, void*, ID3DXEffect**, ID3DXBuffer**);
typedef std::vector<std::pair<std::string, std::string> > Names;

const int kSide = 256, kGrid = 40;
const DWORD kKeepNothing = 1;       // D3DXFX_DONOTSAVESTATE

std::string s_folders[2];       // the engine's, the mod's
bool s_reality;
IDirect3DDevice9* s_device;

// ---- numbers -------------------------------------------------------------------------------------------------------------------

unsigned int s_seed = 1;
float any(float low, float high)
{
    s_seed = s_seed * 1664525u + 1013904223u;
    return low + (high - low) * static_cast<float>((s_seed >> 8) & 0xFFFF) / 65535.0f;
}

struct Matrix
{
    float m[4][4];
};

Matrix product(const Matrix& a, const Matrix& b)
{
    Matrix r;
    for (int i = 0; i < 4; ++i)
        for (int j = 0; j < 4; ++j)
            r.m[i][j] = a.m[i][0] * b.m[0][j] + a.m[i][1] * b.m[1][j] + a.m[i][2] * b.m[2][j] + a.m[i][3] * b.m[3][j];
    return r;
}

Matrix scaled(float x, float y, float z)
{
    const Matrix r = { { { x, 0, 0, 0 }, { 0, y, 0, 0 }, { 0, 0, z, 0 }, { 0, 0, 0, 1 } } };
    return r;
}

// Turned around y, and moved.
Matrix placed(float turn, const float (&at)[3])
{
    const float c = std::cos(turn), s = std::sin(turn);
    const Matrix r = { { { c, 0, -s, 0 }, { 0, 1, 0, 0 }, { s, 0, c, 0 }, { at[0], at[1], at[2], 1 } } };
    return r;
}

void back(const Matrix& rigid, const float (&p)[3], float (&out)[3])
{
    const float d[3] = { p[0] - rigid.m[3][0], p[1] - rigid.m[3][1], p[2] - rigid.m[3][2] };
    for (int i = 0; i < 3; ++i)
        out[i] = d[0] * rigid.m[i][0] + d[1] * rigid.m[i][1] + d[2] * rigid.m[i][2];
}

// ---- effects -------------------------------------------------------------------------------------------------------------------

std::string textOf(const std::string& path)
{
    std::ifstream file(path.c_str(), std::ios::binary);
    std::stringstream text;
    text << file.rdbuf();
    return text.str();
}

std::string ofTheMod(const char* name) { return textOf(s_folders[1] + "/" + name); }

std::string settings()
{
    std::string text;
    const dice::hfe::dx9rend::engineshader::Looks looks = dice::hfe::dx9rend::engineshader::looksOfTheMod(&ofTheMod);
    for (std::size_t i = 0; i < looks.size(); ++i)
        text += "#define " + looks[i].first + " " + looks[i].second + "\n";
    const char* const lines[] = { "NVIDIA 1", "ATI 0", "SM30 1", "SM20 1", "RAPATH 0", "HASALPHA2MASK 0", "Alpha2Mask AdaptiveTess_Y", "A2MEnable 0x41415353",
                                  "A2MDisable 0x0", "FILTER_STM_DIFF_MIN LINEAR", "FILTER_STM_DIFF_MAG LINEAR", "FILTER_BM_DIFF_MIN LINEAR",
                                  "FILTER_BM_DIFF_MAG LINEAR", "FILTER_STM_NORM_MIP LINEAR", "FILTER_BM_NORM_MIP LINEAR" };
    for (unsigned int i = 0; i < sizeof(lines) / sizeof(lines[0]); ++i)
        text += std::string("#define ") + lines[i] + "\n";
    return text + (s_reality ? "#define OPENBF2_LOG_DEPTH 1\n#define OPENBF2_THERMAL 1\n" : "#define OPENBF2_LOG_DEPTH 0\n#define OPENBF2_THERMAL 0\n");
}

class Files : public ID3DXInclude
{
public:
    explicit Files(const std::string& folder) : m_folder(folder) {}
    HRESULT STDMETHODCALLTYPE Open(D3DXINCLUDE_TYPE, LPCSTR name, LPCVOID, LPCVOID* data, UINT* bytes)
    {
        const std::string file = std::string(name).substr(std::string(name).find_last_of("/\\") + 1);
        const std::string text = _stricmp(file.c_str(), "radefines.fx") == 0 ? settings() : textOf(m_folder + "/" + file);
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

private:
    const std::string m_folder;
};

// The macros of the effects without a permutation file, out of the engine's own table.
Names engineNames()
{
    Names names;
    std::stringstream table(textOf(s_folders[0] + "/../BF2/RendDX9/ShaderManagerDefines.inc"));
    for (std::string line; std::getline(table, line);)
    {
        const std::string::size_type a = line.find("{ \""), b = line.find("\", \""), c = line.find("\" }");
        if (a != std::string::npos && b != std::string::npos && c != std::string::npos)
            names.push_back(std::make_pair(line.substr(a + 3, b - a - 3), line.substr(b + 4, c - b - 4)));
    }
    const char* const more[][2] = { { "NVIDIA", "1" }, { "SM30", "1" }, { "_FORCE_1_4_SHADERS_", "0" }, { "_FORCE_1_3_SHADERS_", "0" },
                                    { "FILTER_TRN_DIFF_MIN", "LINEAR" }, { "FILTER_TRN_DIFF_MAG", "LINEAR" }, { "FILTER_ROAD_DIFF_MIN", "LINEAR" },
                                    { "FILTER_ROAD_DIFF_MAG", "LINEAR" }, { "FILTER_TRN_MIP", "LINEAR" }, { "FILTER_ROAD_MIP", "LINEAR" }, { "PSMODEL", "ps_2_a" }, { "VSMODEL", "vs_2_a" },
                                    { "PSVERSION", "21" }, { "HIGHTERRAIN", "1" }, { "MIDTERRAIN", "0" },
                                    { "OPENBF2_LOG_DEPTH", s_reality ? "1" : "0" }, { "OPENBF2_THERMAL", s_reality ? "1" : "0" } };
    const dice::hfe::dx9rend::engineshader::Looks looks = dice::hfe::dx9rend::engineshader::looksOfTheMod(&ofTheMod);
    names.insert(names.end(), looks.begin(), looks.end());
    for (unsigned int i = 0; i < sizeof(more) / sizeof(more[0]); ++i)
    {
        for (Names::iterator known = names.begin(); known != names.end();)
            known = known->first == more[i][0] ? names.erase(known) : known + 1;
        names.push_back(std::make_pair(more[i][0], more[i][1]));
    }
    return names;
}

// Tries the shader models that the engine tries, the oldest first.
ID3DXEffect* compiled(int whose, const std::string& name)
{
    const std::string source = textOf(s_folders[whose] + "/" + name);
    if (source.empty())
        return 0;
    const bool permuted = _strnicmp(name.c_str(), "rashader", 8) == 0;
    const CreateEffect create = reinterpret_cast<CreateEffect>(GetProcAddress(LoadLibraryA(permuted ? "d3dx9_24.dll" : "d3dx9_25.dll"), "D3DXCreateEffect"));
    static const char* const kModels[][3] = { { "ps_1_3", "13", "vs_1_1" }, { "ps_1_4", "14", "vs_1_1" }, { "ps_2_a", "21", "vs_1_1" }, { "ps_2_0", "20", "vs_1_1" },
                                              { "ps_1_4", "14", "vs_2_0" }, { "ps_2_a", "21", "vs_2_0" }, { "ps_2_0", "20", "vs_2_0" } };
    std::string complaint;
    for (int model = 0; model < (permuted ? 7 : 1); ++model)
    {
        Names names;
        if (permuted)
        {
            names.push_back(std::make_pair("PSMODEL", kModels[model][0]));
            names.push_back(std::make_pair("PSVERSION", kModels[model][1]));
            names.push_back(std::make_pair("VSMODEL", kModels[model][2]));
            names.push_back(std::make_pair("_FORCE_1_4_SHADERS_", "0"));
            names.push_back(std::make_pair("_FORCE_1_3_SHADERS_", "0"));
            names.push_back(std::make_pair("LOWPSMODEL", "ps_1_4"));
        }
        else
            names = engineNames();
        std::vector<D3DXMACRO> macros;
        for (Names::const_iterator i = names.begin(); i != names.end(); ++i)
        {
            const D3DXMACRO macro = { i->first.c_str(), i->second.c_str() };
            macros.push_back(macro);
        }
        const D3DXMACRO none = { 0, 0 };
        macros.push_back(none);
        Files files(s_folders[whose]);
        ID3DXEffect* effect = 0;
        ID3DXBuffer* errors = 0;
        const UINT flags = permuted ? 0x100 : 0x120;
        // Ours as RendDX9/EngineShaderCompiler.h makes them, or with OPENBF2_SHADER_COMPILER=0 as the game would.
        if (ID3DXBuffer* const code = whose == 0 ? dice::hfe::dx9rend::engineshader::compile(source.c_str(), source.size(), &macros[0], &files, flags) : 0)
        {
            create(s_device, code->GetBufferPointer(), code->GetBufferSize(), 0, 0, flags, 0, &effect, 0);
            code->Release();
        }
        if ((effect || SUCCEEDED(create(s_device, source.c_str(), static_cast<UINT>(source.size()), &macros[0], &files, flags, 0, &effect, &errors))) && effect)
        {
            D3DXHANDLE technique = 0;
            effect->FindNextValidTechnique(0, &technique);
            if (technique)
                return effect;
            effect->Release();
        }
        if (errors)
            complaint = static_cast<const char*>(errors->GetBufferPointer());
    }
    std::printf("%s of %s: %s\n", name.c_str(), whose ? "the mod" : "the engine", complaint.c_str());
    return 0;
}

// ---- one comparison ------------------------------------------------------------------------------------------------------------

struct Vertex
{
    float        position[4], normal[3], uv[3][4];
    D3DCOLOR     colors[3];
};

struct Scene
{
    Matrix world, view, viewProjection;     // of the mesh, of the camera
    float  eye[3];
    float  points[kGrid * kGrid][3];        // in the world
    float  normals[kGrid * kGrid][3];
    std::map<std::string, std::vector<float> > numbers;
    std::map<std::string, Matrix>              matrices;
    std::vector<Vertex>                        mesh;

    void set(const char* name, float x, float y = 0, float z = 0, float w = 0)
    {
        const float four[4] = { x, y, z, w };
        numbers[name].assign(four, four + 4);
    }
};

std::map<std::string, IDirect3DBaseTexture9*> s_textures;
IDirect3DBaseTexture9* s_white;

// A plane across the view, a little bent, seen from somewhere above a level.
Scene someScene()
{
    Scene s;
    for (int i = 0; i < 3; ++i)
        s.eye[i] = any(-300.0f, 300.0f);
    s.eye[1] = any(20.0f, 60.0f);
    const float turn = any(0.0f, 6.28f), dip = any(-0.5f, -0.1f), away = any(4.0f, 90.0f);
    const float forward[3] = { std::sin(turn) * std::cos(dip), std::sin(dip), std::cos(turn) * std::cos(dip) };
    const float right[3] = { std::cos(turn), 0, -std::sin(turn) };
    const float up[3] = { forward[1] * right[2] - forward[2] * right[1], forward[2] * right[0] - forward[0] * right[2], forward[0] * right[1] - forward[1] * right[0] };
    const float* const axes[3] = { right, up, forward };
    std::memset(&s.view, 0, sizeof(s.view));
    s.view.m[3][3] = 1;
    for (int axis = 0; axis < 3; ++axis)
        for (int i = 0; i < 3; ++i)
        {
            s.view.m[i][axis] = axes[axis][i];
            s.view.m[3][axis] -= axes[axis][i] * s.eye[i];
        }
    const Matrix projection = { { { 1.2f, 0, 0, 0 }, { 0, 1.2f, 0, 0 }, { 0, 0, 1000.0f / 999.9f, 1 }, { 0, 0, -0.1f * 1000.0f / 999.9f, 0 } } };
    s.viewProjection = product(s.view, projection);
    for (int y = 0; y < kGrid; ++y)
        for (int x = 0; x < kGrid; ++x)
        {
            const float a = (static_cast<float>(x) / (kGrid - 1) * 2 - 1) * 0.95f, b = (static_cast<float>(y) / (kGrid - 1) * 2 - 1) * 0.95f;
            const float far_ = away * (1.0f + 0.12f * std::sin(a * 5) * std::cos(b * 4) - 0.35f * b * dip);
            float* const p = s.points[y * kGrid + x];
            float* const n = s.normals[y * kGrid + x];
            for (int i = 0; i < 3; ++i)
                p[i] = s.eye[i] + forward[i] * far_ + right[i] * a * far_ / 1.2f + up[i] * b * far_ / 1.2f;
            n[0] = std::sin(a * 3) * 0.6f; n[1] = 0.8f + 0.2f * b; n[2] = std::cos(b * 3) * 0.6f;
            const float length = std::sqrt(n[0] * n[0] + n[1] * n[1] + n[2] * n[2]);
            for (int i = 0; i < 3; ++i)
                n[i] /= length;
        }
    float at[3];
    for (int i = 0; i < 3; ++i)
        at[i] = s.eye[i] + any(-20.0f, 20.0f);
    s.world = placed(any(0.0f, 6.28f), at);

    s.set("WorldSpaceCamPos", s.eye[0], s.eye[1], s.eye[2], 1);
    s.set("CameraPos", s.eye[0], s.eye[1], s.eye[2], 1);
    s.set("GlobalTime", any(0, 100));
    s.set("FogRange", 0.004f, 0.0035f, -0.1f, 1.02f);
    s.numbers["FogRange"][1] = -s.numbers["FogRange"][1];
    s.set("FogColor", any(0.3f, 0.7f), any(0.3f, 0.7f), any(0.3f, 0.7f), 0.1f);
    s.matrices["ViewProjection"] = s.viewProjection;
    s.matrices["World"] = s.world;
    s.matrices["WorldViewProjection"] = product(s.world, s.viewProjection);
    float sun[3] = { any(-0.6f, 0.6f), -1.0f, any(-0.6f, 0.6f) };
    const float length = std::sqrt(sun[0] * sun[0] + 1 + sun[2] * sun[2]);
    for (int i = 0; i < 3; ++i)
        sun[i] /= length;
    s.set("Sun", sun[0], sun[1], sun[2]);
    return s;
}

// The struct of a light as the engine writes it.
void setLight(Scene& s, const float (&pos)[3], const float (&dir)[3], float inverseSquare)
{
    std::vector<float>& light = s.numbers["Lights"];
    light.assign(pos, pos + 3);
    light.insert(light.end(), dir, dir + 3);
    for (int i = 0; i < 4; ++i)
        light.push_back(any(0.3f, 0.9f));
    for (int i = 0; i < 4; ++i)
        light.push_back(any(0.3f, 0.9f));
    light.push_back(inverseSquare);
}

float unit(float value) { return value * 0.5f + 0.5f; }

void plants(Scene& s, bool grove, bool lamp)
{
    if (grove)
    {
        // Not turned: the engine hands out the place of the camera in it, and no World.
        const float at[3] = { s.world.m[3][0], s.world.m[3][1], s.world.m[3][2] };
        s.world = placed(0, at);
        s.matrices["World"] = s.world;
    }
    const float reach = 120.0f;
    const float unpack = grove ? reach / 32767.0f : reach;
    s.set("PosUnpack", unpack, unpack, unpack, 1);
    s.set("NormalUnpack", 2, -1);
    s.set("TexUnpack", 4);
    s.set("Transparency", 0.5f, 0.5f, 0.5f, 0.45f);
    s.set("WindSpeed", any(0, 5));
    s.set("OverGrowthAmbient", any(0.1f, 0.5f), any(0.1f, 0.5f), any(0.1f, 0.5f), 1);
    float eye[3], sun[3];
    back(s.world, s.eye, eye);
    s.set("ObjectSpaceCamPos", eye[0], eye[1], eye[2], 1);
    const float way[3] = { s.numbers["Sun"][0] + s.world.m[3][0], s.numbers["Sun"][1] + s.world.m[3][1], s.numbers["Sun"][2] + s.world.m[3][2] };
    back(s.world, way, sun);
    float middle[3];
    back(s.world, s.points[kGrid * kGrid / 2 + kGrid / 2], middle);
    middle[1] += 3;
    setLight(s, middle, sun, lamp ? 1.0f / 900.0f : 0);
    s.matrices["WorldViewProjection"] = product(product(grove ? scaled(unpack, unpack, unpack) : scaled(1, 1, 1), s.world), s.viewProjection);
    for (int i = 0; i < kGrid * kGrid; ++i)
    {
        Vertex v = {};
        float p[3];
        back(s.world, s.points[i], p);
        const float turned[3] = { s.normals[i][0] + s.world.m[3][0], s.normals[i][1] + s.world.m[3][1], s.normals[i][2] + s.world.m[3][2] };
        float n[3];
        back(s.world, turned, n);
        for (int k = 0; k < 3; ++k)
        {
            v.position[k] = p[k] / unpack;
            v.normal[k] = unit(n[k]);
        }
        v.position[3] = grove ? 32767.0f * (0.6f + 0.4f * std::sin(i * 0.01f)) : 1.0f;
        for (int k = 0; k < 3; ++k)
        {
            v.uv[k][0] = static_cast<float>(i % kGrid) / kGrid * (grove ? 32767.0f : 0.5f);
            v.uv[k][1] = static_cast<float>(i / kGrid) / kGrid * (grove ? 32767.0f : 0.5f);
        }
        s.mesh.push_back(v);
    }
}

void grass(Scene& s)
{
    const float scale = 200.0f;
    const float at[3] = { s.points[0][0], s.points[0][1] - 1.0f, s.points[0][2] };
    s.set("PosOffsetAndScale", at[0], at[1], at[2], scale);
    s.set("TerrainTexCoordScaleAndOffset", 0.01f, 0.012f, 0.3f, 0.1f);
    s.set("FadeAndHeightScaleOffset", 200, 0.02f, 0, 0);
    std::vector<float>& sway = s.numbers["SwayOffset"];
    for (int i = 0; i < 64; ++i)
        sway.push_back(any(-0.2f, 0.2f));
    s.set("SunColor", any(0.3f, 0.7f), any(0.3f, 0.7f), any(0.3f, 0.7f), 1);
    s.set("GIColor", any(0.2f, 0.5f), any(0.2f, 0.5f), any(0.2f, 0.5f), 1);
    s.set("AlphaRef", 64);
    s.set("LightingScale", 1);
    s.set("TRANSPARENCY_X8", 0, 0, 0, 0.12f);
    for (int lamp = 0; lamp < 4; ++lamp)
    {
        const float* const p = s.points[(lamp * 397 + 211) % (kGrid * kGrid)];
        const float place[4] = { p[0], p[1] + 1.0f, p[2], 0.02f }, color[4] = { any(0, 0.6f), any(0, 0.6f), any(0, 0.6f), 0 };
        s.numbers["PointLightPosAtten"].insert(s.numbers["PointLightPosAtten"].end(), place, place + 4);
        s.numbers["PointLightColor"].insert(s.numbers["PointLightColor"].end(), color, color + 4);
    }
    s.matrices["WorldViewProjection"] = s.viewProjection;
    for (int i = 0; i < kGrid * kGrid; ++i)
    {
        Vertex v = {};
        const float high = 0.3f + 0.2f * std::sin(i * 0.3f), unpack = 32767.0f / scale;
        v.position[0] = (s.points[i][0] - at[0]) * unpack;
        v.position[1] = high * unpack;
        v.position[2] = (s.points[i][2] - at[2]) * unpack;
        v.position[3] = (s.points[i][1] - at[1] - high) * unpack;
        v.uv[0][0] = static_cast<float>(i % kGrid) / kGrid * 32767.0f;
        v.uv[0][1] = static_cast<float>(i / kGrid) / kGrid * 32767.0f;
        v.colors[0] = D3DCOLOR_ARGB(40 + (i % kGrid) * 3, 0, i % 60, i % 16);
        const int across = i % kGrid, down = i / kGrid;
        v.colors[1] = D3DCOLOR_ARGB(255, 90 + across, 110, 70 + down);
        v.colors[2] = D3DCOLOR_ARGB(255, 0, 60 + across + down, 120);
        s.mesh.push_back(v);
    }
}

// The light that the ground left on the screen is a texture that is read by the place on it.
void roads(Scene& s, bool compiled)
{
    float eye[3];
    back(s.world, s.eye, eye);
    s.set("LocalEye", eye[0], eye[1], eye[2], 1);
    s.set("TexBlendFactor", any(0.2f, 0.8f));
    s.set("FadeOut", 0.01f, 0.6f);
    s.set("RoadFadeOut", 0.01f, 0.6f);
    s.set("SCALEY", 0.01f);
    s.set("SUNCOLOR", any(0.3f, 0.7f), any(0.3f, 0.7f), any(0.3f, 0.7f), 1);
    s.set("TerrainSunColor", any(0.3f, 0.7f), any(0.3f, 0.7f), any(0.3f, 0.7f), 1);
    s.set("GICOLOR", 0.3f, 0.3f, 0.35f, 1);
    s.set("TEXPROJOFFSET", 0.5f, 0.5f, 0, 0);
    s.set("TEXPROJSCALE", 0.5f, -0.5f, 1, 1);
    s.set("Transparency", 1, 1, 1, 1);
    s.set("PosUnpack", 120, 120, 120, 1);
    s.set("TexUnpack", 4);
    s.matrices["RoadWorld"] = s.world;
    s.matrices["CAMERAPOS"] = s.world;
    for (int i = 0; i < kGrid * kGrid; ++i)
    {
        Vertex v = {};
        float p[3];
        back(s.world, s.points[i], p);
        for (int k = 0; k < 3; ++k)
            v.position[k] = compiled ? p[k] : p[k] / 120;
        v.position[3] = 1;
        const float a = static_cast<float>(i % kGrid) / kGrid, b = static_cast<float>(i / kGrid) / kGrid;
        v.uv[0][0] = a; v.uv[0][1] = b * 0.5f;
        v.uv[1][0] = compiled ? a * 9 : a; v.uv[1][1] = compiled ? b * 9 : b;
        v.uv[2][0] = 0.5f + 0.5f * a;
        s.mesh.push_back(v);
    }
}

void water(Scene& s)
{
    s.set("WaterCycleTime", any(0, 1));
    s.set("WaterScroll", 0.03f, 0.02f, 0.2f);
    s.set("WaterHeight", 5);
    s.set("WaterColor", any(0.05f, 0.2f), any(0.1f, 0.3f), any(0.1f, 0.4f), 0.2f);
    s.set("LightMapOffset", 0.9f, 0.9f, 0.05f, 0.05f);
    s.set("SpecularColor", 0.9f, 0.85f, 0.7f, 0.6f);
    s.set("SpecularPower", 90);
    s.set("PointColor", 0.6f, 0.7f, 0.5f, 1);
    const float none[3] = { 0, 0, 0 }, sun[3] = { s.numbers["Sun"][0], s.numbers["Sun"][1], s.numbers["Sun"][2] };
    setLight(s, none, sun, 0);
    for (int i = 0; i < kGrid * kGrid; ++i)
    {
        Vertex v = {};
        float p[3];
        back(s.world, s.points[i], p);
        for (int k = 0; k < 3; ++k)
            v.position[k] = p[k];
        v.position[3] = 1;
        v.uv[1][0] = static_cast<float>(i % kGrid) / kGrid;
        v.uv[1][1] = static_cast<float>(i / kGrid) / kGrid;
        s.mesh.push_back(v);
    }
}

IDirect3DSurface9* s_target, *s_copy, *s_depth, *s_depthTarget, *s_depthCopy;
IDirect3DTexture9* s_depthTexture;
ID3DXEffect* s_reader;
IDirect3DStateBlock9* s_fresh;              // of the device, before any effect left its states there
IDirect3DVertexDeclaration9* s_layout, *s_flat;
std::vector<unsigned short> s_triangles;

struct Picture
{
    std::vector<float>       color, depth;
    std::map<std::string, DWORD> states;
};

float half(unsigned short bits)
{
    const int exponent = (bits >> 10) & 31, fraction = bits & 1023;
    const float value = exponent == 0 ? std::ldexp(static_cast<float>(fraction), -24) : exponent == 31 ? 1e9f : std::ldexp(static_cast<float>(fraction + 1024), exponent - 25);
    return bits & 0x8000 ? -value : value;
}

// An effect with a permutation file gets the numbers that it lists, and no others.
std::string listed(ID3DXEffect* effect)
{
    std::string names;
    static const char* const kLists[] = { "GlobalParameters", "InstanceParameters", "TemplateParameters" };
    for (int list = 0; list < 3; ++list)
    {
        const D3DXHANDLE handle = effect->GetParameterByName(0, kLists[list]);
        D3DXPARAMETER_DESC p = {};
        if (handle)
            effect->GetParameterDesc(handle, &p);
        for (UINT i = 0; i < p.Elements; ++i)
        {
            const char* text = 0;
            if (SUCCEEDED(effect->GetString(effect->GetParameterElement(handle, i), &text)) && text)
                names += std::string("|") + text + "|";
        }
    }
    return names;
}

// The engine sends an effect of the "Ra" family whose pixel shader is of version 1.x the "_1X" form of a colour, where there is one:
// half of it (RaShader::build, raRegistryIndexOf).
bool halfColours(ID3DXEffect* effect, D3DXHANDLE technique, const std::string& name)
{
    if (_strnicmp(name.c_str(), "rashader", 8) != 0)
        return false;
    effect->SetTechnique(technique);
    UINT passes = 0;
    IDirect3DPixelShader9* shader = 0;
    DWORD function[4096] = {};
    UINT size = sizeof(function);
    effect->Begin(&passes, 0);
    effect->BeginPass(0);
    s_device->GetPixelShader(&shader);
    if (shader)
    {
        UINT needed = 0;
        shader->GetFunction(0, &needed);
        if (needed <= size)
            shader->GetFunction(function, &needed);
        shader->Release();
    }
    effect->EndPass();
    effect->End();
    if (std::getenv("SHADER_MATCH_VERSIONS"))
        std::printf("%s of the mod: pixel shader %u.%u\n", name.c_str(), static_cast<unsigned int>((function[0] >> 8) & 0xFF), static_cast<unsigned int>(function[0] & 0xFF));
    return ((function[0] >> 8) & 0xFF) == 1;
}

void feed(ID3DXEffect* effect, const Scene& s, bool halved)
{
    D3DXEFFECT_DESC all;
    effect->GetDesc(&all);
    const std::string filled = listed(effect);
    for (UINT i = 0; i < all.Parameters; ++i)
    {
        const D3DXHANDLE handle = effect->GetParameter(0, i);
        D3DXPARAMETER_DESC p;
        effect->GetParameterDesc(handle, &p);
        const std::string names[2] = { p.Name ? p.Name : "", p.Semantic ? p.Semantic : "" };
        if (!filled.empty() && filled.find("|" + names[0] + "|") == std::string::npos)
            continue;
        for (int n = 1; n >= 0; --n)
        {
            if (names[n].empty())
                continue;
            bool done = false;
            if (p.Class == D3DXPC_MATRIX_ROWS || p.Class == D3DXPC_MATRIX_COLUMNS)
            {
                for (std::map<std::string, Matrix>::const_iterator m = s.matrices.begin(); m != s.matrices.end() && !done; ++m)
                    if (_stricmp(m->first.c_str(), names[n].c_str()) == 0)
                    {
                        effect->SetMatrix(handle, reinterpret_cast<const D3DXMATRIX*>(&m->second));
                        done = true;
                    }
            }
            else if (p.Type == D3DXPT_TEXTURE || (p.Type >= D3DXPT_TEXTURE1D && p.Type <= D3DXPT_TEXTURECUBE))
            {
                for (std::map<std::string, IDirect3DBaseTexture9*>::const_iterator t = s_textures.begin(); t != s_textures.end() && !done; ++t)
                    if (_stricmp(t->first.c_str(), names[n].c_str()) == 0)
                    {
                        effect->SetTexture(handle, t->second);
                        done = true;
                    }
            }
            else
                for (std::map<std::string, std::vector<float> >::const_iterator v = s.numbers.begin(); v != s.numbers.end() && !done; ++v)
                    if (_stricmp(v->first.c_str(), names[n].c_str()) == 0)
                    {
                        std::vector<float> data(v->second);
                        data.resize((std::max)(data.size(), static_cast<size_t>(p.Bytes / 4)), 0.0f);
                        const bool light = v->first == "Lights";
                        if (halved && (light || v->first == "StaticSkyColor" || v->first == "StaticSpecularColor" || v->first == "SinglePointColor"))
                            for (int c = 0; c < (light ? 4 : 3); ++c)
                                data[(light ? 6 : 0) + c] *= 0.5f;
                        if (p.Type == D3DXPT_INT)
                            effect->SetInt(handle, static_cast<int>(data[0]));
                        else
                            effect->SetValue(handle, &data[0], p.Bytes);
                        done = true;
                    }
            if (done)
                break;
        }
    }
}

const struct { D3DRENDERSTATETYPE state; const char* name; } kStates[] = {
    { D3DRS_CULLMODE, "CullMode" }, { D3DRS_ZENABLE, "ZEnable" }, { D3DRS_ZWRITEENABLE, "ZWriteEnable" }, { D3DRS_ZFUNC, "ZFunc" },
    { D3DRS_ALPHABLENDENABLE, "AlphaBlendEnable" }, { D3DRS_SRCBLEND, "SrcBlend" }, { D3DRS_DESTBLEND, "DestBlend" }, { D3DRS_ALPHATESTENABLE, "AlphaTestEnable" },
    { D3DRS_ALPHAREF, "AlphaRef" }, { D3DRS_ALPHAFUNC, "AlphaFunc" }, { D3DRS_DEPTHBIAS, "DepthBias" }, { D3DRS_SLOPESCALEDEPTHBIAS, "SlopeScaleDepthBias" },
    { D3DRS_COLORWRITEENABLE, "ColorWriteEnable" }, { D3DRS_STENCILENABLE, "StencilEnable" } };

Picture drawn(ID3DXEffect* effect, D3DXHANDLE technique, UINT pass, const Scene& s, bool halved)
{
    Picture picture;
    s_fresh->Apply();
    // What the engine starts from (StateManager).
    static const DWORD kStart[][2] = { { D3DRS_CULLMODE, D3DCULL_CW }, { D3DRS_ZENABLE, 1 }, { D3DRS_ZWRITEENABLE, 1 }, { D3DRS_ZFUNC, D3DCMP_LESSEQUAL },
                                       { D3DRS_ALPHABLENDENABLE, 0 }, { D3DRS_SRCBLEND, D3DBLEND_ONE }, { D3DRS_DESTBLEND, D3DBLEND_ZERO }, { D3DRS_ALPHATESTENABLE, 0 },
                                       { D3DRS_ALPHAREF, 0 }, { D3DRS_ALPHAFUNC, D3DCMP_GREATEREQUAL }, { D3DRS_DEPTHBIAS, 0 }, { D3DRS_SLOPESCALEDEPTHBIAS, 0 },
                                       { D3DRS_COLORWRITEENABLE, 15 }, { D3DRS_FOGENABLE, 0 }, { D3DRS_STENCILENABLE, 0 } };
    for (unsigned int i = 0; i < sizeof(kStart) / sizeof(kStart[0]); ++i)
        s_device->SetRenderState(static_cast<D3DRENDERSTATETYPE>(kStart[i][0]), kStart[i][1]);
    for (DWORD i = 0; i < 16; ++i)
        s_device->SetTexture(i, 0);
    s_device->SetRenderTarget(0, s_target);
    s_device->SetDepthStencilSurface(s_depth);
    s_device->Clear(0, 0, D3DCLEAR_TARGET | D3DCLEAR_ZBUFFER, 0x20406080, 1.0f, 0);
    feed(effect, s, halved);
    effect->SetTechnique(technique);
    UINT passes = 0;
    effect->Begin(&passes, kKeepNothing);
    effect->BeginPass(pass);
    for (unsigned int i = 0; i < sizeof(kStates) / sizeof(kStates[0]); ++i)
    {
        DWORD value = 0;
        s_device->GetRenderState(kStates[i].state, &value);
        picture.states[kStates[i].name] = value;
    }
    for (std::map<std::string, IDirect3DBaseTexture9*>::const_iterator t = s_textures.begin(); t != s_textures.end(); ++t)
        for (DWORD stage = 0; stage < 7; ++stage)
        {
            IDirect3DBaseTexture9* bound = 0;
            s_device->GetTexture(stage, &bound);
            if (bound)
                bound->Release();
            if (bound && bound == t->second && t->second != s_white)
            {
                static const char* const kKinds[] = { "", "AddressU", "AddressV", "", "", "MagFilter", "MinFilter", "MipFilter" };
                for (int kind = 1; kind < 8; ++kind)
                    if (kKinds[kind][0])
                    {
                        DWORD value = 0;
                        s_device->GetSamplerState(stage, static_cast<D3DSAMPLERSTATETYPE>(kind), &value);
                        picture.states[t->first + "." + kKinds[kind]] = value;
                    }
            }
        }
    static const DWORD kPlain[][2] = { { D3DRS_CULLMODE, D3DCULL_NONE }, { D3DRS_ZENABLE, 1 }, { D3DRS_ZWRITEENABLE, 1 }, { D3DRS_ZFUNC, D3DCMP_ALWAYS },
                                       { D3DRS_ALPHABLENDENABLE, 0 }, { D3DRS_ALPHATESTENABLE, 0 }, { D3DRS_DEPTHBIAS, 0 }, { D3DRS_SLOPESCALEDEPTHBIAS, 0 },
                                       { D3DRS_COLORWRITEENABLE, 15 }, { D3DRS_ADAPTIVETESS_Y, 0 } };      // the fog stays: older shaders leave it to the card
    for (unsigned int i = 0; i < sizeof(kPlain) / sizeof(kPlain[0]); ++i)
        s_device->SetRenderState(static_cast<D3DRENDERSTATETYPE>(kPlain[i][0]), kPlain[i][1]);
    const std::vector<float>& air = s.numbers.find("FogColor")->second;
    s_device->SetRenderState(D3DRS_FOGCOLOR, D3DCOLOR_COLORVALUE(air[0], air[1], air[2], 1.0f));
    s_device->SetVertexDeclaration(s_layout);
    s_device->DrawIndexedPrimitiveUP(D3DPT_TRIANGLELIST, 0, static_cast<UINT>(s.mesh.size()), static_cast<UINT>(s_triangles.size() / 3), &s_triangles[0],
                                     D3DFMT_INDEX16, &s.mesh[0], sizeof(Vertex));
    effect->EndPass();
    effect->End();

    // The depth, through a texture.
    static const float kCorners[4][3] = { { -1, 1, 0 }, { 1, 1, 0 }, { -1, -1, 0 }, { 1, -1, 0 } };
    s_device->SetRenderTarget(0, s_depthTarget);
    s_device->SetDepthStencilSurface(0);
    s_device->SetVertexDeclaration(s_flat);
    s_reader->SetTexture("Depth", s_depthTexture);
    s_reader->Begin(&passes, kKeepNothing);
    s_reader->BeginPass(0);
    s_device->DrawPrimitiveUP(D3DPT_TRIANGLESTRIP, 2, kCorners, sizeof(kCorners[0]));
    s_reader->EndPass();
    s_reader->End();
    s_device->SetTexture(0, 0);

    D3DLOCKED_RECT rows;
    if (SUCCEEDED(s_device->GetRenderTargetData(s_target, s_copy)) && SUCCEEDED(s_copy->LockRect(&rows, 0, D3DLOCK_READONLY)))
    {
        for (int y = 0; y < kSide; ++y)
            for (int x = 0; x < kSide * 4; ++x)
                picture.color.push_back(half(reinterpret_cast<const unsigned short*>(static_cast<const char*>(rows.pBits) + y * rows.Pitch)[x]));
        s_copy->UnlockRect();
    }
    if (SUCCEEDED(s_device->GetRenderTargetData(s_depthTarget, s_depthCopy)) && SUCCEEDED(s_depthCopy->LockRect(&rows, 0, D3DLOCK_READONLY)))
    {
        for (int y = 0; y < kSide; ++y)
            for (int x = 0; x < kSide; ++x)
                picture.depth.push_back(reinterpret_cast<const float*>(static_cast<const char*>(rows.pBits) + y * rows.Pitch)[x]);
        s_depthCopy->UnlockRect();
    }
    return picture;
}

int s_wrong = 0;

// Answers whether they are alike: a mean of less than half a step of 255, and nothing that the eye would see.
void compare(const std::string& what, const Picture& ours, const Picture& theirs, int scene)
{
    double sum = 0, light = 0, means[2][3] = {};
    float most = 0, deepest = 0;
    int count = 0, seen = 0, far_ = 0, solid = 0;
    for (size_t i = 0; i + 3 < ours.color.size(); i += 4)
    {
        if (ours.depth[i / 4] >= 1.0f && theirs.depth[i / 4] >= 1.0f)
            continue;
        ++seen;
        for (int k = 0; k < 3; ++k)
        {
            const float a = (std::min)((std::max)(ours.color[i + k], 0.0f), 1.0f), b = (std::min)((std::max)(theirs.color[i + k], 0.0f), 1.0f);
            const float apart = std::fabs(a - b);
            sum += apart;
            light += b;
            means[0][k] += a;
            means[1][k] += b;
            ++count;
            most = (std::max)(most, apart);
            far_ += apart > 3.0f / 255;
        }
        solid += std::fabs((std::min)((std::max)(ours.color[i + 3], 0.0f), 1.0f) - (std::min)((std::max)(theirs.color[i + 3], 0.0f), 1.0f)) > 0.01f;
        deepest = (std::max)(deepest, std::fabs(ours.depth[i / 4] - theirs.depth[i / 4]));
    }
    const double mean = count ? sum / count * 255 : 999;
    // The shaders of 2005 light by the vertex what ours light by the pixel. Around a lamp that is seen: the same light, a little elsewhere.
    const bool lamps = !s_reality && (what.find("pointlight") != std::string::npos || what.find("_l") != std::string::npos && what.find("_l0") == std::string::npos);
    const bool good = seen > kSide * kSide / 2 && mean < (lamps ? 3.0 : 0.5) && far_ < count / (lamps ? 5 : 200) && solid < seen / 200 && deepest < 0.0001f;
    if (!good || scene == 0)
        std::printf("%-34s scene %d: %s  %5.1f %% of the picture, light %5.1f, apart %.2f of 255, at most %.1f, more than 3 on %.2f %%, alpha on %.2f %%, depth %.6f\n",
                    what.c_str(), scene, good ? "alike" : "NOT alike", 100.0 * seen / (kSide * kSide), count ? light / count * 255 : 0, mean, most * 255,
                    count ? 100.0 * far_ / count : 0, seen ? 100.0 * solid / seen : 0, deepest);
    if (!good && seen)
        std::printf("    in the mean %.1f %.1f %.1f instead of %.1f %.1f %.1f\n", means[0][0] / seen * 255, means[0][1] / seen * 255, means[0][2] / seen * 255,
                    means[1][0] / seen * 255, means[1][1] / seen * 255, means[1][2] / seen * 255);
    if (scene == 0)
        for (std::map<std::string, DWORD>::const_iterator i = theirs.states.begin(); i != theirs.states.end(); ++i)
        {
            const std::map<std::string, DWORD>::const_iterator own = ours.states.find(i->first);
            if (own == ours.states.end() || own->second != i->second)
                std::printf("    %s: %ld instead of %ld\n", i->first.c_str(), own == ours.states.end() ? -1L : static_cast<long>(own->second), static_cast<long>(i->second));
        }
    s_wrong += !good;
}

// Smooth noise, with its smaller levels.
IDirect3DTexture9* noise(int side, float low, float high)
{
    IDirect3DTexture9* texture = 0;
    IDirect3DTexture9* staging = 0;
    s_device->CreateTexture(side, side, 0, 0, D3DFMT_A8R8G8B8, D3DPOOL_DEFAULT, &texture, 0);
    s_device->CreateTexture(side, side, 0, 0, D3DFMT_A8R8G8B8, D3DPOOL_SYSTEMMEM, &staging, 0);
    std::vector<float> texels(side * side * 4);
    float phase[4][4];
    for (int c = 0; c < 4; ++c)
        for (int k = 0; k < 4; ++k)
            phase[c][k] = any(0, 6.28f);
    for (int y = 0; y < side; ++y)
        for (int x = 0; x < side; ++x)
            for (int c = 0; c < 4; ++c)
            {
                const float a = 6.2832f * x / side, b = 6.2832f * y / side;
                const float value = 0.5f + 0.17f * std::sin(2 * a + phase[c][0]) + 0.17f * std::sin(3 * b + phase[c][1]) + 0.16f * std::sin(a * 5 - b * 4 + phase[c][2]);
                texels[(y * side + x) * 4 + c] = low + (high - low) * value;
            }
    for (UINT level = 0, size = side; size > 0; ++level, size /= 2)
    {
        D3DLOCKED_RECT rows;
        staging->LockRect(level, &rows, 0, 0);
        const int step = side / size;
        for (UINT y = 0; y < size; ++y)
            for (UINT x = 0; x < size; ++x)
            {
                float mean[4] = {};
                for (int j = 0; j < step; ++j)
                    for (int i = 0; i < step; ++i)
                        for (int c = 0; c < 4; ++c)
                            mean[c] += texels[((y * step + j) * side + x * step + i) * 4 + c] / (step * step);
                reinterpret_cast<D3DCOLOR*>(static_cast<char*>(rows.pBits) + y * rows.Pitch)[x] =
                    D3DCOLOR_ARGB(static_cast<int>(mean[3] * 255 + 0.5f), static_cast<int>(mean[0] * 255 + 0.5f), static_cast<int>(mean[1] * 255 + 0.5f), static_cast<int>(mean[2] * 255 + 0.5f));
            }
        staging->UnlockRect(level);
    }
    s_device->UpdateTexture(staging, texture);
    staging->Release();
    return texture;
}

} // anonymous namespace

int main(int count, char** words)
{
    if (count < 4)
        return std::printf("shader_match <the engine's shaders> <the mod's shaders> <0|1> [name ...]\n"), 2;
    s_folders[0] = words[1];
    s_folders[1] = words[2];
    s_reality = std::atoi(words[3]) != 0;

    IDirect3D9Ex* d3d = 0;
    IDirect3DDevice9Ex* device = 0;
    const HWND window = CreateWindowA("STATIC", "", WS_POPUP, 0, 0, 16, 16, 0, 0, 0, 0);
    D3DPRESENT_PARAMETERS present = {};
    present.Windowed = TRUE;
    present.SwapEffect = D3DSWAPEFFECT_DISCARD;
    present.hDeviceWindow = window;
    if (FAILED(Direct3DCreate9Ex(D3D_SDK_VERSION, &d3d)) || FAILED(d3d->CreateDeviceEx(0, D3DDEVTYPE_HAL, window, D3DCREATE_HARDWARE_VERTEXPROCESSING | D3DCREATE_FPU_PRESERVE,
                                                                                       &present, 0, &device)))
        return std::printf("no device\n"), 1;
    s_device = device;

    IDirect3DTexture9* target = 0, *depthTarget = 0;
    device->CreateTexture(kSide, kSide, 1, D3DUSAGE_RENDERTARGET, D3DFMT_A16B16G16R16F, D3DPOOL_DEFAULT, &target, 0);
    device->CreateTexture(kSide, kSide, 1, D3DUSAGE_RENDERTARGET, D3DFMT_R32F, D3DPOOL_DEFAULT, &depthTarget, 0);
    device->CreateTexture(kSide, kSide, 1, D3DUSAGE_DEPTHSTENCIL, static_cast<D3DFORMAT>(MAKEFOURCC('I', 'N', 'T', 'Z')), D3DPOOL_DEFAULT, &s_depthTexture, 0);
    if (!target || !depthTarget || !s_depthTexture)
        return std::printf("no textures\n"), 1;
    target->GetSurfaceLevel(0, &s_target);
    depthTarget->GetSurfaceLevel(0, &s_depthTarget);
    s_depthTexture->GetSurfaceLevel(0, &s_depth);
    device->CreateOffscreenPlainSurface(kSide, kSide, D3DFMT_A16B16G16R16F, D3DPOOL_SYSTEMMEM, &s_copy, 0);
    device->CreateOffscreenPlainSurface(kSide, kSide, D3DFMT_R32F, D3DPOOL_SYSTEMMEM, &s_depthCopy, 0);

    static const D3DVERTEXELEMENT9 kLayout[] = {
        { 0, 0, D3DDECLTYPE_FLOAT4, 0, D3DDECLUSAGE_POSITION, 0 }, { 0, 16, D3DDECLTYPE_FLOAT3, 0, D3DDECLUSAGE_NORMAL, 0 },
        { 0, 28, D3DDECLTYPE_FLOAT4, 0, D3DDECLUSAGE_TEXCOORD, 0 }, { 0, 44, D3DDECLTYPE_FLOAT4, 0, D3DDECLUSAGE_TEXCOORD, 1 },
        { 0, 60, D3DDECLTYPE_FLOAT4, 0, D3DDECLUSAGE_TEXCOORD, 2 }, { 0, 76, D3DDECLTYPE_D3DCOLOR, 0, D3DDECLUSAGE_COLOR, 0 },
        { 0, 80, D3DDECLTYPE_D3DCOLOR, 0, D3DDECLUSAGE_COLOR, 1 }, { 0, 84, D3DDECLTYPE_D3DCOLOR, 0, D3DDECLUSAGE_COLOR, 2 }, D3DDECL_END() };
    static const D3DVERTEXELEMENT9 kFlat[] = { { 0, 0, D3DDECLTYPE_FLOAT3, 0, D3DDECLUSAGE_POSITION, 0 }, D3DDECL_END() };
    device->CreateVertexDeclaration(kLayout, &s_layout);
    device->CreateVertexDeclaration(kFlat, &s_flat);
    for (int y = 0; y + 1 < kGrid; ++y)
        for (int x = 0; x + 1 < kGrid; ++x)
        {
            const unsigned short a = static_cast<unsigned short>(y * kGrid + x);
            const unsigned short corners[6] = { a, static_cast<unsigned short>(a + 1), static_cast<unsigned short>(a + kGrid), static_cast<unsigned short>(a + 1),
                                                static_cast<unsigned short>(a + kGrid + 1), static_cast<unsigned short>(a + kGrid) };
            s_triangles.insert(s_triangles.end(), corners, corners + 6);
        }

    static const char kReader[] = "texture Depth; sampler S = sampler_state { Texture = (Depth); MinFilter = POINT; MagFilter = POINT; };"
        "struct V { float4 clip : POSITION; float2 uv : TEXCOORD0; };"
        "V Corner(float3 c : POSITION) { V o; o.clip = float4(c.xy, 0.5, 1.0); o.uv = c.xy * float2(0.5, -0.5) + 0.5 + 0.5 / 256.0; return o; }"
        "float4 Read(V i) : COLOR0 { return tex2D(S, i.uv).r; }"
        "technique T { pass P { ZEnable = FALSE; CullMode = NONE; AlphaBlendEnable = FALSE; AlphaTestEnable = FALSE; VertexShader = compile vs_3_0 Corner(); PixelShader = compile ps_3_0 Read(); } }";
    const CreateEffect create = reinterpret_cast<CreateEffect>(GetProcAddress(LoadLibraryA("d3dx9_25.dll"), "D3DXCreateEffect"));
    if (!create || FAILED(create(device, kReader, sizeof(kReader) - 1, 0, 0, 0, 0, &s_reader, 0)))
        return std::printf("no compiler\n"), 1;

    s_textures["DiffuseMap"] = noise(64, 0.15f, 0.75f);
    s_textures["DetailMap"] = noise(64, 0.2f, 0.9f);
    s_textures["LightMap"] = noise(64, 0.1f, 0.7f);
    s_textures["TEXLAYER0"] = noise(64, 0.15f, 0.75f);
    s_textures["TEXLAYER1"] = noise(64, 0.2f, 0.7f);
    s_textures["TEXLAYER2"] = noise(64, 0.1f, 0.6f);
    s_textures["TEXLAYER3"] = noise(64, 0.1f, 0.8f);
    s_textures["TEXLAYER4"] = noise(64, 0.1f, 0.8f);
    s_textures["WaterMapFrame0"] = noise(64, 0.3f, 0.9f);
    s_textures["WaterMapFrame1"] = noise(64, 0.3f, 0.9f);
    {
        IDirect3DVolumeTexture9* waves = 0, *staging = 0;
        device->CreateVolumeTexture(32, 32, 16, 1, 0, D3DFMT_A8R8G8B8, D3DPOOL_DEFAULT, &waves, 0);
        device->CreateVolumeTexture(32, 32, 16, 1, 0, D3DFMT_A8R8G8B8, D3DPOOL_SYSTEMMEM, &staging, 0);
        D3DLOCKED_BOX box;
        staging->LockBox(0, &box, 0, 0);
        for (int z = 0; z < 16; ++z)
            for (int y = 0; y < 32; ++y)
                for (int x = 0; x < 32; ++x)
                {
                    const float a = 6.2832f * x / 32, b = 6.2832f * y / 32, c = 6.2832f * z / 16;
                    reinterpret_cast<D3DCOLOR*>(static_cast<char*>(box.pBits) + z * box.SlicePitch + y * box.RowPitch)[x] =
                        D3DCOLOR_ARGB(255, static_cast<int>(128 + 60 * std::sin(a + c)), 230, static_cast<int>(128 + 60 * std::cos(b * 2 - c)));
                }
        staging->UnlockBox(0);
        device->UpdateTexture(staging, waves);
        staging->Release();
        s_textures["WaterMap"] = waves;

        IDirect3DCubeTexture9* sky = 0, *skyStaging = 0;
        device->CreateCubeTexture(32, 1, 0, D3DFMT_A8R8G8B8, D3DPOOL_DEFAULT, &sky, 0);
        device->CreateCubeTexture(32, 1, 0, D3DFMT_A8R8G8B8, D3DPOOL_SYSTEMMEM, &skyStaging, 0);
        for (int face = 0; face < 6; ++face)
        {
            D3DLOCKED_RECT rows;
            skyStaging->LockRect(static_cast<D3DCUBEMAP_FACES>(face), 0, &rows, 0, 0);
            for (int y = 0; y < 32; ++y)
                for (int x = 0; x < 32; ++x)
                    reinterpret_cast<D3DCOLOR*>(static_cast<char*>(rows.pBits) + y * rows.Pitch)[x] = D3DCOLOR_ARGB(255, 60 + face * 20 + x, 90 + y * 2, 120 + face * 15);
            skyStaging->UnlockRect(static_cast<D3DCUBEMAP_FACES>(face), 0);
        }
        device->UpdateTexture(skyStaging, sky);
        skyStaging->Release();
        s_textures["CubeMap"] = sky;
    }
    // No shadow anywhere: the engine's own come from its maps, which are not there either.
    IDirect3DTexture9* white = noise(4, 1.0f, 1.0f);
    s_white = white;
    s_textures["ShadowMap"] = white;
    s_textures["ShadowOccluderMap"] = white;

    std::vector<std::string> names(words + 4, words + count);
    if (names.empty())
    {
        static const char* const kNames[] = { "rashaderleaf.fx", "rashaderleafog.fx", "rashaderleafshadowed.fx", "rashaderleafpointlight.fx", "rashaderleafpointlightshadowed.fx",
            "rashadertrunkog.fx", "rashadertrunkstmbase.fx", "rashadertrunkstmbaseshadowed.fx", "rashadertrunkstmdetail.fx", "rashadertrunkstmdetailshadowed.fx", "undergrowth.fx",
            "roadcompiled.fx", "rashaderroad.fx", "rashaderroaddetail.fx", "rashaderroaddetailnoblend.fx", "rashaderwater2d.fx", "rashaderwater3d.fx",
            "rashaderwaterhighend3d.fx", "rashaderwaterdistant2d.fx", "rashaderwaterdistant3d.fx", "rashaderwatersurrounding2d.fx", "rashaderwatersurrounding3d.fx" };
        names.assign(kNames, kNames + sizeof(kNames) / sizeof(kNames[0]));
    }
    device->CreateStateBlock(D3DSBT_ALL, &s_fresh);
    device->BeginScene();
    for (size_t n = 0; n < names.size(); ++n)
    {
        ID3DXEffect* const effects[2] = { compiled(0, names[n]), compiled(1, names[n]) };
        if (!effects[0] || !effects[1])
        {
            ++s_wrong;                                      // not compared is not alike
            continue;
        }
        // What the engine does for its own (standsForVersionOne in RendDX9/ShaderManager.cpp).
        const bool leaves = names[n].compare(0, 12, "rashaderleaf") == 0, trunk = names[n].compare(0, 13, "rashadertrunk") == 0;
        const bool halved = (leaves || trunk) && dice::hfe::dx9rend::engineshader::ofVersionOne(
            ofTheMod(leaves ? "rashaderleaf.fx" : "rashadertrunkstmdetail.fx"));
        D3DXEFFECT_DESC all;
        effects[0]->GetDesc(&all);
        for (UINT t = 0; t < all.Techniques; ++t)
        {
            const D3DXHANDLE own = effects[0]->GetTechnique(t);
            D3DXTECHNIQUE_DESC technique;
            effects[0]->GetTechniqueDesc(own, &technique);
            D3DXHANDLE theirs = effects[1]->GetTechniqueByName(technique.Name);
            if (!theirs && all.Techniques == 1)
                effects[1]->FindNextValidTechnique(0, &theirs);
            if (!theirs)
            {
                std::printf("%s: the mod has no technique %s\n", names[n].c_str(), technique.Name);
                continue;
            }
            // The grass of 2005 goes without the light of the lamps where the shadows of soldiers and vehicles fall. Ours keeps it.
            if (!s_reality && std::strstr(technique.Name, "_ds") && !std::strstr(technique.Name, "_l0") && !std::strstr(technique.Name, "simple"))
                continue;
            // The second pass of the roads of 2005 is for cards without the first one's pixel shaders.
            for (UINT pass = 0; pass < (s_reality ? technique.Passes : 1); ++pass)
                for (int scene = 0; scene < 5; ++scene)
                {
                    s_seed = 77 + scene * 1000;
                    Scene s = someScene();
                    if (names[n].find("leaf") != std::string::npos || names[n].find("trunk") != std::string::npos)
                        plants(s, names[n].find("og.") != std::string::npos, names[n].find("pointlight") != std::string::npos);
                    else if (names[n].find("undergrowth") != std::string::npos)
                        grass(s);
                    else if (names[n].find("road") != std::string::npos)
                        roads(s, names[n].find("compiled") != std::string::npos);
                    else
                        water(s);
                    if (s_reality && scene == 4)
                        s.numbers["FogColor"][0] = 0;       // a thermal sight
                    // SHADER_MATCH="GIColor 0 0 0 1; ..." replaces numbers, to find out which of them matters.
                    if (const char* const text = std::getenv("SHADER_MATCH"))
                    {
                        std::stringstream all_(text);
                        for (std::string one; std::getline(all_, one, ';');)
                        {
                            std::stringstream words_(one);
                            std::string name;
                            float value[4] = {};
                            words_ >> name >> value[0] >> value[1] >> value[2] >> value[3];
                            s.set(name.c_str(), value[0], value[1], value[2], value[3]);
                        }
                    }
                    const Picture a = drawn(effects[0], own, pass, s, halved), b = drawn(effects[1], theirs, pass, s, halfColours(effects[1], theirs, names[n]));
                    std::string what = names[n].substr(0, names[n].size() - 3);
                    if (all.Techniques > 1)
                        what += std::string(" ") + technique.Name;
                    if (technique.Passes > 1)
                        what += pass ? " 1" : " 0";
                    compare(what, a, b, scene);
                }
        }
        effects[0]->Release();
        effects[1]->Release();
    }
    device->EndScene();
    std::printf(s_wrong ? "%d wrong\n" : "all alike\n", s_wrong);
    return s_wrong ? 1 : 0;
}
