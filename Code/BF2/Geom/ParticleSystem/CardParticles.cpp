// [CHOSEN, not recovered] See CardParticles.h and docs/effects.md, "On the graphics card".

#ifdef BF2_IMAGE_RENDDX9

#include "../../../RendDX9Abi/PluginAbi.h"
#include "CardParticles.h"

#include "../HemiMapManager/HemiMapManager.h"
#include "../Lamps/CardText.h"
#include "../Lamps/LevelTree.h"
#include "../XpLightManager.h"
#include "../../Core/DepthMode.h"
#include "../../Platform/Gfx11/CardPrograms.h"
#include "../../RendDX9/EngineShaderCompiler.h"
#include "../../RendDX9/RendDX9Base.h"
#include "../../RendDX9/SceneDepth.h"
#include "../../RendDX9/ShaderLoading.h"
#include "../../RendDX9/ShaderParameter.h"
#include "../../RendDX9/Texture.h"
#include "../../RendMisc/IRenderView.h"
#include "../../../RendDX9Abi/D3dx9Sdk.h"
#include "../../../RendDX9Abi/EngineFile.h"
#include "../../../RendDX9Abi/Frontier.h"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <deque>
#include <map>
#include <memory>
#include <string>
#include <vector>

#undef min
#undef max

namespace dice {
namespace hfe {
namespace dx9rend {
extern void* g_raShaderConstants;       // RenderQueues.cpp
extern void* g_rendererBase;
extern void* g_shaderManager;
void  vertexDeclarationBind(void* wrapper);
void* effectD3dxHandle(void* effect);
void  rendererDrawIndexedPrimitive(unsigned int primCount, unsigned int type, int baseVertex, unsigned int minIndex, unsigned int numVertices, unsigned int startIndex);
}
namespace geom {
extern LightManager* g_LightManager;
namespace cardparticles {
namespace {

const unsigned int kRoom = 1u << 18;        // particles in all, 16 MB of the graphics card
const unsigned int kMostRoom = 1u << 15;    // of one template
const unsigned int kMostMade = 1000;        // of one template in one picture; openbf2_cardparticles.hlsl, MADE
const char kProgram[] = "openbf2_cardparticles.hlsl";

struct Particle { float place[4], speed[4], turn[4], rest[4]; };
static_assert(sizeof(Particle) == 64 && sizeof(Made) == sizeof(Particle), "both as openbf2_cardparticles.hlsl has them");

// Its constants, in this order.
struct Run
{
    float view[16], eye[4], rays[3][4], depth[4], pull[4], pullOver[4], airOver[4], round[4], bounce[4], wind[4], source[4], more[4], apart[4];
    unsigned int place[4], born[4], level[4];
    float off[4];
};

struct Batch { unsigned int many; double gone; };       // born together, and when the last of them is

struct Effect
{
    Kind         kind;
    bool         known;                     // its lines are those of now
    unsigned int first, room;               // in the buffer; the room is a power of two, 0 before there is any
    unsigned int oldest, many;              // the ring: the number of the oldest, and how many there are
    std::deque<Batch> batches;
    std::vector<Made> made;                 // since the last picture
    unsigned int born;                      // how many come of them
    Vec3         source, wind;
};

struct State
{
    bool asked, able, failed;
    std::unique_ptr<bf2gfx11::CardProgram> program;
    IDirect3DVertexBuffer9* particles;
    IDirect3DVertexBuffer9* corners;
    IDirect3DIndexBuffer9*  indices;
    void*                   declaration;
    dx9rend::Effect*        effect;
    unsigned int            taken;          // of the buffer
    unsigned int            runs;
    double                  now;            // seconds
    float                   since;          // the last picture
    bool                    moved;          // in this picture
    std::map<unsigned int, Effect> effects;
};
State g_state = State();
bool  g_wanted = true;

IDirect3DDevice9* device() { return static_cast<IDirect3DDevice9*>(dx9rend::renderDevice()); }

template <class T> void dropObject(T*& what)
{
    if (what)
        what->Release();
    what = 0;
}

void fail(const char* why)
{
    g_state.failed = true;
    ::renddx9abi::logf("Effects on the graphics card: %s; the engine makes those particles itself", why);
}

bool readyDraw()
{
    if (!g_state.effect && !dx9rend::engineshader::isThere("shaders/openbf2_cardparticles"))    // a mod with a manifest goes without: the loader would stop the game with a box
        return false;
    if (!g_state.effect)
        g_state.effect = static_cast<dx9rend::Effect*>(dx9rend::shaderManagerGetEffect(dx9rend::g_shaderManager, "shaders/openbf2_cardparticles"));
    if (!g_state.declaration)
    {
        const D3DVERTEXELEMENT9 elements[] = {
            { 0, 0, D3DDECLTYPE_FLOAT3, D3DDECLMETHOD_DEFAULT, D3DDECLUSAGE_POSITION, 0 },
            { 1, 0, D3DDECLTYPE_FLOAT4, D3DDECLMETHOD_DEFAULT, D3DDECLUSAGE_TEXCOORD, 0 },
            { 1, 16, D3DDECLTYPE_FLOAT4, D3DDECLMETHOD_DEFAULT, D3DDECLUSAGE_TEXCOORD, 1 },
            { 1, 32, D3DDECLTYPE_FLOAT4, D3DDECLMETHOD_DEFAULT, D3DDECLUSAGE_TEXCOORD, 2 },
            { 1, 48, D3DDECLTYPE_FLOAT4, D3DDECLMETHOD_DEFAULT, D3DDECLUSAGE_TEXCOORD, 3 },
            D3DDECL_END()
        };
        g_state.declaration = dx9rend::vertexDeclarationCreate(elements);
    }
    if (!g_state.corners)
    {
        static const float kCorners[4][3] = { { -1, 1, 0 }, { 1, 1, 0 }, { -1, -1, 0 }, { 1, -1, 0 } };
        static const unsigned short kIndices[6] = { 0, 1, 2, 2, 1, 3 };
        void* to = 0;
        if (FAILED(device()->CreateVertexBuffer(sizeof(kCorners), D3DUSAGE_WRITEONLY, 0, D3DPOOL_DEFAULT, &g_state.corners, 0)) || FAILED(g_state.corners->Lock(0, 0, &to, 0)))
            return false;
        std::memcpy(to, kCorners, sizeof(kCorners));
        g_state.corners->Unlock();
        if (FAILED(device()->CreateIndexBuffer(sizeof(kIndices), D3DUSAGE_WRITEONLY, D3DFMT_INDEX16, D3DPOOL_DEFAULT, &g_state.indices, 0)) || FAILED(g_state.indices->Lock(0, 0, &to, 0)))
            return false;
        std::memcpy(to, kIndices, sizeof(kIndices));
        g_state.indices->Unlock();
    }
    return g_state.effect && dx9rend::effectD3dxHandle(g_state.effect) && g_state.declaration && g_state.corners && g_state.indices;
}

// The program and the memory, when a mod has the first effect of this kind.
bool make()
{
    if (g_state.particles)
        return true;
    const std::string text = lamps::cardText(kProgram);
    if (text.empty())
    {
        fail("shaders/openbf2_cardparticles.hlsl or openbf2_lamptrace.hlsl is missing");
        return false;
    }
    std::string error;
    g_state.program = bf2gfx11::makeProgram(device(), text, error);
    if (!g_state.program)
    {
        fail(("its program was refused, " + error).c_str());
        return false;
    }
    g_state.particles = bf2gfx11::makeStorage(device(), kRoom * sizeof(Particle));
    if (!g_state.particles || !readyDraw())
    {
        fail(g_state.particles ? "shaders/openbf2_cardparticles.fx is missing or was refused" : "it has no memory left");
        return false;
    }
    return true;
}

bool roomFor(Effect& one, unsigned int more)
{
    if (one.room)
        return true;
    unsigned int room = 1024;
    while (room < kMostRoom && room < more * 8) room *= 2;
    while (room > 256 && g_state.taken + room > kRoom) room /= 2;
    if (g_state.taken + room > kRoom)
        return false;
    one.first = g_state.taken;
    one.room = room;
    g_state.taken += room;
    return true;
}

void age(Effect& one)
{
    while (!one.batches.empty() && one.batches.front().gone <= g_state.now)
    {
        one.oldest += one.batches.front().many;
        one.many -= one.batches.front().many;
        one.batches.pop_front();
    }
    if (!one.many)
        one.oldest = 0;
}

void copy4(float* to, float x, float y, float z, float w) { to[0] = x; to[1] = y; to[2] = z; to[3] = w; }

void move(const dx9rend::scenedepth::Frame* frame, dx9rend::IRenderView* view, float seconds)
{
    static std::vector<unsigned char> constants;
    const Mat4& camera = *view->getViewMatrixPtr();
    const Mat4& projection = *view->getProjectionMatrixPtr();
    const float across = 1.0f / projection.m[0], up = 1.0f / projection.m[5];
    Run run;
    std::memcpy(run.view, view->getViewProjectionMatrixPtr(), sizeof(run.view));
    copy4(run.eye, camera.m[12], camera.m[13], camera.m[14], seconds);
    copy4(run.rays[0], camera.m[0] * across, camera.m[1] * across, camera.m[2] * across, 0.0f);
    copy4(run.rays[1], camera.m[4] * up, camera.m[5] * up, camera.m[6] * up, 0.0f);
    copy4(run.rays[2], camera.m[8], camera.m[9], camera.m[10], 0.0f);
    const bool plain = bf2depth::reversed() || !dx9rend::modShaderRules().logDepth;
    copy4(run.depth, frame ? frame->zero : 0.0f, frame ? frame->metres : 0.0f, bf2depth::reversed() ? 1.0f : 0.0f, frame && plain ? 1.0f : 0.0f);
    const float water = *reinterpret_cast<const float*>(dx9rend::raShaderConstantsAt(0x1BC));
    for (std::map<unsigned int, Effect>::iterator i = g_state.effects.begin(); i != g_state.effects.end(); ++i)
    {
        Effect& one = i->second;
        age(one);
        unsigned int born = one.born;
        if (born && !roomFor(one, born))
            born = 0;
        born = std::min(born, one.room - one.many);
        const unsigned int made = born ? static_cast<unsigned int>(one.made.size()) : 0u;
        if (born)
        {
            float longest = one.kind.life;                              // fx.scale lets large ones live longer
            for (const Made& each : one.made) longest = std::max(longest, each.life - each.age);
            const Batch batch = { born, g_state.now + longest + one.kind.rest + 0.1 };
            one.batches.push_back(batch);
            one.many += born;
        }
        if (one.many)
        {
            const Kind& kind = one.kind;
            copy4(run.pull, kind.pull, kind.air, kind.turbulence, std::max(kind.eddy, 0.01f));
            std::memcpy(run.pullOver, kind.pullOver, sizeof(run.pullOver));
            std::memcpy(run.airOver, kind.airOver, sizeof(run.airOver));
            copy4(run.round, kind.vortex, std::max(kind.vortexRadius, 0.05f), static_cast<float>(std::fmod(g_state.now, 1000.0)), kind.bounces ? 1.0f : 0.0f);
            copy4(run.bounce, kind.normal, kind.along, kind.rest, water);
            copy4(run.wind, one.wind.x * kind.wind, one.wind.y * kind.wind, one.wind.z * kind.wind, 0.0f);
            copy4(run.source, one.source.x, one.source.y, one.source.z, 0.0f);
            copy4(run.more, kind.moreSize, kind.moreLight, kind.moreSpin, static_cast<float>(kind.pictures));
            copy4(run.apart, 0.16f, 0.35f, 0.12f, 0.35f);
            run.place[0] = one.first;
            run.place[1] = one.room - 1;
            run.place[2] = one.oldest & (one.room - 1);
            run.place[3] = one.many;
            run.born[0] = born;
            run.born[1] = std::max(made, 1u);
            run.born[2] = ++g_state.runs;
            run.born[3] = one.kind.kept ? 1u : 0u;
            run.level[0] = kind.bounces && lamps::leveltree::covers(one.source) ? lamps::leveltree::nodeCount() : 0u;
            run.level[1] = run.level[2] = run.level[3] = 0u;
            float way[3] = { 0.0f, 0.0f, 0.0f };
            for (unsigned int m = 0; m < made; ++m)
                for (int k = 0; k < 3; ++k) way[k] += one.made[m].speed[k];
            const float whole = std::sqrt(way[0] * way[0] + way[1] * way[1] + way[2] * way[2]), share = whole > 0.01f ? 0.3f / whole : 0.0f;
            copy4(run.off, way[0] * share, share > 0.0f ? way[1] * share : 0.3f, way[2] * share, 0.0f);
            constants.resize(sizeof(Run) + made * sizeof(Made));
            std::memcpy(&constants[0], &run, sizeof(Run));
            if (made)
                std::memcpy(&constants[sizeof(Run)], &one.made[0], made * sizeof(Made));
            IDirect3DVertexBuffer9* const writes[3] = { g_state.particles, run.level[0] ? lamps::leveltree::nodes() : 0, run.level[0] ? lamps::leveltree::faces() : 0 };
            IDirect3DBaseTexture9* const reads[4] = { frame ? frame->depth : 0, 0, 0, 0 };
            bf2gfx11::runProgram(device(), *g_state.program, writes, 3u, reads, &constants[0], static_cast<unsigned int>(constants.size()), (one.many + 63) / 64);
        }
        one.made.clear();
        one.born = 0;
    }
}

void give(const char* name, const void* value)
{
    if (dx9rend::ShaderParameter* const parameter = dx9rend::effectGetShaderParameterBorrowedTyped(g_state.effect, std::string(name)))
        parameter->setValue(value, 0);
}
void give4(const char* name, float x, float y, float z, float w)
{
    const float value[4] = { x, y, z, w };
    give(name, value);
}

void giveView(dx9rend::IRenderView* view)
{
    const Mat4& camera = *view->getViewMatrixPtr();
    const Mat4& projection = *view->getProjectionMatrixPtr();
    D3DSURFACE_DESC target;
    float height = 1080.0f;
    if (IDirect3DSurface9* const surface = dx9rend::stateManagerGetRenderTarget(0))
        if (SUCCEEDED(surface->GetDesc(&target)))
            height = static_cast<float>(target.Height);
    give("CardView", view->getViewProjectionMatrixPtr());
    give4("CardEye", camera.m[12], camera.m[13], camera.m[14], 2.0f / (projection.m[5] * height));
    give4("CardRight", camera.m[0], camera.m[1], camera.m[2], 0.0f);
    give4("CardUp", camera.m[4], camera.m[5], camera.m[6], 0.0f);
    give("fogColor", dx9rend::raShaderConstantsAt(0xBC));
    give("fogRange", dx9rend::raShaderConstantsAt(0xA8));
    const Vec3& sun = g_LightManager->getEffectSunColor();
    const Vec3& shade = g_LightManager->getEffectShadowColor();
    const Vec3 from = g_LightManager->getSunDirection();
    give4("CardSun", sun.x, sun.y, sun.z, 0.0f);
    give4("CardShade", shade.x, shade.y, shade.z, 0.0f);
    give4("CardSunWay", from.x, from.y, from.z, 0.0f);
    HemiMap* const map = g_HemiMapManager->getBaseHemiMap();
    const HemiMapInfo none = { 0.0f, 0.0f, 1.0f, 0.0f };
    const HemiMapInfo& info = map ? g_HemiMapManager->getHemiMapInfo(map) : none;
    give4("CardHemi", info.positionX, info.positionZ, info.range, map ? map->falloff : 0.0f);
    static_cast<ID3DXEffect*>(dx9rend::effectD3dxHandle(g_state.effect))->SetTexture("CardShadeTexture", map && map->texture ? map->texture->baseTexture : 0);
}

void giveKind(const Kind& kind)
{
    D3DXVECTOR4 look[kColours], sizes[kSteps / 4];
    for (int i = 0; i < kColours; ++i)
        look[i] = D3DXVECTOR4(kind.colours[i][0], kind.colours[i][1], kind.colours[i][2], kind.covers[i]);
    std::memcpy(sizes, kind.sizes, sizeof(sizes));
    ID3DXEffect* const raw = static_cast<ID3DXEffect*>(dx9rend::effectD3dxHandle(g_state.effect));
    raw->SetVectorArray("CardLook", look, kColours);
    raw->SetVectorArray("CardSizes", sizes, kSteps / 4);
    give("CardPicture", kind.picture);
    give4("CardSheet", static_cast<float>(std::max(kind.columns, 1)), static_cast<float>(std::max(kind.pictures, 1)), kind.speed, kind.lit);
    give4("CardShape", kind.stretch, kind.rest, kind.pivot[0], kind.pivot[1]);
    raw->SetTexture("CardTexture", kind.texture ? kind.texture->baseTexture : 0);
}

void drawRing(const Effect& one)
{
    const unsigned int from = one.oldest & (one.room - 1), whole = std::min(one.many, one.room - from);
    const unsigned int parts[2][2] = { { from, whole }, { 0, one.many - whole } };
    for (int i = 0; i < 2; ++i)
    {
        if (!parts[i][1])
            continue;
        dx9rend::stateManagerSetStreamSource(1, g_state.particles, (one.first + parts[i][0]) * sizeof(Particle), sizeof(Particle));
        device()->SetStreamSourceFreq(0, D3DSTREAMSOURCE_INDEXEDDATA | parts[i][1]);
        device()->SetStreamSourceFreq(1, D3DSTREAMSOURCE_INSTANCEDATA | 1u);
        dx9rend::rendererDrawIndexedPrimitive(2, D3DPT_TRIANGLELIST, 0, 0, 4, 0);
    }
}

} // anonymous namespace

bool& wanted() { return g_wanted; }

bool ready()
{
    if (!g_state.asked)
    {
        g_state.asked = true;
        g_state.able = bf2gfx11::cardPrograms(device());
    }
    return g_wanted && g_state.able && !g_state.failed;
}

void prepare()
{
    if (ready()) readyDraw();
}

bool knows(unsigned int id)
{
    const std::map<unsigned int, Effect>::const_iterator known = g_state.effects.find(id);
    return known != g_state.effects.end() && known->second.known;
}

void begin(unsigned int id, const Kind& kind)
{
    Effect& one = g_state.effects[id];
    one.kind = kind;
    one.known = true;
}

void take(unsigned int id, const Vec3& source, const Vec3& wind, const Made* made, unsigned int count, float share)
{
    if (!make())
        return;
    Effect& one = g_state.effects[id];
    one.source = source;
    one.wind = wind;
    count = std::min(count, kMostMade - static_cast<unsigned int>(std::min<size_t>(one.made.size(), kMostMade)));
    one.made.insert(one.made.end(), made, made + count);
    const float times = std::max(one.kind.times * share, 1.0f) - (one.kind.kept ? 1.0f : 0.0f);
    one.born += static_cast<unsigned int>(static_cast<float>(count) * times + 0.5f);
}

bool strikesWalls()
{
    if (!g_state.able || g_state.failed)
        return false;
    for (std::map<unsigned int, Effect>::const_iterator i = g_state.effects.begin(); i != g_state.effects.end(); ++i)
        if (i->second.kind.bounces) return true;
    return false;
}

void forget()
{
    for (std::map<unsigned int, Effect>::iterator i = g_state.effects.begin(); i != g_state.effects.end(); ++i) i->second.known = false;
}

void forgetAll()
{
    g_state.effects.clear();
    g_state.taken = 0;
    g_state.since = 0.0f;
}

void pass(float seconds)
{
    if (seconds > 0.0f)
        g_state.since += seconds;
    g_state.moved = false;
}

unsigned int alive()
{
    unsigned int many = 0;
    for (std::map<unsigned int, Effect>::const_iterator i = g_state.effects.begin(); i != g_state.effects.end(); ++i) many += i->second.many;
    return many;
}

bool solids()
{
    for (std::map<unsigned int, Effect>::const_iterator i = g_state.effects.begin(); i != g_state.effects.end(); ++i)
        if (i->second.kind.solid && (i->second.many || i->second.born))
            return true;
    return false;
}

void draw(Part part)
{
    if (!g_state.particles || g_state.effects.empty())
        return;
    dx9rend::IRenderView* const view = dx9rend::rendererGetRenderView();
    if (!g_state.moved && part == Solid)
    {
        g_state.moved = true;
        const float seconds = std::min(g_state.since, 0.1f);
        g_state.now += g_state.since;
        g_state.since = 0.0f;
        bool bounces = false;
        for (std::map<unsigned int, Effect>::const_iterator i = g_state.effects.begin(); i != g_state.effects.end(); ++i)
            bounces = bounces || (i->second.kind.bounces && (i->second.many || i->second.born));
        dx9rend::scenedepth::Frame frame;
        const bool seen = bounces && dx9rend::scenedepth::readNow(frame);
        move(seen ? &frame : 0, view, seconds);
    }
    bool any = false;
    for (std::map<unsigned int, Effect>::const_iterator i = g_state.effects.begin(); i != g_state.effects.end(); ++i)
        any = any || (i->second.many && i->second.kind.solid == (part == Solid));
    if (!any || !readyDraw())
        return;
    dx9rend::stateManagerPush();
    giveView(view);
    dx9rend::effectSetTechniqueByName(g_state.effect, std::string(part == Solid ? "CardSolid" : "CardBright"));
    dx9rend::vertexDeclarationBind(g_state.declaration);
    dx9rend::stateManagerSetStreamSource(0, g_state.corners, 0, 12);
    dx9rend::stateManagerSetIndices(g_state.indices);
    dx9rend::effectBegin(g_state.effect);
    ID3DXEffect* const raw = static_cast<ID3DXEffect*>(dx9rend::effectD3dxHandle(g_state.effect));
    bool begun = false;
    for (std::map<unsigned int, Effect>::const_iterator i = g_state.effects.begin(); i != g_state.effects.end(); ++i)
    {
        const Effect& one = i->second;
        if (!one.many || one.kind.solid != (part == Solid))
            continue;
        giveKind(one.kind);
        if (begun) raw->CommitChanges();
        else dx9rend::effectBeginPass(g_state.effect, 0);
        begun = true;
        drawRing(one);
    }
    dx9rend::effectEnd(g_state.effect);
    raw->SetTexture("CardTexture", 0);                      // the effect keeps no reference
    raw->SetTexture("CardShadeTexture", 0);
    device()->SetStreamSourceFreq(0, 1u);
    device()->SetStreamSourceFreq(1, 1u);
    dx9rend::stateManagerSetStreamSource(1, 0, 0, 0);
    dx9rend::stateManagerPop();
}

void releaseDeviceObjects()
{
    forgetAll();
    g_state.program.reset();
    dropObject(g_state.particles);
    dropObject(g_state.corners);
    dropObject(g_state.indices);
    if (g_state.declaration)
        dx9rend::vertexDeclarationRelease(g_state.declaration);
    g_state.declaration = 0;
    if (g_state.effect)
        dx9rend::effectRelease(g_state.effect);
    g_state.effect = 0;
    g_state.asked = g_state.failed = false;
}

} // namespace cardparticles
} // namespace geom
} // namespace hfe
} // namespace dice

#endif // BF2_IMAGE_RENDDX9
