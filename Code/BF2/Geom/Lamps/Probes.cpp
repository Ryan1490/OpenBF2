// [CHOSEN, not recovered] See Probes.h and docs/lamps.md.

#ifdef BF2_IMAGE_RENDDX9

#include "../../../RendDX9Abi/PluginAbi.h"
#include "Probes.h"
#include "CardText.h"
#include "LevelTree.h"

#include "../XpLightManager.h"
#include "../../Platform/Gfx11/CardPrograms.h"
#include "../../RendDX9/RendDX9Base.h"
#include "../../../RendDX9Abi/D3dx9Sdk.h"
#include "../../../RendDX9Abi/Frontier.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <memory>
#include <random>
#include <vector>

#undef min
#undef max

namespace dice {
namespace hfe {
namespace geom {
extern LightManager* g_LightManager;
namespace lamps {
namespace probes {

namespace {

// As openbf2_probelook.hlsl has them.
const int kAcross = 24, kHigh = 12, kLightSide = 8, kFarSide = 16;
const unsigned kLightWide = kAcross * kHigh * kLightSide, kFarWide = kAcross * kHigh * kFarSide;       // texels; a row of either is 18432 bytes
const unsigned kLightRow = kLightWide * 8, kFarRow = kFarWide * 4;
const float kStep[Grids] = { 2.0f, 6.0f, 18.0f };               // metres between two probes
const int   kRows[Grids] = { 2, 1, 1 };                         // of the ground that are worked at in one picture: 288 probes each
const float kLongest = 90.0f, kSkyFrom = 10.0f;                 // metres of a line; from which on a wall does not hide the sky any more, as in the light maps of the game

struct Run                                                      // openbf2_probes.hlsl
{
    float    corner[4], sun[4], sunColour[4], skyColour[4];
    unsigned what[4];
    float    turn[4], grids[Grids][4];
};

struct State
{
    bool failed = false, begun = false;
    std::unique_ptr<bf2gfx11::CardProgram> program;
    IDirect3DVertexBuffer9* lightTexels = 0;
    IDirect3DVertexBuffer9* farTexels = 0;
    IDirect3DVertexBuffer9* known = 0;
    IDirect3DTexture9*      light = 0;
    IDirect3DTexture9*      far_ = 0;
    int      row[Grids] = {};
    float    grids[Grids][4] = {};
    unsigned rounds = 0;                                        // of the first grid since the level began
    std::mt19937 random;
};
State s;

IDirect3DDevice9* device() { return static_cast<IDirect3DDevice9*>(dx9rend::renderDevice()); }

template <class T> void drop(T*& what)
{
    if (what) what->Release();
    what = 0;
}

bool ready()
{
    if (s.failed)
        return false;
    if (s.program)
        return true;
    std::string error;
    const std::string text = cardText("openbf2_probes.hlsl");
    if (!text.empty())
        s.program = bf2gfx11::makeProgram(device(), text, error);
    s.lightTexels = bf2gfx11::makeStorage(device(), kLightRow * kAcross * Grids * kLightSide);
    s.farTexels = bf2gfx11::makeStorage(device(), kFarRow * kAcross * Grids * kFarSide);
    s.known = bf2gfx11::makeStorage(device(), kAcross * kHigh * kAcross * Grids * 4);
    device()->CreateTexture(kLightWide, kAcross * Grids * kLightSide, 1, 0, D3DFMT_A16B16G16R16F, D3DPOOL_DEFAULT, &s.light, 0);
    device()->CreateTexture(kFarWide, kAcross * Grids * kFarSide, 1, 0, D3DFMT_G16R16F, D3DPOOL_DEFAULT, &s.far_, 0);
    s.failed = !s.program || !s.lightTexels || !s.farTexels || !s.known || !s.light || !s.far_;
    if (s.failed)
        ::renddx9abi::logf("Lamps: the light about the player is not worked out: %s", error.empty() ? "no room on the graphics card, or a shader is missing" : error.c_str());
    return !s.failed;
}

} // namespace

bool frame(const Vec3& eye, float, IDirect3DVertexBuffer9* lamps, IDirect3DVertexBuffer9* cells, IDirect3DVertexBuffer9* walls)
{
    if (!leveltree::number() || !ready())
        return false;
    if (!s.begun)
    {
        const std::vector<unsigned> nothing(kAcross * kHigh * kAcross * Grids, 0u);      // what they know is of another level
        bf2gfx11::writeStorage(device(), s.known, 0, &nothing[0], static_cast<unsigned>(nothing.size() * 4));
        s.begun = true;
    }
    static const int kSize[3] = { kAcross, kHigh, kAcross };
    const float place[3] = { eye.x, eye.y, eye.z };
    Run run = Run();
    for (int g = 0; g < Grids; ++g)
    {
        for (int k = 0; k < 3; ++k) s.grids[g][k] = std::floor(place[k] / kStep[g] + 0.5f) - kSize[k] / 2;
        s.grids[g][3] = kStep[g];
    }
    std::memcpy(run.grids, s.grids, sizeof(run.grids));
    const Vec3  from = g_LightManager->getSunDirection();
    const float length = std::max(std::sqrt(from.x * from.x + from.y * from.y + from.z * from.z), 0.001f);
    run.sun[0] = -from.x / length; run.sun[1] = -from.y / length; run.sun[2] = -from.z / length; run.sun[3] = kLongest;
    // As a wall of the level gets them. Its paint is half of what it throws back (rashaderstm.fx), and the colours of the faces are all of it.
    const Vec3& sun = g_LightManager->getStaticSunColor();
    const Vec3& sky = g_LightManager->getStaticSkyColor();
    const float sunColour[4] = { sun.x, sun.y, sun.z, 0.08f }, skyColour[4] = { sky.x, sky.y, sky.z, kSkyFrom };
    std::memcpy(run.sunColour, sunColour, sizeof(sunColour));
    std::memcpy(run.skyColour, skyColour, sizeof(skyColour));
    std::normal_distribution<float> bell;
    float all = 0.0f;
    for (float& t : run.turn) { t = bell(s.random); all += t * t; }
    for (float& t : run.turn) t /= std::sqrt(std::max(all, 1.0e-6f));
    IDirect3DVertexBuffer9* const buffers[8] = { s.lightTexels, leveltree::nodes(), leveltree::faces(), s.farTexels, s.known, lamps, cells, walls };
    IDirect3DBaseTexture9* const  before[4] = { s.light, s.far_, 0, 0 };
    run.what[2] = leveltree::nodeCount();
    run.what[3] = lamps && cells && walls ? 1u : 0u;
    // The first pictures of a level: all of it, a little coarser than it will be.
    const int times = s.rounds < 3 ? 4 : 1;
    int       begin[Grids], count[Grids];
    for (int g = 0; g < Grids; ++g)
    {
        begin[g] = s.row[g];
        count[g] = std::min(kRows[g] * times, kAcross);
        std::memcpy(run.corner, s.grids[g], sizeof(run.corner));
        run.what[0] = static_cast<unsigned>(g);
        run.what[1] = static_cast<unsigned>(s.row[g]);
        bf2gfx11::runProgram(device(), *s.program, buffers, 8u, before, &run, sizeof(run), kAcross * kHigh, static_cast<unsigned>(count[g]));
        s.row[g] = (s.row[g] + count[g]) % kAcross;
        if (g == 0 && s.row[g] < begin[g] + (s.row[g] ? 0 : 1)) ++s.rounds;
    }
    for (int g = 0; g < Grids; ++g)
        for (int left = count[g], at = begin[g]; left > 0;)
        {
            const int rows = std::min(left, kAcross - at);
            const unsigned y = static_cast<unsigned>(g * kAcross + at), high = static_cast<unsigned>(rows);
            bf2gfx11::storageToTexture(device(), s.lightTexels, y * kLightSide * kLightRow, kLightRow, s.light, 0, y * kLightSide, kLightWide, high * kLightSide);
            bf2gfx11::storageToTexture(device(), s.farTexels, y * kFarSide * kFarRow, kFarRow, s.far_, 0, y * kFarSide, kFarWide, high * kFarSide);
            left -= rows;
            at = 0;
        }
    return s.rounds > 0;
}

const float (&grids())[Grids][4] { return s.grids; }
IDirect3DBaseTexture9* light() { return s.light; }
IDirect3DBaseTexture9* far_() { return s.far_; }

std::string state()
{
    char text[120];
    std::snprintf(text, sizeof(text), "%s, %u rounds of the near probes", s.failed ? "no probes" : s.program ? "probes" : "no probes yet", s.rounds);
    return text;
}

void forgetLevel()
{
    s.rounds = 0;
    s.begun = false;
}

void releaseDeviceObjects()
{
    s.program.reset();
    drop(s.lightTexels);
    drop(s.farTexels);
    drop(s.known);
    drop(s.light);
    drop(s.far_);
    s.failed = s.begun = false;
    s.rounds = 0;
}

} // namespace probes
} // namespace lamps
} // namespace geom
} // namespace hfe
} // namespace dice

#endif // BF2_IMAGE_RENDDX9
