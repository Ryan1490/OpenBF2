// [CHOSEN, not recovered] See Movers.h.

#ifdef BF2_IMAGE_RENDDX9

#include "../../../RendDX9Abi/PluginAbi.h"
#include "Movers.h"
#include "CardText.h"
#include "FaceTree.h"

#include "../../Core/EventManager.h"
#include "../../Platform/Gfx11/CardPrograms.h"
#include "../../RendDX9/RendDX9Base.h"
#include "../../RendMisc/LampViews.h"
#include "../../../RendDX9Abi/D3dx9Sdk.h"
#include "../../../RendDX9Abi/Frontier.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <memory>
#include <unordered_map>
#include <vector>

#undef min
#undef max

namespace dice {
namespace hfe {
namespace geom {
namespace lamps {
namespace movers {

namespace {

const float    kNear = 70.0f;                               // metres from the eye: beyond that nobody sees whose shadow it is
const unsigned kNodes = 1u << 16, kFaces = 1u << 17;        // of all shapes on the card: 2 and 6 MB
const unsigned kThings = 2048;                              // of one picture of the game
const int      kNewShapes = 3;                              // trees made for one picture

struct Thing { float a[4], b[4], c[4]; unsigned what[4]; };             // openbf2_lampmovers.hlsl
struct Tree { unsigned begins = 0, ends = 0; };                         // of the nodes; both 0: it has no faces

struct State
{
    bool     failed = false;
    std::unique_ptr<bf2gfx11::CardProgram> program;
    IDirect3DVertexBuffer9* nodes = 0;
    IDirect3DVertexBuffer9* faces = 0;
    IDirect3DVertexBuffer9* things = 0;
    unsigned nodeCount = 0, faceCount = 0;
    std::unordered_map<const void*, Tree> trees;
    unsigned pictures = 0, seen = 0;                        // for state()
};
State s;

IDirect3DDevice9* device() { return static_cast<IDirect3DDevice9*>(dx9rend::renderDevice()); }

void release(IDirect3DVertexBuffer9*& what)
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
    const std::string text = cardText("openbf2_lampmovers.hlsl");
    if (!text.empty())
        s.program = bf2gfx11::makeProgram(device(), text, error);
    s.nodes = bf2gfx11::makeStorage(device(), kNodes * sizeof(TreeNode));
    s.faces = bf2gfx11::makeStorage(device(), kFaces * sizeof(TreeFace));
    s.things = bf2gfx11::makeStorage(device(), kThings * sizeof(Thing));
    if (s.program && s.nodes && s.faces && s.things)
        return true;
    s.failed = true;
    ::renddx9abi::logf("Lamps: openbf2_lampmovers.hlsl is missing or does not compile, or there is no room: soldiers and vehicles throw no shadow before a lamp: %s", error.c_str());
    return false;
}

// 0: not in this picture.
const Tree* treeOf(const void* shape, int& news)
{
    const std::unordered_map<const void*, Tree>::const_iterator known = s.trees.find(shape);
    if (known != s.trees.end())
        return &known->second;
    if (news >= kNewShapes)
        return 0;
    ++news;
    static MoverShapeAsk question;
    question = MoverShapeAsk();
    question.shape = shape;
    eventManager->postEvent(static_cast<EventCategory>(11), kMoverShapeEvent, &question, 0.0f);
    FaceTree tree;
    if (question.faces > 0 && question.corners)
    {
        const std::vector<unsigned> colours(static_cast<std::size_t>(question.faces), 0u);
        buildFaceTree(question.corners, &colours[0], question.faces, tree);
    }
    const unsigned nodes = static_cast<unsigned>(tree.nodes.size()), faces = static_cast<unsigned>(tree.faces.size());
    if (s.nodeCount + nodes > kNodes || s.faceCount + faces > kFaces)
    {
        s.trees.clear();                                    // from the beginning: this happens after dozens of kinds of vehicles
        s.nodeCount = s.faceCount = 0;
        if (nodes > kNodes || faces > kFaces)
            return &(s.trees[shape] = Tree());
    }
    Tree& mine = s.trees[shape];
    mine = Tree();
    if (!nodes || !faces)
        return &mine;
    for (TreeNode& node : tree.nodes)
    {
        node.next += s.nodeCount;
        if (node.faces) node.faces += s.faceCount << 4;
    }
    bf2gfx11::writeStorage(device(), s.nodes, s.nodeCount * static_cast<unsigned>(sizeof(TreeNode)), &tree.nodes[0], nodes * static_cast<unsigned>(sizeof(TreeNode)));
    bf2gfx11::writeStorage(device(), s.faces, s.faceCount * static_cast<unsigned>(sizeof(TreeFace)), &tree.faces[0], faces * static_cast<unsigned>(sizeof(TreeFace)));
    mine.begins = s.nodeCount;
    mine.ends = s.nodeCount + nodes;
    s.nodeCount += nodes;
    s.faceCount += faces;
    return &mine;
}

bool near_(const float* middle, float radius, const Light& light)
{
    const float x = middle[0] - light.place.x, y = middle[1] - light.place.y, z = middle[2] - light.place.z, most = light.reach + radius;
    return x * x + y * y + z * z < most * most;
}

void add(const Mover& mover, const LampMoversAsk& all, const Light& light, std::vector<Thing>& things, int& news)
{
    for (int i = 0; i < mover.capsules && things.size() < kThings; ++i)
    {
        const MoverCapsule& one = all.capsules[mover.first + i];
        const Thing thing = { { one.from[0], one.from[1], one.from[2], one.radius }, { one.to[0], one.to[1], one.to[2], 0.0f },
                              { mover.middle[0], mover.middle[1], mover.middle[2], mover.radius }, { 0u, i ? 1u : static_cast<unsigned>(mover.capsules), 0u, 0u } };
        things.push_back(thing);
    }
    for (int i = 0; i < mover.parts && things.size() < kThings; ++i)
    {
        const MoverPart& one = all.parts[mover.first + i];
        const Tree* const tree = near_(one.middle, one.radius, light) ? treeOf(one.shape, news) : 0;
        if (!tree || tree->ends <= tree->begins)
            continue;
        Thing thing = Thing();
        std::memcpy(thing.a, one.into, sizeof(thing.a));
        std::memcpy(thing.b, one.into + 4, sizeof(thing.b));
        std::memcpy(thing.c, one.into + 8, sizeof(thing.c));
        thing.what[0] = 1u;
        thing.what[1] = tree->begins;
        thing.what[2] = tree->ends;
        things.push_back(thing);
    }
}

} // namespace

void frame(const Vec3& eye, std::vector<Light>& lights, IDirect3DVertexBuffer9* walls, unsigned first)
{
    s.pictures = 0;
    if (lights.empty() || !walls || !eventManager || s.failed)
        return;
    // Those near the eye, and a ball about what they light.
    static std::vector<Light*> wanted;
    wanted.clear();
    float reach = 0.0f;
    for (Light& light : lights)
    {
        const float x = light.place.x - eye.x, y = light.place.y - eye.y, z = light.place.z - eye.z, away = std::sqrt(x * x + y * y + z * z);
        if (away > kNear + light.reach || !(light.reach > 0.5f))
            continue;
        wanted.push_back(&light);
        reach = std::max(reach, away + light.reach);
    }
    if (wanted.empty())
        return;
    static LampMoversAsk all;
    all = LampMoversAsk();
    all.middle[0] = eye.x; all.middle[1] = eye.y; all.middle[2] = eye.z;
    all.metres = std::min(reach, 2.0f * kNear);
    eventManager->postEvent(static_cast<EventCategory>(11), kLampMoversEvent, &all, 0.0f);
    s.seen = static_cast<unsigned>(std::max(all.count, 0));
    if (all.count <= 0 || !all.movers || !ready())
        return;
    static std::vector<Thing> things;
    things.clear();
    struct Run { float place[4]; float reach, clear; unsigned first, from, count, none[3]; } runs[kPictures];
    int news = 0;
    for (Light* const light : wanted)
    {
        if (s.pictures >= kPictures)
            break;
        const std::size_t from = things.size();
        for (int i = 0; i < all.count; ++i)
            if (all.movers[i].whole != light->carrier && near_(all.movers[i].middle, all.movers[i].radius, *light))
                add(all.movers[i], all, *light, things, news);
        if (things.size() == from)
            continue;
        const Run run = { { light->place.x, light->place.y, light->place.z, 0.0f }, light->reach, light->clear, first + s.pictures * kSide * kSide / 2u, static_cast<unsigned>(from),
                          static_cast<unsigned>(things.size() - from), { 0u, 0u, 0u } };
        runs[s.pictures] = run;
        light->picture = static_cast<int>(s.pictures++);
    }
    if (!s.pictures)
        return;
    bf2gfx11::writeStorage(device(), s.things, 0, &things[0], static_cast<unsigned>(things.size() * sizeof(Thing)));
    IDirect3DVertexBuffer9* const buffers[4] = { walls, s.nodes, s.faces, s.things };
    IDirect3DBaseTexture9* const  none[4] = { 0, 0, 0, 0 };
    for (unsigned i = 0; i < s.pictures; ++i)
        bf2gfx11::runProgram(device(), *s.program, buffers, 4u, none, &runs[i], sizeof(runs[i]), kSide / 16, kSide / 8);
}

std::string state()
{
    char text[160];
    std::snprintf(text, sizeof(text), "%u movers, %u pictures of them, %u shapes, %u faces", s.seen, s.pictures, static_cast<unsigned>(s.trees.size()), s.faceCount);
    return s.failed ? "no shadows of what moves" : text;
}

void forgetLevel()
{
    s.trees.clear();
    s.nodeCount = s.faceCount = s.pictures = s.seen = 0;
}

void releaseDeviceObjects()
{
    forgetLevel();
    release(s.nodes);
    release(s.faces);
    release(s.things);
    s.program.reset();
    s.failed = false;
}

} // namespace movers
} // namespace lamps
} // namespace geom
} // namespace hfe
} // namespace dice

#endif // BF2_IMAGE_RENDDX9
