// [CHOSEN, not recovered] docs/lamps.md: the programs of the lamps, and what the shaders of the surfaces read of them, on Direct3D 12 itself, without the game. Direct3D 11 forgives a shader
// that reads past the end of a buffer; Direct3D 12 loses the card. So this runs on the software card of Windows (WARP) with its debug layer, and on the real one with the word "card".
//     lamps_card <folder of the shaders> [card] [rounds] [boxes about the room, 1000]
// It also says how long the driver takes over each of the two functions, for a map has a thousand pairs of shaders with them.
// Link it with what renddx9.cmd makes of Platform/Gfx11 and Platform/Gfx, stripifier.cpp and Geom/Lamps/FaceTree.cpp.
#include "../BF2/Platform/Gfx11/d9/D9Device.h"
#include "../BF2/Platform/Gfx11/d9/D9.h"
#include "../BF2/Platform/Gfx11/CardPrograms.h"
#include "../BF2/Platform/Gfx11/Switch.h"
#include "../BF2/Geom/Lamps/FaceTree.h"

#include <d3dx9.h>

#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <limits>
#include <sstream>
#include <string>
#include <vector>

using namespace dice::hfe::geom::lamps;

namespace {

const UINT kSide = 16;
const int kAcross = 24, kHigh = 12, kGrids = 3, kLightSide = 8, kFarSide = 16;      // as Geom/Lamps/Probes.cpp and Lamps.cpp have them
const unsigned kLightRow = kAcross * kHigh * kLightSide * 8, kFarRow = kAcross * kHigh * kFarSide * 4, kCells = 49152, kNames = 16384, kWallSide = 128;
int g_wrong = 0;
std::string g_folder;

void check(bool good, const char* what)
{
    if (!good) ++g_wrong;
    std::printf("%s %s\n", good ? "ok  " : "FAIL", what);
}

std::string textOf(const std::string& name)
{
    std::ifstream file(g_folder + "/" + name, std::ios::binary);
    std::stringstream all;
    all << file.rdbuf();
    std::string text = all.str();
    const std::string brings = "#include \"";
    for (std::string::size_type at = text.find(brings); at != std::string::npos; at = text.find(brings, at))
    {
        const std::string::size_type from = at + brings.size(), to = text.find('"', from);
        const std::string brought = textOf(text.substr(from, to - from));
        text.replace(at, to + 1 - at, brought + "\n");
        at += brought.size();
    }
    return text;
}

void quad(std::vector<float>& to, const float (&a)[3], const float (&b)[3], const float (&c)[3], const float (&d)[3])
{
    const float* const all[6] = { a, b, c, a, c, d };
    for (const float* p : all) to.insert(to.end(), p, p + 3);
}

// Six sides that look outwards.
void box(std::vector<float>& to, float x0, float y0, float z0, float x1, float y1, float z1)
{
    quad(to, { x0, y1, z0 }, { x0, y1, z1 }, { x1, y1, z1 }, { x1, y1, z0 });
    quad(to, { x0, y0, z0 }, { x1, y0, z0 }, { x1, y0, z1 }, { x0, y0, z1 });
    quad(to, { x0, y0, z0 }, { x0, y1, z0 }, { x1, y1, z0 }, { x1, y0, z0 });
    quad(to, { x0, y0, z1 }, { x1, y0, z1 }, { x1, y1, z1 }, { x0, y1, z1 });
    quad(to, { x0, y0, z0 }, { x0, y0, z1 }, { x0, y1, z1 }, { x0, y1, z0 });
    quad(to, { x1, y0, z0 }, { x1, y1, z0 }, { x1, y1, z1 }, { x1, y0, z1 });
}

// A room of 8 by 8 metres on a wide field, with a door in the wall towards +x, and boxes about it.
void level(std::vector<float>& faces, int boxes)
{
    box(faces, -400, -1, -400, 400, 0, 400);
    box(faces, -4.2f, 0, -4.2f, -4, 3, 4.2f);
    box(faces, 4, 0, -4.2f, 4.2f, 3, -1);
    box(faces, 4, 0, 1, 4.2f, 3, 4.2f);
    box(faces, 4, 2.2f, -1, 4.2f, 3, 1);
    box(faces, -4, 0, -4.2f, 4, 3, -4);
    box(faces, -4, 0, 4, 4, 3, 4.2f);
    box(faces, -4.4f, 3, -4.4f, 4.4f, 3.2f, 4.4f);
    for (int i = 0; i < boxes; ++i)
    {
        const float x = static_cast<float>((i * 7919) % 380) - 190, z = static_cast<float>((i * 104729) % 380) - 190, h = 1.0f + (i % 7);
        if (std::fabs(x) > 14 || std::fabs(z) > 14) box(faces, x, 0, z, x + 2, h, z + 3);
    }
}

float ofHalf(unsigned short h)
{
    const int   power = (h >> 10) & 31;
    const float rest = (h & 1023) / 1024.0f, size = power == 31 ? std::numeric_limits<float>::infinity() : power ? std::ldexp(1 + rest, power - 15) : std::ldexp(rest, -14);
    return h & 0x8000 ? -size : size;
}

const char* const kEffect =
    "#define OPENBF2_LAMPS 1\n#define SALT %u\n%s\n"
    "texture Paint; sampler PaintSampler = sampler_state { Texture = <Paint>; MinFilter = Linear; MagFilter = Linear; MipFilter = None; AddressU = Clamp; AddressV = Clamp; };\n"
    "float4 Place : Place; float4 Normal : Normal;\n"
    "struct V { float4 p : POSITION; float2 t : TEXCOORD0; };\n"
    "V vs(float4 p : POSITION, float2 t : TEXCOORD0) { V v; v.p = p; v.t = t; return v; }\n"
    "float4 lamps(V v) : COLOR { return float4(bf2_lamps(Place.xyz, Normal.xyz, float3(0, 1, 0), 1.0, 0.2, 16.0, LAMPS_OF_MOVERS) + tex2D(PaintSampler, v.t).rgb * (0.0001 + SALT * 1.0e-12), 1); }\n"
    "float4 round(V v) : COLOR { return float4(bf2_lampsRound(Place.xyz, Normal.xyz, float3(0, 1, 0), float3(0.2, 0.2, 0.2), LAMPS_NO_MAP, PaintSampler) + SALT * 1.0e-12, 1); }\n"
    "float4 plain(V v) : COLOR { return float4(tex2D(PaintSampler, v.t).rgb * Place.xyz * (0.5 + SALT * 1.0e-12), 1); }\n"
    "technique Plain { pass P { VertexShader = compile vs_3_0 vs(); PixelShader = compile ps_3_0 plain(); ZEnable = false; CullMode = None; } }\n"
    "technique Lamps { pass P { VertexShader = compile vs_3_0 vs(); PixelShader = compile ps_3_0 lamps(); ZEnable = false; CullMode = None; } }\n"
    "technique Round { pass P { VertexShader = compile vs_3_0 vs(); PixelShader = compile ps_3_0 round(); ZEnable = false; CullMode = None; } }\n";

// Where the clods are, written where the colour of the lamp stands: above the ceiling, beside the room, in it.
const char* const kWhere =
    "struct Particle { float4 place, speed, turn, rest; };\n"
    "RWStructuredBuffer<Particle> All : register(u0); RWStructuredBuffer<float4> Data : register(u1);\n"
    "cbuffer Run : register(b0) { uint4 Many; };\n"
    "[numthreads(1, 1, 1)] void main(uint3 id : SV_DispatchThreadID)\n"
    "{\n"
    "	float3 n = 0.0;\n"
    "	[loop] for (uint i = 0; i < Many.x; ++i)\n"
    "	{\n"
    "		Particle p = All[i];\n"
    "		if (p.speed.w > 0.0) n += p.place.y > 3.0 ? float3(1, 0, 0) : any(abs(p.place.xz) > 4.0) ? float3(0, 1, 0) : float3(0, 0, 1);\n"
    "	}\n"
    "	Data[9] = float4(n, Data[9].w);\n"
    "}\n";

struct Card
{
    bf2d9::Device* device = 0;
    ID3DXEffect* effect = 0;
    IDirect3DSurface9 *target = 0, *memory = 0;

    // The colour that `technique` gives to a surface at `place`.
    D3DXVECTOR4 at(const char* technique, float x, float y, float z, float nx, float ny, float nz)
    {
        const float corners[4][6] = { { -1, 1, .5f, 1, 0, 0 }, { 1, 1, .5f, 1, 1, 0 }, { -1, -1, .5f, 1, 0, 1 }, { 1, -1, .5f, 1, 1, 1 } };
        const D3DXVECTOR4 place(x, y, z, 1), normal(nx, ny, nz, 0);
        device->SetRenderTarget(0, target);
        device->BeginScene();
        device->Clear(0, 0, D3DCLEAR_TARGET, 0xFFFF00FF, 1, 0);
        device->SetFVF(D3DFVF_XYZW | D3DFVF_TEX1);
        effect->SetTechnique(technique);
        effect->SetVector("Place", &place);
        effect->SetVector("Normal", &normal);
        UINT passes = 0;
        effect->Begin(&passes, 0);
        effect->BeginPass(0);
        device->DrawPrimitiveUP(D3DPT_TRIANGLESTRIP, 2, corners, sizeof(corners[0]));
        effect->EndPass();
        effect->End();
        device->EndScene();
        D3DLOCKED_RECT lock;
        D3DXVECTOR4 out(-1, -1, -1, -1);
        if (SUCCEEDED(device->GetRenderTargetData(target, memory)) && SUCCEEDED(memory->LockRect(&lock, 0, D3DLOCK_READONLY)))
        {
            const unsigned short* const texel = reinterpret_cast<const unsigned short*>(static_cast<const char*>(lock.pBits) + lock.Pitch * (kSide / 2)) + 4 * (kSide / 2);
            out = D3DXVECTOR4(ofHalf(texel[0]), ofHalf(texel[1]), ofHalf(texel[2]), ofHalf(texel[3]));
            memory->UnlockRect();
        }
        return out;
    }
};

float asFloat(unsigned v) { float f; std::memcpy(&f, &v, 4); return f; }

} // namespace

int main(int count, char** words)
{
    if (count < 2) return std::printf("lamps_card <folder of the shaders> [card] [rounds] [boxes]\n"), 2;
    std::setvbuf(stdout, 0, _IONBF, 0);
    _putenv("BF2_GFX_DX12=1");         // as +dx12 1 does
    g_folder = words[1];
    const bool real = count > 2 && !std::strcmp(words[2], "card");
    const int rounds = count > 3 ? std::atoi(words[3]) : real ? 60 : 3;
    HWND window = CreateWindowA("STATIC", "lamps_card", WS_POPUP, 0, 0, kSide, kSide, 0, 0, GetModuleHandleA(0), 0);        // never shown
    bf2rhi::DeviceDesc desc;
    desc.software = !real;
    desc.debugLayer = true;
    desc.gpuValidation = !real;
    std::string error;
    std::unique_ptr<bf2rhi::Device> gpu = bf2rhi::createD3D12Device(desc, error);
    if (!gpu)
    {
        desc.debugLayer = desc.gpuValidation = false;       // Windows without its Graphics Tools
        std::printf("     no debug layer: %s\n", error.c_str());
        gpu = bf2rhi::createD3D12Device(desc, error);
    }
    if (!gpu) return std::printf("no Direct3D 12: %s\n", error.c_str()), 2;
    std::printf("     on %s\n", gpu->adapterName().c_str());
    bf2gfx11::setRendererInUse("dx12");
    D3DPRESENT_PARAMETERS p = {};
    p.BackBufferWidth = p.BackBufferHeight = kSide;
    p.BackBufferFormat = D3DFMT_A8R8G8B8;
    p.BackBufferCount = 1;
    p.SwapEffect = D3DSWAPEFFECT_DISCARD;
    p.hDeviceWindow = window;
    p.Windowed = TRUE;
    Card card;
    card.device = new bf2d9::Device(static_cast<bf2d9::Direct3D*>(bf2d9::createDirect3D9(false, true)), std::move(gpu));
    if (!card.device->init(window, p)) return std::printf("no device\n"), 2;
    IDirect3DDevice9* const device = card.device;

    // The level and its tree.
    std::vector<float> corners;
    level(corners, count > 4 ? std::atoi(words[4]) : 1000);
    FaceTree tree;
    const int many = static_cast<int>(corners.size() / 9);
    std::vector<unsigned> colours(many, 0x8090a0u);
    buildFaceTree(&corners[0], &colours[0], many, tree);
    IDirect3DVertexBuffer9* const nodes = bf2gfx11::makeStorage(device, static_cast<unsigned>(tree.nodes.size() * sizeof(TreeNode)));
    IDirect3DVertexBuffer9* const faces = bf2gfx11::makeStorage(device, static_cast<unsigned>(tree.faces.size() * sizeof(TreeFace)));
    bf2gfx11::writeStorage(device, nodes, 0, &tree.nodes[0], static_cast<unsigned>(tree.nodes.size() * sizeof(TreeNode)));
    bf2gfx11::writeStorage(device, faces, 0, &tree.faces[0], static_cast<unsigned>(tree.faces.size() * sizeof(TreeFace)));
    std::printf("     %d faces, %u nodes\n", many, static_cast<unsigned>(tree.nodes.size()));

    // One lamp in the room, which reaches 20 metres, in all cells that it reaches.
    const float lamp[3] = { 0, 2, 0 }, reach = 20.0f, cell[3] = { 4, 16, 64 };
    std::vector<float> data;
    std::vector<unsigned> cells(kCells, 0u);
    const int size[3] = { 32, 16, 32 };
    auto put = [&data](float x, float y, float z, float w) { data.push_back(x); data.push_back(y); data.push_back(z); data.push_back(w); };
    for (int l = 0; l < 3; ++l) put(-16 * cell[l], -8 * cell[l], -16 * cell[l], 1 / cell[l]);
    put(1, 8, 3, 0);
    const float step[3] = { 2, 6, 18 };
    float grids[3][4];
    for (int g = 0; g < 3; ++g)
    {
        const float where[4] = { -12.0f, -6.0f, -12.0f, step[g] };
        std::memcpy(grids[g], where, sizeof(where));
        put(where[0], where[1], where[2], where[3]);
    }
    put(2, 1, 1.6f, 1.6f);
    put(lamp[0], lamp[1], lamp[2], 1 / (reach * reach));
    put(3, 2.5f, 2, 0);
    put(0, 0, 0, -1);
    put(reach, asFloat(1u), asFloat(7u), 0);
    for (int l = 0; l < 3; ++l)
        for (int z = 0; z < size[2]; ++z) for (int y = 0; y < size[1]; ++y) for (int x = 0; x < size[0]; ++x)
        {
            const float low[3] = { (x - 16) * cell[l], (y - 8) * cell[l], (z - 16) * cell[l] };
            float away = 0;
            for (int k = 0; k < 3; ++k) { const float d = lamp[k] < low[k] ? low[k] - lamp[k] : lamp[k] > low[k] + cell[l] ? lamp[k] - low[k] - cell[l] : 0; away += d * d; }
            if (away >= reach * reach) continue;
            cells[((l * 32 + z) * 16 + y) * 32 + x] = (static_cast<unsigned>(cells.size() - kCells) << 8) | 1u;
            cells.push_back(0u);
        }
    IDirect3DVertexBuffer9* const dataBuffer = bf2gfx11::makeStorage(device, (8 + 513 * 4) * 16);
    IDirect3DVertexBuffer9* const cellBuffer = bf2gfx11::makeStorage(device, (kCells + kNames) * 4);
    IDirect3DVertexBuffer9* const wallBuffer = bf2gfx11::makeStorage(device, 64 * kWallSide * kWallSide * 2 + 8 * 256 * 256 * 2);
    bf2gfx11::writeStorage(device, dataBuffer, 0, &data[0], static_cast<unsigned>(data.size() * 4));
    bf2gfx11::writeStorage(device, cellBuffer, 0, &cells[0], static_cast<unsigned>(std::min(cells.size(), std::size_t(kCells + kNames)) * 4));

    // The surfaces first, as in the first pictures of a level: nothing is shared yet, then the lists without probes.
    bf2gfx11::setSharedText("bf2_lamps", textOf("openbf2_lamps.hlsl") + "\n");
    std::vector<char> effect(1 << 16);
    std::snprintf(&effect[0], effect.size(), kEffect, static_cast<unsigned>(std::chrono::system_clock::now().time_since_epoch().count() / 10000 % 100000), textOf("openbf2_lamps.fxh").c_str());      // no driver has seen it before
    ID3DXBuffer* errors = 0;
    const std::chrono::steady_clock::time_point compiles = std::chrono::steady_clock::now();
    if (FAILED(bf2d9_D3DXCreateEffect(device, &effect[0], static_cast<UINT>(std::strlen(&effect[0])), 0, 0, 0, 0, &card.effect, &errors)))
        return std::printf("FAIL the effect: %s\n", errors ? static_cast<const char*>(errors->GetBufferPointer()) : "?"), 1;
    std::printf("     the effect: %.0f ms\n", std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - compiles).count());
    device->CreateRenderTarget(kSide, kSide, D3DFMT_A16B16G16R16F, D3DMULTISAMPLE_NONE, 0, FALSE, &card.target, 0);
    device->CreateOffscreenPlainSurface(kSide, kSide, D3DFMT_A16B16G16R16F, D3DPOOL_SYSTEMMEM, &card.memory, 0);
    IDirect3DTexture9* paint = 0;
    device->CreateTexture(4, 4, 1, 0, D3DFMT_A8R8G8B8, D3DPOOL_MANAGED, &paint, 0);
    card.effect->SetTexture("Paint", paint);
    const float none = std::numeric_limits<float>::quiet_NaN();
    const float places[][3] = { { 2, 0, 0 }, { 0, 0, 9 }, { 300, 5, 0 }, { 1500, 0, 0 }, { 0, 700, 0 }, { 1.0e9f, -3.0e8f, 5 }, { none, none, none } };
    const char* const names[] = { "in the room", "behind the wall", "300 m away", "outside of all grids, 1500 m away", "outside of all grids, 700 m up", "a million kilometres away", "nowhere" };
    auto look = [&](const char* when) {
        for (unsigned i = 0; i < sizeof(places) / sizeof(places[0]); ++i)
            for (const char* technique : { "Lamps", "Round" })
            {
                const D3DXVECTOR4 c = card.at(technique, places[i][0], places[i][1], places[i][2], 0, 1, 0);
                std::printf("     %-18s %-5s %-34s %.3f %.3f %.3f\n", when, technique, names[i], c.x, c.y, c.z);
                if (!(c.w == 1.0f)) { ++g_wrong; std::printf("FAIL nothing was drawn there\n"); }
            }
    };
    for (const char* technique : { "Plain", "Lamps", "Round" })
    {
        const std::chrono::steady_clock::time_point begins = std::chrono::steady_clock::now();
        card.at(technique, 0, 0, 0, 0, 1, 0);
        std::printf("     %s: %.0f ms until the driver has it\n", technique, std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - begins).count());
    }
    look("nothing shared");
    IDirect3DTexture9 *light = 0, *far_ = 0;
    {
        IDirect3DVertexBuffer9* const buffers[3] = { dataBuffer, cellBuffer, wallBuffer };
        IDirect3DBaseTexture9* const textures[3] = { 0, 0, 0 };
        bf2gfx11::shareWithDraws(device, buffers, textures);
    }
    check(std::fabs(card.at("Lamps", 1500, 0, 0, 0, 1, 0).x) < 0.001f, "no light where no grid is");

    // The walls about the lamp, then rounds of the probes.
    std::unique_ptr<bf2gfx11::CardProgram> walls = bf2gfx11::makeProgram(device, textOf("openbf2_lampwalls.hlsl"), error);
    check(walls != 0, walls ? "openbf2_lampwalls.hlsl" : error.c_str());
    std::unique_ptr<bf2gfx11::CardProgram> probes = bf2gfx11::makeProgram(device, textOf("openbf2_probes.hlsl"), error);
    check(probes != 0, probes ? "openbf2_probes.hlsl" : error.c_str());
    if (!walls || !probes) return 1;
    {
        struct { float place[4]; float reach, clear; unsigned slot, nodes, low, none[3]; } run = { { lamp[0], lamp[1], lamp[2], 0 }, reach, 0.6f, 0, static_cast<unsigned>(tree.nodes.size()), 0, {} };
        IDirect3DVertexBuffer9* const buffers[3] = { wallBuffer, nodes, faces };
        IDirect3DBaseTexture9* const reads[4] = { 0, 0, 0, 0 };
        check(bf2gfx11::runProgram(device, *walls, buffers, 3u, reads, &run, sizeof(run), 8, 16), "the walls about the lamp");
    }
    IDirect3DVertexBuffer9* const lightTexels = bf2gfx11::makeStorage(device, kLightRow * kAcross * kGrids * kLightSide);
    IDirect3DVertexBuffer9* const farTexels = bf2gfx11::makeStorage(device, kFarRow * kAcross * kGrids * kFarSide);
    IDirect3DVertexBuffer9* const known = bf2gfx11::makeStorage(device, kAcross * kHigh * kAcross * kGrids * 4);
    device->CreateTexture(kLightRow / 8, kAcross * kGrids * kLightSide, 1, 0, D3DFMT_A16B16G16R16F, D3DPOOL_DEFAULT, &light, 0);
    device->CreateTexture(kFarRow / 4, kAcross * kGrids * kFarSide, 1, 0, D3DFMT_G16R16F, D3DPOOL_DEFAULT, &far_, 0);
    const std::chrono::steady_clock::time_point begins = std::chrono::steady_clock::now();
    for (int round = 0; round < rounds; ++round)
    {
        struct { float corner[4], sun[4], sunColour[4], skyColour[4]; unsigned what[4]; float turn[4], grids[3][4]; } run = {
            {}, { 0.5f, 0.7071f, 0.5f, 90 }, { 1, 0.95f, 0.8f, 0.08f }, { 0.3f, 0.35f, 0.45f, 10 }, { 0, 0, static_cast<unsigned>(tree.nodes.size()), 1 }, {}, {} };
        std::memcpy(run.grids, grids, sizeof(grids));
        const float a = 1.7f * round, turn[4] = { std::sin(a) * 0.6f, std::cos(a) * 0.6f, std::sin(a * 0.7f) * 0.5f, 0 };
        std::memcpy(run.turn, turn, sizeof(turn));
        run.turn[3] = std::sqrt(std::max(0.0f, 1 - turn[0] * turn[0] - turn[1] * turn[1] - turn[2] * turn[2]));
        IDirect3DVertexBuffer9* const buffers[8] = { lightTexels, nodes, faces, farTexels, known, dataBuffer, cellBuffer, wallBuffer };
        IDirect3DBaseTexture9* const reads[4] = { light, far_, 0, 0 };
        for (int g = 0; g < 3; ++g)
        {
            std::memcpy(run.corner, grids[g], sizeof(run.corner));
            run.what[0] = static_cast<unsigned>(g);
            for (int row = 0; row < kAcross; row += real ? kAcross : 4)
            {
                run.what[1] = static_cast<unsigned>(row);
                if (!bf2gfx11::runProgram(device, *probes, buffers, 8u, reads, &run, sizeof(run), kAcross * kHigh, real ? kAcross : 4)) ++g_wrong;
            }
        }
        for (int g = 0; g < 3; ++g)
        {
            bf2gfx11::storageToTexture(device, lightTexels, g * kAcross * kLightSide * kLightRow, kLightRow, light, 0, g * kAcross * kLightSide, kLightRow / 8, kAcross * kLightSide);
            bf2gfx11::storageToTexture(device, farTexels, g * kAcross * kFarSide * kFarRow, kFarRow, far_, 0, g * kAcross * kFarSide, kFarRow / 4, kAcross * kFarSide);
        }
        IDirect3DVertexBuffer9* const shared[3] = { dataBuffer, cellBuffer, wallBuffer };
        IDirect3DBaseTexture9* const textures[3] = { light, far_, 0 };
        bf2gfx11::shareWithDraws(device, shared, textures);
        card.at("Round", 0, 0, 0, 0, 1, 0);         // waits for the card
    }
    std::printf("     %d rounds of all probes in %.0f ms\n", rounds, std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - begins).count());
    look("all of it");
    const float inside = card.at("Lamps", 2, 0.01f, 0, 0, 1, 0).x, outside = card.at("Lamps", 0, 0.01f, 9, 0, 1, 0).x, door = card.at("Lamps", 8, 0.01f, 0, 0, 1, 0).x;
    std::printf("     the lamp: %.3f in the room, %.3f behind the wall, %.3f before the door\n", inside, outside, door);
    check(inside > 0.1f, "the lamp lights its room");
    check(outside < 0.02f * inside, "and not what lies behind the wall");
    check(door > 10.0f * std::max(outside, 0.0001f), "but what lies before the door");
    // Geom/Lamps/Movers.cpp: a soldier of two capsules between the lamp and the floor at 2.5/0/0, and a crate, turned by a quarter, before what lies at 0/0/-3.
    {
        std::unique_ptr<bf2gfx11::CardProgram> movers = bf2gfx11::makeProgram(device, textOf("openbf2_lampmovers.hlsl"), error);
        check(movers != 0, movers ? "openbf2_lampmovers.hlsl" : error.c_str());
        if (!movers) return 1;
        std::vector<float> crate;
        box(crate, -0.4f, -0.4f, -0.4f, 0.4f, 0.4f, 0.4f);
        FaceTree its;
        const std::vector<unsigned> none_(crate.size() / 9, 0u);
        buildFaceTree(&crate[0], &none_[0], static_cast<int>(crate.size() / 9), its);
        // Behind another one in the buffers, as they lie there.
        const unsigned before = 5, facesBefore = 7;
        for (TreeNode& node : its.nodes) { node.next += before; if (node.faces) node.faces += facesBefore << 4; }
        IDirect3DVertexBuffer9* const itsNodes = bf2gfx11::makeStorage(device, 4096);
        IDirect3DVertexBuffer9* const itsFaces = bf2gfx11::makeStorage(device, 4096);
        IDirect3DVertexBuffer9* const things = bf2gfx11::makeStorage(device, 4096);
        bf2gfx11::writeStorage(device, itsNodes, before * sizeof(TreeNode), &its.nodes[0], static_cast<unsigned>(its.nodes.size() * sizeof(TreeNode)));
        bf2gfx11::writeStorage(device, itsFaces, facesBefore * sizeof(TreeFace), &its.faces[0], static_cast<unsigned>(its.faces.size() * sizeof(TreeFace)));
        struct Thing { float a[4], b[4], c[4]; unsigned what[4]; };
        const Thing all[3] = {
            { { 1.25f, 0.6f, 0, 0.3f }, { 1.25f, 1.1f, 0, 0 }, { 1.25f, 0.9f, 0, 1.0f }, { 0, 2, 0, 0 } },
            { { 1.25f, 1.1f, 0, 0.2f }, { 1.25f, 1.2f, 0, 0 }, { 1.25f, 0.9f, 0, 1.0f }, { 0, 1, 0, 0 } },
            // its x looks along the z of the world: rows from the world into its own space, with the crate at 0/1/-1.5
            { { 0, 0, 1, 1.5f }, { 0, 1, 0, -1 }, { -1, 0, 0, 0 }, { 1, before, before + static_cast<unsigned>(its.nodes.size()), 0 } } };
        bf2gfx11::writeStorage(device, things, 0, all, sizeof(all));
        struct { float place[4]; float reach, clear; unsigned first, from, count, none[3]; } run = { { lamp[0], lamp[1], lamp[2], 0 }, reach, 0.15f, 64 * kWallSide * kWallSide / 2 + 3 * 256 * 256 / 2, 0, 3, {} };
        IDirect3DVertexBuffer9* const buffers[4] = { wallBuffer, itsNodes, itsFaces, things };
        IDirect3DBaseTexture9* const reads[4] = { 0, 0, 0, 0 };
        const float free[4] = { card.at("Lamps", 2.5f, 0.01f, 0, 0, 1, 0).x, card.at("Lamps", 0, 0.01f, -3, 0, 1, 0).x, card.at("Lamps", 2.5f, 0.01f, 2.5f, 0, 1, 0).x, card.at("Lamps", -2.5f, 0.01f, 0, 0, 1, 0).x };
        check(bf2gfx11::runProgram(device, *movers, buffers, 4u, reads, &run, sizeof(run), 16, 32), "who stands in its light");
        const float with[4] = { reach, asFloat(1u), asFloat(7u), asFloat(4u) };
        bf2gfx11::writeStorage(device, dataBuffer, (8 + 3) * 16, with, sizeof(with));
        const float held_[4] = { card.at("Lamps", 2.5f, 0.01f, 0, 0, 1, 0).x, card.at("Lamps", 0, 0.01f, -3, 0, 1, 0).x, card.at("Lamps", 2.5f, 0.01f, 2.5f, 0, 1, 0).x, card.at("Lamps", -2.5f, 0.01f, 0, 0, 1, 0).x };
        std::printf("     behind a soldier %.3f of %.3f, behind a crate %.3f of %.3f, beside them %.3f of %.3f and %.3f of %.3f\n", held_[0], free[0], held_[1], free[1], held_[2], free[2], held_[3], free[3]);
        check(free[0] > 0.05f && held_[0] < 0.1f * free[0], "a soldier throws a shadow");
        check(free[1] > 0.05f && held_[1] < 0.1f * free[1], "a crate that stands askew as well");
        check(std::fabs(held_[2] - free[2]) < 0.02f * free[2] && std::fabs(held_[3] - free[3]) < 0.02f * free[3], "beside them it is as bright as before");
        // The same lamp as a line along x, two metres long, whose middle is where it was.
        const float line[8] = { 0, 0, 0, 0, reach + 1, asFloat(0u), asFloat(15u), 0 }, end[4] = { lamp[0] - 1, lamp[1], lamp[2], 1 / (reach * reach) }, along[4] = { 2, 0, 0, 0 };
        bf2gfx11::writeStorage(device, dataBuffer, 8 * 16, end, sizeof(end));
        bf2gfx11::writeStorage(device, dataBuffer, (8 + 2) * 16, along, sizeof(along));
        bf2gfx11::writeStorage(device, dataBuffer, (8 + 3) * 16, line + 4, 16);
        const float under[3] = { card.at("Lamps", -0.9f, 0.01f, 0, 0, 1, 0).x, card.at("Lamps", 0, 0.01f, 0, 0, 1, 0).x, card.at("Lamps", 0.9f, 0.01f, 0, 0, 1, 0).x };
        std::printf("     under a line: %.3f %.3f %.3f\n", under[0], under[1], under[2]);
        check(under[1] > 0.1f && std::fabs(under[0] - under[1]) < 0.02f * under[1] && std::fabs(under[2] - under[1]) < 0.02f * under[1], "a line is as bright all along it");
        bf2gfx11::writeStorage(device, dataBuffer, 0, &data[0], static_cast<unsigned>(data.size() * 4));
        look("with what moves");
    }
    // Geom/ParticleSystem/CardParticles.cpp: a shell bursts on the floor of the room, and throws clods to its ceiling, at 20 pictures a second. The run writes where they are; the lamp's buffer is read by nobody just now.
    {
        std::unique_ptr<bf2gfx11::CardProgram> clods = bf2gfx11::makeProgram(device, textOf("openbf2_cardparticles.hlsl"), error);
        std::unique_ptr<bf2gfx11::CardProgram> count_ = bf2gfx11::makeProgram(device, kWhere, error);
        check(clods && count_, clods && count_ ? "openbf2_cardparticles.hlsl" : error.c_str());
        if (!clods || !count_) return 1;
        const unsigned kMade = 16, kAll = 512;
        struct Run
        {
            float view[16], eye[4], rays[3][4], depth[4], pull[4], pullOver[4], airOver[4], round[4], bounce[4], wind[4], source[4], more[4], apart[4];
            unsigned place[4], born[4], level[4];
            float off[4], made[kMade][16];
        };
        static Run run;
        std::memset(&run, 0, sizeof(run));
        for (int i = 0; i < 4; ++i) run.view[5 * i] = 1;
        const float picture = 0.05f;
        run.eye[1] = 1; run.eye[2] = -300; run.eye[3] = picture;
        run.pull[0] = -9.8f; run.pull[3] = 1; run.pullOver[3] = run.airOver[3] = 1;
        run.round[1] = 1; run.round[3] = 1;
        run.bounce[0] = 0.22f; run.bounce[1] = 0.55f; run.bounce[2] = 9; run.bounce[3] = -50;
        run.apart[0] = 0.16f; run.apart[1] = 0.35f; run.apart[2] = 0.12f; run.apart[3] = 0.35f;
        run.source[1] = 0.05f;
        run.more[3] = 1;
        run.place[1] = kAll - 1; run.place[3] = kAll;
        run.born[0] = kAll; run.born[1] = kMade; run.born[2] = 1;
        run.level[0] = static_cast<unsigned>(tree.nodes.size());
        run.off[1] = 0.3f;
        for (unsigned i = 0; i < kMade; ++i)
        {
            const float turn = 6.2831853f * i / kMade, lean = 0.6f * (i % 4) / 3.0f, swift = 9.0f + i % 5;
            float* const one = run.made[i];
            one[0] = 0.3f * std::cos(turn); one[1] = 0.1f; one[2] = 0.3f * std::sin(turn); one[3] = 0;
            one[4] = swift * std::sin(lean) * std::cos(turn); one[5] = swift * std::cos(lean); one[6] = swift * std::sin(lean) * std::sin(turn); one[7] = 6;
            one[15] = 64;
        }
        IDirect3DVertexBuffer9* const all = bf2gfx11::makeStorage(device, kAll * 64);
        const D3DXVECTOR4 bright = card.at("Lamps", 2, 0.01f, 0, 0, 1, 0);          // of a lamp of 3, 2.5 and 2
        IDirect3DVertexBuffer9* const buffers[3] = { all, nodes, faces };
        IDirect3DBaseTexture9* const reads[4] = { 0, 0, 0, 0 };
        for (int turn = 0; turn < 40; ++turn)
        {
            run.round[2] = turn * picture;
            if (!bf2gfx11::runProgram(device, *clods, buffers, 3u, reads, &run, sizeof(run), kAll / 64, 1)) check(false, "clods in a room");
            run.born[0] = 0;
            ++run.born[2];
            if (turn == 7 || turn == 39)
            {
                // How many are above the ceiling, beside the room, in it: as the light of the lamp, which one can read.
                IDirect3DVertexBuffer9* const both[2] = { all, dataBuffer };
                const unsigned number[4] = { kAll, 0, 0, 0 };
                if (!bf2gfx11::runProgram(device, *count_, both, 2u, reads, number, sizeof(number), 1, 1)) check(false, "where the clods are");
                const D3DXVECTOR4 where = card.at("Lamps", 2, 0.01f, 0, 0, 1, 0);
                const float above = where.x / bright.x * 3, beside = where.y / bright.y * 2.5f, in = where.z / bright.z * 2;
                std::printf("     of %u clods after %.1f s: %.0f above the ceiling, %.0f beside the room, %.0f in it\n", kAll, (turn + 1) * picture, above, beside, in);
                check(above < 1 && in > 0.5f * kAll, "the ceiling holds them");
            }
        }
        bf2gfx11::writeStorage(device, dataBuffer, 0, &data[0], static_cast<unsigned>(data.size() * 4));
    }
    const float room = card.at("Round", -2, 0.01f, 2, 0, 1, 0).x, field = card.at("Round", 9, 0.01f, 9, 0, 1, 0).x;
    // Where light maps count, what comes back is held to them.
    const float held[4] = { 1, 1, 1.6f, 1.6f };
    bf2gfx11::writeStorage(device, dataBuffer, 7 * 16, held, static_cast<unsigned>(sizeof(held)));
    const float kept = card.at("Round", -2, 0.01f, 2, 0, 1, 0).x;
    std::printf("     from all sides: %.3f in the room, %.3f on the field; %.3f in the room where light maps count\n", room, field, kept);
    check(field > kept, "a room has less of the sky than the field");
    check(room > kept, "and without a light map it has all that its lamp gives back");
    check(SUCCEEDED(device->Present(0, 0, 0, 0)) && SUCCEEDED(device->TestCooperativeLevel()), "the card is still there");
    int said = 0;
    for (const std::string& message : card.device->gpu().debugMessages())
        if (++said < 12) std::printf("FAIL %s\n", message.substr(0, 400).c_str());
    g_wrong += said;
    std::printf("%d wrong\n", g_wrong);
    return g_wrong ? 1 : 0;
}
