// [CHOSEN, not recovered] See LevelTree.h and docs/lamps.md.

#ifdef BF2_IMAGE_RENDDX9

#include "../../../RendDX9Abi/PluginAbi.h"
#include "LevelTree.h"
#include "FaceTree.h"
#include "CardText.h"

#include "../ParticleSystem/GroundColour.h"
#include "../../Core/EventManager.h"
#include "../../Platform/Gfx11/CardPrograms.h"
#include "../../RendDX9/RendDX9Base.h"
#include "../../RendMisc/LampViews.h"
#include "../../../RendDX9Abi/D3dx9Sdk.h"
#include "../../../RendDX9Abi/EngineFile.h"
#include "../../../RendDX9Abi/Frontier.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <future>
#include <memory>
#include <vector>

#undef min
#undef max

namespace dice {
namespace hfe {
namespace geom {
namespace lamps {
namespace leveltree {

namespace {

const float    kMetres = 220.0f, kMoves = 60.0f;            // how far about the camera it goes, and how far the camera goes until it is made anew
const unsigned kMostFaces = 1u << 20;                       // 48 MB of the graphics card, and 32 for the nodes; a dense town has a quarter of it
const unsigned kPart = 1u << 20;                            // bytes to the card with each picture
const unsigned kNoWall = 1u << 24, kWater = 1u << 25;       // of TreeFace::colour: ground or water; water

struct Kept                                                 // on the card
{
    IDirect3DVertexBuffer9* nodes = 0;
    IDirect3DVertexBuffer9* faces = 0;
    unsigned nodeRoom = 0, faceRoom = 0, nodeCount = 0, faceCount = 0;
    float    about[4] = {};
};

struct State
{
    bool     failed = false;
    std::unique_ptr<bf2gfx11::CardProgram> walls;
    unsigned asked = 0;                     // the faces that the tree in the making has, by the number that the game gave them
    float    middle[3] = {};
    bool     wants = false;
    std::future<void> work;
    FaceTree tree;
    float    about[4] = {};
    bool     built = false;                 // it is on its way to the card
    unsigned sent = 0;                      // bytes of it
    Kept     kept[2];
    int      now = 0;                       // which of the two the programs use
    unsigned number = 0;
    double   buildMs = 0.0;
};
State s;

IDirect3DDevice9* device() { return static_cast<IDirect3DDevice9*>(dx9rend::renderDevice()); }

void release(IDirect3DVertexBuffer9*& what)
{
    if (what) what->Release();
    what = 0;
}

bool room(IDirect3DVertexBuffer9*& buffer, unsigned& has, unsigned bytes)
{
    if (buffer && has >= bytes)
        return true;
    release(buffer);
    has = bytes + bytes / 4 + 4096;
    buffer = bf2gfx11::makeStorage(device(), has);
    if (!buffer) has = 0;
    return buffer != 0;
}

unsigned packed(float r, float g, float b)
{
    const float c[3] = { r, g, b };
    unsigned all = 0;
    for (int k = 0; k < 3; ++k) all |= static_cast<unsigned>(std::min(std::max(c[k], 0.0f), 1.0f) * 255.0f + 0.5f) << (8 * k);
    return all;
}

// On a thread of its own. The game keeps what it has given until it is asked for something else, and that is not before this is done.
void build(const float* corners, const unsigned char* kinds, int count, std::vector<unsigned> colours, std::vector<unsigned> ground)
{
    const std::chrono::steady_clock::time_point begins = std::chrono::steady_clock::now();
    std::vector<unsigned> each(static_cast<std::size_t>(count));
    std::size_t at = 0;
    for (int i = 0; i < count; ++i)
        each[i] = kinds[i] == LevelFacesAsk::Ground ? (at < ground.size() ? ground[at++] : 0x406070u) | kNoWall : colours[kinds[i] & 63] | (kinds[i] == LevelFacesAsk::Water ? kNoWall | kWater : 0u);
    buildFaceTree(corners, each.empty() ? 0 : &each[0], count, s.tree);
    s.buildMs = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - begins).count();
}

void ask(const Vec3& eye)
{
    const float x = eye.x - s.middle[0], y = eye.y - s.middle[1], z = eye.z - s.middle[2];
    if (!s.wants || x * x + z * z > kMoves * kMoves || std::fabs(y) > kMoves)
    {
        s.middle[0] = eye.x; s.middle[1] = eye.y; s.middle[2] = eye.z;
        s.wants = true;
    }
    static LevelFacesAsk question;          // it is large
    question.size = sizeof(LevelFacesAsk);
    std::memcpy(question.middle, s.middle, sizeof(question.middle));
    question.metres = kMetres;
    question.number = 0;
    eventManager->postEvent(static_cast<EventCategory>(11), kLevelFacesEvent, &question, 0.0f);
    if (!question.number || question.number == s.asked || question.faces <= 0 || !question.corners || !question.kinds)
        return;
    s.asked = question.number;
    std::memcpy(s.about, question.about, sizeof(s.about));
    std::vector<unsigned> colours(64), ground;
    for (int i = 0; i < 64; ++i) colours[i] = packed(question.colours[i][0], question.colours[i][1], question.colours[i][2]);
    const int count = std::min(question.faces, static_cast<int>(kMostFaces));
    for (int i = 0; i < count; ++i)
        if (question.kinds[i] == LevelFacesAsk::Ground)
        {
            const float* const c = question.corners + 9 * static_cast<std::size_t>(i);
            float colour[3] = { 0.42f, 0.38f, 0.28f };
            groundcolour::at((c[0] + c[3] + c[6]) / 3.0f, (c[2] + c[5] + c[8]) / 3.0f, colour);
            ground.push_back(packed(colour[0], colour[1], colour[2]));
        }
    s.work = std::async(std::launch::async, build, question.corners, question.kinds, count, colours, ground);
}

// A part of the tree with each picture, and then the programs take it.
void send()
{
    Kept& to = s.kept[1 - s.now];
    const unsigned nodeBytes = static_cast<unsigned>(s.tree.nodes.size() * sizeof(TreeNode)), faceBytes = static_cast<unsigned>(s.tree.faces.size() * sizeof(TreeFace));
    if (!s.sent && (!room(to.nodes, to.nodeRoom, nodeBytes) || !room(to.faces, to.faceRoom, faceBytes)))
    {
        s.failed = true;
        ::renddx9abi::logf("Lamps: no room on the graphics card for what stands about the player (%u faces); light goes through walls", static_cast<unsigned>(s.tree.faces.size()));
        return;
    }
    const unsigned all = nodeBytes + faceBytes;
    unsigned left = kPart;
    while (left && s.sent < all)
    {
        const bool     nodes = s.sent < nodeBytes;
        const unsigned from = nodes ? s.sent : s.sent - nodeBytes, bytes = std::min(left, nodes ? nodeBytes - from : faceBytes - from);
        const char* const data = nodes ? reinterpret_cast<const char*>(&s.tree.nodes[0]) : reinterpret_cast<const char*>(&s.tree.faces[0]);
        bf2gfx11::writeStorage(device(), nodes ? to.nodes : to.faces, from, data + from, bytes);
        s.sent += bytes;
        left -= bytes;
    }
    if (s.sent < all)
        return;
    to.nodeCount = static_cast<unsigned>(s.tree.nodes.size());
    to.faceCount = static_cast<unsigned>(s.tree.faces.size());
    std::memcpy(to.about, s.about, sizeof(to.about));
    s.now = 1 - s.now;
    ++s.number;
    s.built = false;
    s.sent = 0;
    s.tree = FaceTree();
}

} // namespace

void frame(const Vec3& eye, bool wanted)
{
    if (s.failed || !eventManager)
        return;
    if (s.work.valid())
    {
        if (s.work.wait_for(std::chrono::seconds(0)) != std::future_status::ready)
            return;
        s.work.get();
        s.built = !s.tree.nodes.empty();
        s.sent = 0;
    }
    if (s.built)
        send();
    else if (wanted)
        ask(eye);
}

unsigned number() { return s.number; }

bool covers(const Vec3& place)
{
    const float* const a = s.kept[s.now].about;
    return s.number && std::fabs(place.x - a[0]) < a[3] && std::fabs(place.y - a[1]) < a[3] && std::fabs(place.z - a[2]) < a[3];
}

bool lookAround(const Vec3& place, float reach, float clear, bool low, IDirect3DVertexBuffer9* walls, unsigned slot)
{
    if (s.failed || !s.number)
        return false;
    if (!s.walls)
    {
        std::string error;
        const std::string text = cardText("openbf2_lampwalls.hlsl");
        if (!text.empty())
            s.walls = bf2gfx11::makeProgram(device(), text, error);
        if (!s.walls)
        {
            s.failed = true;
            ::renddx9abi::logf("Lamps: openbf2_lampwalls.hlsl is missing or does not compile, light goes through walls: %s", error.c_str());
            return false;
        }
    }
    const Kept& kept = s.kept[s.now];
    struct { float place[4]; float reach, clear; unsigned slot, nodes, low, none[3]; } run = { { place.x, place.y, place.z, 0.0f }, reach, clear, slot, kept.nodeCount, low ? 1u : 0u, { 0u, 0u, 0u } };
    IDirect3DVertexBuffer9* const buffers[3] = { walls, kept.nodes, kept.faces };
    IDirect3DBaseTexture9* const  none[4] = { 0, 0, 0, 0 };
    return bf2gfx11::runProgram(device(), *s.walls, buffers, 3u, none, &run, sizeof(run), 8, 16);
}

IDirect3DVertexBuffer9* nodes() { return s.number ? s.kept[s.now].nodes : 0; }
IDirect3DVertexBuffer9* faces() { return s.number ? s.kept[s.now].faces : 0; }
unsigned nodeCount() { return s.number ? s.kept[s.now].nodeCount : 0u; }

std::string state()
{
    char text[200];
    const Kept& kept = s.kept[s.now];
    std::snprintf(text, sizeof(text), "%s: %u faces, %u nodes about %.0f/%.0f/%.0f, tree %u, built in %.0f ms", s.failed ? "no walls" : "walls", kept.faceCount, kept.nodeCount, kept.about[0], kept.about[1],
                  kept.about[2], s.number, s.buildMs);
    return text;
}

void forgetLevel()
{
    if (s.work.valid()) s.work.get();
    s.tree = FaceTree();
    s.built = s.wants = false;
    s.sent = s.asked = s.number = 0;
}

void releaseDeviceObjects()
{
    forgetLevel();
    for (Kept& one : s.kept)
    {
        release(one.nodes);
        release(one.faces);
        one = Kept();
    }
    s.walls.reset();
    s.failed = false;
}

} // namespace leveltree
} // namespace lamps
} // namespace geom
} // namespace hfe
} // namespace dice

#endif // BF2_IMAGE_RENDDX9
