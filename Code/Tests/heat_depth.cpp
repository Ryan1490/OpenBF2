// [CHOSEN, not recovered] docs/visions.md: warmth is drawn against the depth of the scene. The shape of a warm thing has to lie on all of itself, a hand's
// breadth away as at 600 metres, and nothing of it may shine through what stands before it. Without the game; needs a graphics card. heat_depth.cmd
// builds and runs it. For another shader or bias: heat_depth.exe <folder of openbf2_vision.fx> <bias> <slope>.
#include "../BF2/Geom/HeatDraw.h"

#include <d3d9.h>
#include <d3dcompiler.h>

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <iterator>
#include <map>
#include <string>
#include <vector>

namespace {

const UINT   kSize = 512;
const float  kNear = 0.1f, kFar = 1200.0f;
int          g_failures = 0;
std::string  g_folder = "Code/Shaders/", g_vision = "Code/Shaders/";

struct Vec { double x, y, z; };
Vec    operator+(const Vec& a, const Vec& b) { return { a.x + b.x, a.y + b.y, a.z + b.z }; }
Vec    operator*(const Vec& a, double by) { return { a.x * by, a.y * by, a.z * by }; }
double dot(const Vec& a, const Vec& b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
Vec    cross(const Vec& a, const Vec& b) { return { a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x }; }
Vec    unit(const Vec& a) { return a * (1.0 / std::sqrt(dot(a, a))); }

struct Mat { float m[4][4]; };                  // rows; a point is multiplied from the left
Mat product(const Mat& a, const Mat& b)         // as the game multiplies them: with floats
{
    Mat r;
    for (int i = 0; i < 4; ++i)
        for (int k = 0; k < 4; ++k)
            r.m[i][k] = a.m[i][0] * b.m[0][k] + a.m[i][1] * b.m[1][k] + a.m[i][2] * b.m[2][k] + a.m[i][3] * b.m[3][k];
    return r;
}
Mat placed(const Vec& right, const Vec& up, const Vec& ahead, const Vec& at)
{
    const Vec rows[4] = { right, up, ahead, at };
    Mat r = {};
    for (int i = 0; i < 4; ++i)
    {
        r.m[i][0] = static_cast<float>(rows[i].x);
        r.m[i][1] = static_cast<float>(rows[i].y);
        r.m[i][2] = static_cast<float>(rows[i].z);
        r.m[i][3] = i == 3 ? 1.0f : 0.0f;
    }
    return r;
}
Mat viewOf(const Vec& right, const Vec& up, const Vec& ahead, const Vec& eye)
{
    const Vec axes[3] = { right, up, ahead };
    Mat r = {};
    for (int k = 0; k < 3; ++k)
    {
        r.m[0][k] = static_cast<float>(axes[k].x);
        r.m[1][k] = static_cast<float>(axes[k].y);
        r.m[2][k] = static_cast<float>(axes[k].z);
        r.m[3][k] = static_cast<float>(-dot(eye, axes[k]));
    }
    r.m[3][3] = 1.0f;
    return r;
}

struct Includes : ID3DInclude
{
    HRESULT __stdcall Open(D3D_INCLUDE_TYPE, LPCSTR name, LPCVOID, LPCVOID* data, UINT* size)
    {
        std::string file = name;
        file = file.substr(file.find_last_of("/\\") + 1);
        std::ifstream in((g_folder + file).c_str(), std::ios::binary);
        if (!in)
            return E_FAIL;
        const std::string all((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
        char* const own = new char[all.size() + 1];
        std::memcpy(own, all.c_str(), all.size() + 1);
        *data = own;
        *size = static_cast<UINT>(all.size());
        return S_OK;
    }
    HRESULT __stdcall Close(LPCVOID data) { delete[] static_cast<const char*>(data); return S_OK; }
};

ID3DBlob* compiled(const std::string& text, const char* entry, const char* profile, bool logarithmic)
{
    const D3D_SHADER_MACRO macros[] = { { "OPENBF2_LOG_DEPTH", logarithmic ? "1" : "0" }, { "OPENBF2_THERMAL", "0" }, { "OPENBF2_COMPILER", "47" }, { "OPENBF2_SHORT_SHADERS", "0" }, { 0, 0 } };
    Includes   includes;
    ID3DBlob*  code = 0;
    ID3DBlob*  said = 0;
    if (FAILED(D3DCompile(text.c_str(), text.size(), entry, macros, &includes, entry, profile, D3DCOMPILE_ENABLE_BACKWARDS_COMPATIBILITY, 0, &code, &said)))
    {
        std::printf("FAIL %s: %s\n", entry, said ? static_cast<const char*>(said->GetBufferPointer()) : "?");
        std::exit(2);
    }
    return code;
}

// Where the compiler has put the constants: the table that it leaves in the code.
struct Place { UINT first, count; };
typedef std::map<std::string, Place> Places;

Places registersOf(ID3DBlob* code)
{
    Places found;
    const DWORD* const words = static_cast<const DWORD*>(code->GetBufferPointer());
    for (size_t i = 1; i < code->GetBufferSize() / 4; ++i)
        if ((words[i] & 0xFFFFu) == 0xFFFEu && words[i + 1] == MAKEFOURCC('C', 'T', 'A', 'B'))
        {
            const char* const  table = reinterpret_cast<const char*>(words + i + 2);
            const DWORD* const head = reinterpret_cast<const DWORD*>(table);
            struct Info { DWORD name; WORD set, first, count, none; DWORD type, value; };
            const Info* const infos = reinterpret_cast<const Info*>(table + head[4]);
            for (DWORD k = 0; k < head[3]; ++k)
                found[table + infos[k].name] = { infos[k].first, infos[k].count };
            break;
        }
    return found;
}

struct Pair
{
    IDirect3DVertexShader9*     vertex;
    IDirect3DPixelShader9*      pixel;
    Places                      ofVertex, ofPixel;
};

Pair pairOf(IDirect3DDevice9* device, const std::string& text, const char* vertex, const char* pixel, bool logarithmic)
{
    ID3DBlob* const a = compiled(text, vertex, "vs_3_0", logarithmic);
    ID3DBlob* const b = compiled(text, pixel, "ps_3_0", logarithmic);
    Pair pair = { 0, 0, registersOf(a), registersOf(b) };
    device->CreateVertexShader(static_cast<const DWORD*>(a->GetBufferPointer()), &pair.vertex);
    device->CreatePixelShader(static_cast<const DWORD*>(b->GetBufferPointer()), &pair.pixel);
    return pair;
}

void give(IDirect3DDevice9* device, const Pair& pair, const char* name, const float* values, UINT rows)
{
    const Places::const_iterator a = pair.ofVertex.find(name), c = pair.ofPixel.find(name);
    if (a != pair.ofVertex.end())
        device->SetVertexShaderConstantF(a->second.first, values, rows < a->second.count ? rows : a->second.count);
    if (c != pair.ofPixel.end())
        device->SetPixelShaderConstantF(c->second.first, values, rows < c->second.count ? rows : c->second.count);
}

// As the compiler keeps a matrix: column by column.
void giveMatrix(IDirect3DDevice9* device, const Pair& pair, const char* name, const Mat& matrix)
{
    float columns[16];
    for (int k = 0; k < 4; ++k)
        for (int i = 0; i < 4; ++i)
            columns[4 * k + i] = matrix.m[i][k];
    give(device, pair, name, columns, 4);
}

// What HeatHair.x is: RendDX9/Vision.cpp, paintHeat.
float hairOf(const Mat& clip)
{
    const float* const m = clip.m[0];
    const double across = double(m[3]) * m[3] + double(m[7]) * m[7] + double(m[11]) * m[11];
    const double along = (double(m[2]) * m[3] + double(m[6]) * m[7] + double(m[10]) * m[11]) / across;
    return static_cast<float>(m[14] - along * m[15]);
}

UINT painted(IDirect3DDevice9* device, IDirect3DSurface9* target, IDirect3DSurface9* memory)
{
    UINT           count = 0;
    D3DLOCKED_RECT locked;
    if (FAILED(device->GetRenderTargetData(target, memory)) || FAILED(memory->LockRect(&locked, 0, D3DLOCK_READONLY)))
        return 0;
    for (UINT y = 0; y < kSize; ++y)
        for (UINT x = 0; x < kSize; ++x)
            count += reinterpret_cast<const DWORD*>(static_cast<const char*>(locked.pBits) + y * locked.Pitch)[x] >> 24 ? 1u : 0u;
    memory->UnlockRect();
    return count;
}

struct Corner { float x, y, z, w, weight; DWORD bones; };

// The depth of Direct3D 12, reversed and of floating point, takes no bias at all. The same numbers as the graphics card has them, corner by corner: by how
// many millimetres the warmth is nearer than the thing itself.
void reversedDepth()
{
    double least = 1e9, most = -1e9;
    for (int turn = 0; turn < 4000; ++turn)
    {
        const Vec    eye = turn % 2 ? Vec{ 3871.13 - turn * 0.17, 212.47, -3702.89 + turn * 0.31 } : Vec{ -181.37 + turn * 0.23, 155.93, 57.71 - turn * 0.11 };
        const double yaw = turn * 0.531, pitch = -0.5 + (turn % 21) * 0.05, metres = 0.3 * std::pow(2000.0, (turn % 97) / 96.0);
        const Vec    ahead = { std::sin(yaw) * std::cos(pitch), std::sin(pitch), std::cos(yaw) * std::cos(pitch) };
        const Vec    right = unit(cross(Vec{ 0, 1, 0 }, ahead)), up = cross(ahead, right);
        const float  part = kNear / (kFar - kNear);
        Mat          projection = {};
        projection.m[0][0] = projection.m[1][1] = 1.3f;
        projection.m[2][2] = -part;
        projection.m[2][3] = 1.0f;
        projection.m[3][2] = part * kFar;
        const Mat   clip = product(viewOf(right, up, ahead, eye), projection);
        const Mat   whole = product(placed(right, up, ahead, eye + ahead * metres + right * (metres * ((turn % 13) * 0.1 - 0.6))), clip);
        const float corner[3] = { (turn % 7) * 0.13f - 0.4f, (turn % 5) * 0.11f - 0.2f, 0.01f };
        float       thing[4];
        for (int k = 0; k < 4; ++k)
            thing[k] = corner[0] * whole.m[0][k] + corner[1] * whole.m[1][k] + corner[2] * whole.m[2][k] + whole.m[3][k];
        const float  away = thing[3] > 0.15f ? thing[3] : 0.15f, hair = 0.003f + 0.001f * away;      // Placed
        const float  warmDepth = (thing[2] + hairOf(clip) * (hair < 0.05f ? hair : 0.05f) / away) / thing[3], thingDepth = thing[2] / thing[3];
        const double nearer = 1000.0 * (kNear * kFar / (kFar - kNear)) * (1.0 / (double(thingDepth) + part) - 1.0 / (double(warmDepth) + part));
        least = nearer < least ? nearer : least;
        most = nearer > most ? nearer : most;
    }
    const bool good = least > 0.5 && most < 60.0;
    g_failures += good ? 0 : 1;
    std::printf("%s reversed depth of floating point: the warmth is %.1f to %.1f mm nearer than the thing\n", good ? "ok  " : "FAIL", least, most);
}

} // anonymous namespace

int main(int count, char** words)
{
    float bias = dice::hfe::geom::heatBias(false), slope = 0.0f;
    if (count > 1)
        g_vision = std::string(words[1]) + "/";
    if (count > 3)
    {
        bias = static_cast<float>(std::atof(words[2]));
        slope = static_cast<float>(std::atof(words[3]));
    }
    HWND const window = CreateWindowA("STATIC", "heat_depth", WS_OVERLAPPEDWINDOW, 0, 0, 64, 64, 0, 0, 0, 0);
    IDirect3D9* const d3d = Direct3DCreate9(D3D_SDK_VERSION);
    D3DPRESENT_PARAMETERS how = {};
    how.BackBufferWidth = how.BackBufferHeight = 64;
    how.BackBufferFormat = D3DFMT_A8R8G8B8;
    how.SwapEffect = D3DSWAPEFFECT_DISCARD;
    how.hDeviceWindow = window;
    how.Windowed = TRUE;
    IDirect3DDevice9*  device = 0;
    IDirect3DSurface9* target = 0;
    IDirect3DSurface9* depth = 0;
    IDirect3DSurface9* memory = 0;
    if (!d3d || FAILED(d3d->CreateDevice(0, D3DDEVTYPE_HAL, window, D3DCREATE_HARDWARE_VERTEXPROCESSING, &how, &device))
        || FAILED(device->CreateRenderTarget(kSize, kSize, D3DFMT_A8R8G8B8, D3DMULTISAMPLE_NONE, 0, FALSE, &target, 0))
        || FAILED(device->CreateDepthStencilSurface(kSize, kSize, D3DFMT_D24S8, D3DMULTISAMPLE_NONE, 0, FALSE, &depth, 0))
        || FAILED(device->CreateOffscreenPlainSurface(kSize, kSize, D3DFMT_A8R8G8B8, D3DPOOL_SYSTEMMEM, &memory, 0)))
    {
        std::printf("no device\n");
        return 3;
    }
    device->SetRenderTarget(0, target);
    device->SetDepthStencilSurface(depth);
    const D3DVERTEXELEMENT9 layout[] = { { 0, 0, D3DDECLTYPE_FLOAT4, 0, D3DDECLUSAGE_POSITION, 0 }, { 0, 16, D3DDECLTYPE_FLOAT1, 0, D3DDECLUSAGE_BLENDWEIGHT, 0 },
                                         { 0, 20, D3DDECLTYPE_D3DCOLOR, 0, D3DDECLUSAGE_BLENDINDICES, 0 }, D3DDECL_END() };
    IDirect3DVertexDeclaration9* declaration = 0;
    device->CreateVertexDeclaration(layout, &declaration);
    device->SetVertexDeclaration(declaration);
    std::ifstream     file((g_vision + "openbf2_vision.fx").c_str(), std::ios::binary);
    const std::string vision((std::istreambuf_iterator<char>(file)), std::istreambuf_iterator<char>());
    // As the shaders of Battlefield 2 and of the mods have it: the parts of a vehicle go into the world and from there onto the screen, a soldier and a wall
    // straight from their own space by one matrix.
    const std::string scene = "#include \"shaders/openbf2_common.fxh\"\nfloat4x3 Bones[1]; float4x4 ViewProj; float4x4 Whole;\nstruct Out { float4 clip : POSITION; float w : TEXCOORD0; };\n"
                              "Out PartScene(float4 at : POSITION) { Out o; o.clip = mul(float4(mul(at, Bones[0]), 1.0), ViewProj); o.w = o.clip.w + 1.0; return o; }\n"
                              "Out BodyScene(float4 at : POSITION) { Out o; o.clip = mul(at, Whole); o.w = o.clip.w + 1.0; return o; }\n"
                              "PixelOut ScenePixel(float w : TEXCOORD0) { PixelOut o; o.color = 1.0; WRITE_DEPTH(o, w); return o; }\n";
    const double distances[] = { 0.3, 0.5, 1.0, 5.0, 20.0, 50.0, 100.0, 300.0, 600.0 };
    const Vec    eyes[] = { { 768.37, 163.93, -27.71 }, { 3871.13, 212.47, -3702.89 } };       // a level of 2 km, and the corner of one of 8 km
    for (int logarithmic = 0; logarithmic < 2; ++logarithmic)
    {
        const Pair wall = pairOf(device, scene, "BodyScene", "ScenePixel", logarithmic != 0);
        const Pair solids[2] = { pairOf(device, scene, "PartScene", "ScenePixel", logarithmic != 0), wall };
        const Pair warms[2] = { pairOf(device, vision, "PartVertex", "HeatPixel", logarithmic != 0), pairOf(device, vision, "BoneVertex", "HeatPixel", logarithmic != 0) };
        for (size_t e = 0; e < 2; ++e)
            for (size_t d = 0; d < sizeof(distances) / sizeof(distances[0]); ++d)
            {
                const double metres = distances[d];
                // What such a depth tells apart at all: three steps of 24 bits, and the last bits of a place so far from the middle of the level. A
                // logarithmic one is finer everywhere.
                const double finest = logarithmic ? 0.0 : 3.0 * metres * metres / (kNear * 16777216.0) + 2.5 * 1.2e-7 * std::fabs(eyes[e].x) * metres / kNear;
                const double gap = 0.08 + finest * 1.2;
                double least = 1.0, most = 0.0;
                for (int turn = 0; turn < 24; ++turn)
                {
                    const int    kind = turn % 2, way = turn / 2;
                    const double yaw = 0.37 + way * 0.53, pitch = -0.31 + way * 0.05, lean = (way % 4) * 0.35;        // up to 60 degrees out of square
                    const Vec ahead = { std::sin(yaw) * std::cos(pitch), std::sin(pitch), std::cos(yaw) * std::cos(pitch) };
                    const Vec right = unit(cross(Vec{ 0, 1, 0 }, ahead)), up = cross(ahead, right);
                    Mat projection = {};
                    projection.m[0][0] = projection.m[1][1] = 1.3f;
                    projection.m[2][2] = kFar / (kFar - kNear);
                    projection.m[2][3] = 1.0f;
                    projection.m[3][2] = -kNear * kFar / (kFar - kNear);
                    const Mat clip = product(viewOf(right, up, ahead, eyes[e]), projection);
                    const Vec facing = unit(ahead * std::cos(lean) + right * std::sin(lean)), along = unit(cross(Vec{ 0, 1, 0 }, facing)), high = cross(facing, along);
                    // Its corners are far from its middle, and only a piece of it is seen from close by.
                    const float wide = static_cast<float>(metres < 7.0 ? 3.1 + metres * 0.4 : metres * 0.3), tall = static_cast<float>(metres < 7.0 ? 2.3 : metres * 0.22);
                    // The wall is larger: nothing looks out beside it.
                    const float w = wide * 2.2f, t = tall * 2.2f;
                    const Corner larger[4] = { { -w, -t, 0.4f, 1, 1, 0 }, { -w, t, 0.4f, 1, 1, 0 }, { w, -t, 0.4f, 1, 1, 0 }, { w, t, 0.4f, 1, 1, 0 } };
                    const Corner corners[4] = { { -wide, -tall, 0.4f, 1, 1, 0 }, { -wide, tall, 0.4f, 1, 1, 0 }, { wide, -tall, 0.4f, 1, 1, 0 }, { wide, tall, 0.4f, 1, 1, 0 } };
                    for (int behind = 0; behind < 2; ++behind)
                    {
                        const Vec  at = eyes[e] + ahead * metres + facing * -0.4;
                        const Mat  before = placed(along, high, facing, at), body = placed(along, high, facing, at + facing * (behind ? gap : 0.0));
                        const Pair& solid = behind ? wall : solids[kind];
                        const Pair& warm = warms[kind];
                        float bone[12];
                        for (int k = 0; k < 3; ++k)
                            for (int i = 0; i < 4; ++i)
                                bone[4 * k + i] = body.m[i][k];
                        device->BeginScene();
                        device->SetRenderState(D3DRS_CULLMODE, D3DCULL_NONE);
                        device->SetRenderState(D3DRS_ZFUNC, D3DCMP_LESSEQUAL);
                        device->SetRenderState(D3DRS_ZENABLE, TRUE);
                        device->SetRenderState(D3DRS_ZWRITEENABLE, TRUE);
                        device->SetRenderState(D3DRS_DEPTHBIAS, 0);
                        device->SetRenderState(D3DRS_SLOPESCALEDEPTHBIAS, 0);
                        device->Clear(0, 0, D3DCLEAR_TARGET | D3DCLEAR_ZBUFFER, 0, 1.0f, 0);
                        device->SetVertexShader(solid.vertex);
                        device->SetPixelShader(solid.pixel);
                        giveMatrix(device, solid, "Whole", product(before, clip));
                        giveMatrix(device, solid, "ViewProj", clip);
                        give(device, solid, "Bones", bone, 3);
                        device->DrawPrimitiveUP(D3DPT_TRIANGLESTRIP, 2, behind ? larger : corners, sizeof(Corner));
                        const UINT all = painted(device, target, memory);
                        device->Clear(0, 0, D3DCLEAR_TARGET, 0, 1.0f, 0);
                        device->SetRenderState(D3DRS_ZWRITEENABLE, FALSE);
                        DWORD bits;
                        std::memcpy(&bits, &bias, 4);
                        device->SetRenderState(D3DRS_DEPTHBIAS, bits);
                        std::memcpy(&bits, &slope, 4);
                        device->SetRenderState(D3DRS_SLOPESCALEDEPTHBIAS, bits);
                        device->SetVertexShader(warm.vertex);
                        device->SetPixelShader(warm.pixel);
                        static const char* const places[4] = { "HeatPlace0", "HeatPlace1", "HeatPlace2", "HeatPlace3" };
                        const float nowhere[4] = { 0, 0, 0, 0.01f }, ones[4] = { 1, 1, 1, 1 }, none[4] = {}, heat[4] = { 0.8f, 0, 0, 0 }, hair[4] = { hairOf(clip), 0, 0, 0 };
                        const float eye[4] = { static_cast<float>(eyes[e].x), static_cast<float>(eyes[e].y), static_cast<float>(eyes[e].z), 2000.0f };
                        const float still[12] = { 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0 };         // a soldier's bones are in his own space
                        for (int i = 0; i < 4; ++i)
                            give(device, warm, places[i], nowhere, 1);
                        giveMatrix(device, warm, "HeatClip", clip);
                        giveMatrix(device, warm, "HeatWorld", body);
                        giveMatrix(device, warm, "HeatWhole", product(body, clip));
                        give(device, warm, "HeatBones", kind ? still : bone, 3);
                        give(device, warm, "HeatUnpack", ones, 1);
                        give(device, warm, "HeatHair", hair, 1);
                        give(device, warm, "HeatEye", eye, 1);
                        give(device, warm, "HeatOf", heat, 1);
                        give(device, warm, "HeatMore", none, 1);
                        device->DrawPrimitiveUP(D3DPT_TRIANGLESTRIP, 2, corners, sizeof(Corner));
                        const double part = all ? static_cast<double>(painted(device, target, memory)) / all : -1.0;
                        device->EndScene();
                        if (!behind && part < least)
                            least = part;
                        if (behind && part > most)
                            most = part;
                    }
                }
                const bool lies = least > 0.995, hidden = most == 0.0;
                g_failures += (lies ? 0 : 1) + (hidden ? 0 : 1);
                std::printf("%s %s depth, level of %d km, %5.1f m: %5.1f %% of a thing is warm at least; %.2f m behind a wall %5.1f %% of it shine through at most\n",
                            lies && hidden ? "ok  " : "FAIL", logarithmic ? "logarithmic" : "ordinary   ", e ? 8 : 2, metres, 100.0 * least, gap, 100.0 * most);
            }
    }
    reversedDepth();
    std::printf("%s\n", g_failures ? "FAILED" : "all good");
    return g_failures ? 1 : 0;
}
