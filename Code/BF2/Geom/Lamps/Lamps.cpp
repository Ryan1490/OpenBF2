// [CHOSEN, not recovered] See Lamps.h and docs/lamps.md.

#ifdef BF2_IMAGE_RENDDX9

#include "../../../RendDX9Abi/PluginAbi.h"
#include "Lamps.h"
#include "LevelTree.h"
#include "Movers.h"
#include "Probes.h"
#include "CardText.h"

#include "../ParticleSystem/CardParticles.h"
#include "../XpLightManager.h"
#include "../../Core/EventManager.h"
#include "../../Game/Objects/Visual/LightSource.h"
#include "../../Game/Objects/Visual/LightSourceTemplate.h"
#include "../../Platform/Gfx11/CardPrograms.h"
#include "../../RendDX9/EngineShaderCompiler.h"
#include "../../RendDX9/RendDX9Base.h"
#include "../../RendDX9/TracerLights.h"
#include "../../RendMisc/IRenderView.h"
#include "../../RendMisc/LampViews.h"
#include "../../../RendDX9Abi/D3dx9Sdk.h"
#include "../../../RendDX9Abi/EngineFile.h"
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
namespace dx9rend {
extern void* g_rendererBase;            // BF2Render.cpp
}
namespace geom {
extern LightManager* g_LightManager;
namespace lamps {

namespace {

// All of these as openbf2_lamps.hlsl has them.
const unsigned int kMost = 255;                                     // lamps of one picture
const unsigned int kHead = 8, kEach = 4;                            // vectors before the lamps, and of each
const int          kAcross = 32, kHigh = 16, kLevels = 3;           // cells of the grid about the camera
const float        kCell[kLevels] = { 4.0f, 16.0f, 64.0f };         // metres
const unsigned int kCells = kAcross * kHigh * kAcross * kLevels;
const unsigned int kNames = 1u << 16;                               // numbers of lamps behind the cells
const unsigned int kSlots = 64;                                     // pictures of the walls about lamps
const unsigned int kSide = 128;                                     // texels across one of them
const unsigned int kNewSlots = 8;                                   // made for one picture at most
const float        kTracer = 1.1f;                                  // how much of its own colour
const float        kLine = 8.0f;                                    // metres of a tracer that shine on what it flies past

enum { OnMapped = 1, OnMovers = 2, Steady = 4, Line = 8 };          // whom a lamp lights; openbf2_lamps.fxh. Steady: its light comes back from walls. Line: it is one, from `place` along `way`

struct Lamp
{
    Vec3        place;
    float       reach;
    Vec3        colour;
    float       size;               // metres: how large what shines is; 0: it fades as the lamps of the original do
    Vec3        way;                // of a cone; of a line as far as it goes
    float       inner, outer;       // the cosines of its half angles; outer below -1: all around
    unsigned    who;
    float       clear;              // so close to it no wall counts: a lamp hangs in its own housing
    float       counts;             // how much it matters
    const void* owner;              // for its picture of the walls
    const void* carrier;            // the soldier, vehicle or wreck that it hangs on: it throws no shadow of that
    bool        moves;              // that picture lasts as long as it does
};

struct Flash
{
    Vec3  place, colour;
    float range, age;
    const void* carrier;
};

struct Slot
{
    const void* owner = 0;
    Vec3        place = {};
    float       reach = 0.0f;
    unsigned    used = 0, made = 0;         // pictures of the game; the walls that it was made with
};

struct State
{
    bool     able = false, failed = false, many = false, bounce = false;
    bool     there = false;                 // the shaders of the engine: a level of the night has those of the original, which know nothing of the list
    unsigned hash = 0;
    IDirect3DVertexBuffer9* data = 0;
    IDirect3DVertexBuffer9* cells = 0;
    IDirect3DVertexBuffer9* walls = 0;
    std::unique_ptr<bf2gfx11::CardProgram> program;
    std::unordered_map<const void*, Flash> flashes;
    std::vector<Slot> slots;
    unsigned picture = 0, gathered = 0;     // of the game; the one that `now` is of
    float    since = 0.0f;                  // seconds from that one to this
    std::vector<Lamp> now;
    bool     empty = true;                  // the card knows that there are none
    unsigned shown = 0, names = 0, made = 0;
    float    told = 0.0f, clock = 0.0f;
};
State    s;
Settings s_settings;

// The surfaces are told what they are compiled for before the renderer says that it is there.
IDirect3DDevice9* device()
{
    if (void* const known = dx9rend::renderDevice())
        return static_cast<IDirect3DDevice9*>(known);
    return dx9rend::g_rendererBase ? static_cast<dx9rend::RendDX9Base*>(dx9rend::g_rendererBase)->device : 0;
}

template <class T> void drop(T*& what)
{
    if (what) what->Release();
    what = 0;
}

// What the mod has. A level can say it anew.
bool modWants()
{
    static LampsAsk s_ask;                  // it may be answered after this is over
    s_ask = LampsAsk();
    if (eventManager)
        eventManager->postEvent(static_cast<EventCategory>(11), kLampsEvent, &s_ask, 0.0f);
    if (s_ask.answered)
    {
        s.many = s_ask.many;
        s.bounce = s_ask.bounce;
    }
    return s.many || s.bounce;
}

bool ready()
{
    if (s.failed || !s.able)
        return false;
    if (s.data)
        return true;
    s.data = bf2gfx11::makeStorage(device(), (kHead + (kMost + 1) * kEach) * 16);
    s.cells = bf2gfx11::makeStorage(device(), (kCells + kNames) * 4);
    s.walls = bf2gfx11::makeStorage(device(), kSlots * kSide * kSide * 2 + movers::kPictures * movers::kSide * movers::kSide * 2);
    s.failed = !s.data || !s.cells || !s.walls;
    if (s.failed)
        ::renddx9abi::logf("Lamps: no room for their lists on the graphics card; the lamps of the original game are drawn");
    s.slots.assign(kSlots, Slot());
    s.empty = false;
    return !s.failed;
}

float brightness(const Vec3& c) { return std::max(c.x, std::max(c.y, c.z)); }

const void* wholeOf(const world::IObject* object)
{
    while (object && object->getParent()) object = object->getParent();
    return object;
}

// The middle of what a lamp lights, and how far from there.
Vec3 middleOf(const Lamp& lamp)
{
    const float half = lamp.who & Line ? 0.5f : 0.0f;
    return Vec3{ lamp.place.x + half * lamp.way.x, lamp.place.y + half * lamp.way.y, lamp.place.z + half * lamp.way.z };
}
float reachOf(const Lamp& lamp)
{
    return lamp.who & Line ? lamp.reach + 0.5f * std::sqrt(lamp.way.x * lamp.way.x + lamp.way.y * lamp.way.y + lamp.way.z * lamp.way.z) : lamp.reach;
}

// The picture has no exposure of its own: what burns for a moment is as bright beside the light of the day as an eye that is used to that sees it. 1 on a clear night, 0.3 at noon.
float besideTheDay()
{
    const float day = brightness(g_LightManager->getSunColor()) + brightness(g_LightManager->getSkyColor());
    return std::min(1.75f / (1.0f + 2.5f * std::max(day, 0.0f)), 1.0f);
}

// A flash of the original lasts two pictures. This one goes out in the time that a fire ball or a muzzle needs, and turns from white to red on its way.
bool lampOf(const Flash& flash, float shown, Lamp& lamp)
{
    const float size = std::min(flash.range, 20.0f), tau = 0.006f * size + 0.012f;      // seconds: 27 ms for a muzzle of 2.5 m, 0.13 s for a bomb of 20 m and more
    if (flash.age > 6.0f * tau)
        return false;
    const float left = std::exp(-flash.age / tau), old = std::min(flash.age / (6.0f * tau), 1.0f);
    const float full = brightness(flash.colour);
    if (!(full > 0.01f))
        return false;
    const float strength = (flash.range > 5.5f ? 13.0f : 3.4f) * left * s_settings.flash * shown;
    lamp.colour.x = flash.colour.x / full * strength;
    lamp.colour.y = flash.colour.y / full * strength * (1.0f - 0.35f * old);
    lamp.colour.z = flash.colour.z / full * strength * (1.0f - 0.65f * old);
    lamp.size = 0.11f * size + 0.1f;
    lamp.reach = std::max(flash.range + 1.4f * std::min(flash.range, 12.0f), 5.0f) * s_settings.reach;
    lamp.place = flash.place;
    if (flash.range > 5.5f)
        lamp.place.y += 0.12f * size + 0.3f;                // a fire ball stands above the ground that it bursts on, and lights it as far as its middle is high
    lamp.clear = flash.range > 5.5f ? 0.5f : 0.15f;
    lamp.moves = true;
    lamp.carrier = flash.carrier;
    return true;
}

void gather(float seconds, const Vec3& eye, std::vector<Lamp>& lamps)
{
    static std::vector<world::LightSource*> lights;
    lights.clear();
    const float shown = besideTheDay();
    g_LightManager->getLightsByMask(lights, 1u, 0u);        // all that are on
    for (std::unordered_map<const void*, Flash>::iterator i = s.flashes.begin(); i != s.flashes.end(); ++i)
        i->second.age += seconds;
    // The shots of weapons whose flame has no lamp. The next shot from there finds the picture of the walls that this one had.
    static LampShotsAsk question;
    question = LampShotsAsk();
    if (eventManager)
        eventManager->postEvent(static_cast<EventCategory>(11), kLampShotsEvent, &question, 0.0f);
    for (int i = 0; i < question.many; ++i)
    {
        const LampShot& shot = question.shots[i];
        Flash& flash = s.flashes[shot.weapon];
        const Vec3 place = { shot.place[0], shot.place[1], shot.place[2] }, colour = { 1.0f, 0.74f, 0.44f };
        flash.place = place;
        flash.colour = colour;
        flash.range = shot.metres;
        flash.age = 0.0f;
        flash.carrier = shot.carrier;
    }
    // The fires whose effect has none. One never burns the same for long, and the shadows that it throws move with it.
    s.clock = std::fmod(s.clock + seconds, 3600.0f);
    for (int i = 0; i < question.burning; ++i)
    {
        const LampFire& fire = question.fires[i];
        const float t = s.clock, own = static_cast<float>((reinterpret_cast<std::size_t>(fire.owner) >> 5) % 628u) * 0.01f;
        const float high = 0.80f + 0.11f * std::sin(13.1f * t + own) + 0.09f * std::sin(31.7f * t + 1.7f * own) * std::sin(5.3f * t) + 0.05f * std::sin(57.0f * t + 2.9f * own);
        Lamp lamp = Lamp();
        lamp.place.x = fire.place[0] + 0.05f * std::sin(17.3f * t + own);
        lamp.place.y = fire.place[1] + 0.3f + 0.09f * fire.metres * (0.7f + 0.3f * high);
        lamp.place.z = fire.place[2] + 0.05f * std::sin(11.9f * t + 2.0f * own);
        lamp.colour.x = 6.0f * shown * high;
        lamp.colour.y = 3.3f * shown * high * high;         // redder when it is low
        lamp.colour.z = 1.3f * shown * high * high * high;
        lamp.size = 0.09f * fire.metres;
        lamp.reach = 1.7f * fire.metres * s_settings.reach;
        lamp.outer = -2.0f;
        lamp.who = OnMapped | OnMovers | Steady;
        lamp.clear = 1.4f;                                  // it burns in a wreck, whose own walls hold nothing back
        lamp.owner = fire.owner;
        lamp.carrier = fire.carrier;
        lamps.push_back(lamp);
    }
    // Tracers that shine on what they fly past (tracer.light).
    const TracersAsk& tracers = dx9rend::tracerlights::now();
    for (int i = 0; i < tracers.count; ++i)
    {
        const TracerView& view = tracers.views[i];
        if (!(view.lights > 0.0f))
            continue;
        Lamp lamp = Lamp();
        lamp.place = Vec3{ view.head[0], view.head[1], view.head[2] };
        lamp.way = Vec3{ view.tail[0] - view.head[0], view.tail[1] - view.head[1], view.tail[2] - view.head[2] };
        const float along = std::sqrt(lamp.way.x * lamp.way.x + lamp.way.y * lamp.way.y + lamp.way.z * lamp.way.z), share = along > kLine ? kLine / along : 1.0f;
        lamp.way = Vec3{ lamp.way.x * share, lamp.way.y * share, lamp.way.z * share };
        const float shines = kTracer * shown * view.lightBright;
        lamp.colour = Vec3{ shines * view.colour[0], shines * view.colour[1], shines * view.colour[2] };
        lamp.size = std::min(std::max(0.25f * view.lights, 0.4f), 2.0f);
        lamp.reach = view.lights * s_settings.reach;
        lamp.outer = -2.0f;
        lamp.who = OnMapped | OnMovers | Line;
        lamp.clear = 0.15f;
        lamp.owner = view.owner;
        lamp.moves = true;
        lamps.push_back(lamp);
    }
    const float scale = g_LightManager->getDynamicLightRangeScale();
    for (world::LightSource* const light : lights)
    {
        const world::LightSourceTemplate* const made = static_cast<const world::LightSourceTemplate*>(light->getTemplate());
        const int type = made ? made->getLightTypeEnum() : 0;
        if (type == 0)                                      // like the sun
            continue;
        const float range = light->getAttenuationRange2();
        if (!(range > 0.3f))
            continue;
        const bool  dynamic = made->getIsDynamic();
        const Vec3& place = light->getAbsolutePosition();
        if (dynamic && made->getAffectingType() == 1)
        {
            Flash& flash = s.flashes[light];
            flash.place = place;
            flash.colour = light->getColor();
            flash.range = range * scale;
            flash.age = 0.0f;
            flash.carrier = wholeOf(light);
            continue;
        }
        Lamp lamp = Lamp();
        lamp.place = place;
        lamp.colour = light->getColor();
        lamp.reach = dynamic ? range * scale : range;
        lamp.who = (const_cast<world::LightSourceTemplate*>(made)->getSupportsEmitter() ? OnMovers : 0u) | ((dynamic && made->getAffectLightmappedObjects()) || (s_settings.dynamic && !dynamic) ? OnMapped : 0u);
        lamp.outer = -2.0f;
        if (type == 2 || type == 3)
        {
            const float outer = std::min(std::max(light->getConeAngle2(), 1.0f), 179.0f), inner = std::min(light->getConeAngle1(), outer - 0.5f);
            lamp.outer = std::cos(outer * 0.0087266463f);
            lamp.inner = std::cos(inner * 0.0087266463f);
            lamp.way = light->getAbsoluteDirection();
        }
        lamp.clear = 0.6f;
        lamp.owner = light;
        lamp.carrier = wholeOf(light);
        if (!lamp.who)
            continue;
        lamp.who |= Steady;
        lamps.push_back(lamp);
    }
    for (std::unordered_map<const void*, Flash>::iterator i = s.flashes.begin(); i != s.flashes.end();)
    {
        Lamp lamp = Lamp();
        lamp.outer = -2.0f;
        lamp.who = OnMapped | OnMovers;
        lamp.owner = i->first;
        if (!lampOf(i->second, shown, lamp)) { i = s.flashes.erase(i); continue; }
        lamps.push_back(lamp);
        ++i;
    }
    // What counts: how bright it is where one looks from, and whether it can be seen from there at all.
    std::vector<Lamp>::iterator kept = lamps.begin();
    for (const Lamp& lamp : lamps)
    {
        const float x = lamp.place.x - eye.x, y = lamp.place.y - eye.y, z = lamp.place.z - eye.z, away = std::sqrt(x * x + y * y + z * z);
        if (away > 900.0f + lamp.reach || !(brightness(lamp.colour) > 0.004f))
            continue;
        *kept = lamp;
        kept->counts = brightness(lamp.colour) * lamp.reach / (4.0f + std::max(away - lamp.reach, 0.0f));
        ++kept;
    }
    lamps.erase(kept, lamps.end());
    std::sort(lamps.begin(), lamps.end(), [](const Lamp& a, const Lamp& b) { return a.counts > b.counts; });
    if (lamps.size() > kMost)
        lamps.resize(kMost);
}

// The picture of the walls about a lamp: which one, or -1 as long as there is none.
int slotOf(const Lamp& lamp, unsigned& news)
{
    const unsigned walls = leveltree::number();
    const Vec3     middle = middleOf(lamp);
    const float    reach = reachOf(lamp);
    if (!s_settings.walls || !walls || !leveltree::covers(middle))
        return -1;
    int found = -1, oldest = -1;
    for (int i = 0; i < static_cast<int>(kSlots); ++i)
    {
        Slot& slot = s.slots[i];
        if (slot.owner == lamp.owner) { found = i; break; }
        if (slot.used != s.picture && (oldest < 0 || slot.used < s.slots[oldest].used)) oldest = i;
    }
    const int at = found >= 0 ? found : oldest;
    if (at < 0)
        return -1;
    Slot& slot = s.slots[at];
    const float x = slot.place.x - middle.x, y = slot.place.y - middle.y, z = slot.place.z - middle.z;
    const bool  same = found >= 0 && slot.made == walls && x * x + y * y + z * z < 0.04f && std::fabs(slot.reach - reach) < 0.25f * reach;
    if (!same)
    {
        if (news >= kNewSlots)
        {
            if (found >= 0 && slot.made) { slot.used = s.picture; return at; }       // the old one for a moment more
            return -1;
        }
        if (!leveltree::lookAround(middle, reach, lamp.clear, (lamp.who & Line) != 0, s.walls, static_cast<unsigned>(at)))
            return -1;
        ++news;
        slot.owner = lamp.owner;
        slot.place = middle;
        slot.reach = reach;
        slot.made = walls;
    }
    slot.used = s.picture;
    return at;
}

Vec3 eyeNow()
{
    dx9rend::IRenderView* const view = dx9rend::rendererGetRenderView();
    const float* const camera = view ? view->getViewMatrixPtr()->m : 0;
    const Vec3 none = { 0.0f, 0.0f, 0.0f }, eye = { camera ? camera[12] : 0.0f, camera ? camera[13] : 0.0f, camera ? camera[14] : 0.0f };
    return camera ? eye : none;
}

// Those of this picture, once.
const std::vector<Lamp>& all()
{
    if (s.gathered != s.picture)
    {
        s.gathered = s.picture;
        s.now.clear();
        gather(std::min(std::max(s.since, 0.0f), 0.25f), eyeNow(), s.now);
        s.since = 0.0f;
    }
    return s.now;
}

void put(std::vector<float>& to, float x, float y, float z, float w)
{
    to.push_back(x); to.push_back(y); to.push_back(z); to.push_back(w);
}

float asFloat(unsigned bits)
{
    float value;
    std::memcpy(&value, &bits, sizeof(value));
    return value;
}

void share()
{
    IDirect3DVertexBuffer9* const buffers[3] = { s.data, s.cells, s.walls };
    IDirect3DBaseTexture9* const  round[3] = { probes::light(), probes::far_(), 0 };
    bf2gfx11::shareWithDraws(device(), buffers, round);
}

// Which lamps reach which cell of the grid. Each level has its own cells, larger and farther; a place looks into the smallest that it lies in.
void fill(const std::vector<Lamp>& lamps, const float (&corner)[kLevels][3], std::vector<unsigned>& cells)
{
    static std::vector<std::pair<unsigned, unsigned> > pairs;       // cell, lamp
    pairs.clear();
    for (unsigned n = 0; n < lamps.size(); ++n)
    {
        const Vec3  middle = middleOf(lamps[n]);
        const float place[3] = { middle.x, middle.y, middle.z }, reach = reachOf(lamps[n]);
        for (int level = 0; level < kLevels; ++level)
        {
            const float cell = kCell[level];
            const int   size[3] = { kAcross, kHigh, kAcross };
            int from[3], to[3];
            bool none = false;
            for (int k = 0; k < 3; ++k)
            {
                from[k] = std::max(static_cast<int>(std::floor((place[k] - reach - corner[level][k]) / cell)), 0);
                to[k] = std::min(static_cast<int>(std::floor((place[k] + reach - corner[level][k]) / cell)), size[k] - 1);
                none = none || from[k] > to[k];
            }
            if (none) continue;
            const float reach2 = reach * reach;
            for (int y = from[1]; y <= to[1]; ++y)
                for (int z = from[2]; z <= to[2]; ++z)
                    for (int x = from[0]; x <= to[0]; ++x)
                    {
                        const int   at[3] = { x, y, z };
                        float       away = 0.0f;
                        for (int k = 0; k < 3; ++k)
                        {
                            const float low = corner[level][k] + at[k] * cell, d = place[k] < low ? low - place[k] : place[k] > low + cell ? place[k] - low - cell : 0.0f;
                            away += d * d;
                        }
                        if (away < reach2 && pairs.size() < kNames)
                            pairs.push_back(std::make_pair(static_cast<unsigned>(((level * kAcross + z) * kHigh + y) * kAcross + x), n));
                    }
        }
    }
    cells.assign(kCells, 0u);
    for (const std::pair<unsigned, unsigned>& one : pairs) ++cells[one.first];
    unsigned at = 0;
    for (unsigned i = 0; i < kCells; ++i)
    {
        const unsigned many = std::min(cells[i], 255u);
        cells[i] = at << 8;
        at += many;
    }
    cells.resize(kCells + at);
    for (const std::pair<unsigned, unsigned>& one : pairs)
    {
        unsigned& cell = cells[one.first];
        if ((cell & 255u) == 255u) continue;
        cells[kCells + (cell >> 8) + (cell & 255u)] = one.second;
        ++cell;
    }
    s.names = at;
}

void none()
{
    if (s.empty || !s.data)
        return;
    const float head[kHead * 4] = {};
    bf2gfx11::writeStorage(device(), s.data, 0, head, sizeof(head));
    share();
    s.empty = true;
    s.shown = s.names = 0;
}

} // namespace

Settings& settings() { return s_settings; }

unsigned int shadersKnow()
{
    s.able = false;
    s.hash = 0;
    const bool wants = modWants(), can = device() && bf2gfx11::cardPrograms(device());
    static int s_told = -1;
    if (s_told != wants + 2 * can)
    {
        s_told = wants + 2 * can;
        ::renddx9abi::logf("Lamps: the mod %s them, this renderer %s", wants ? "wants" : "does not want", can ? "has them" : "has none");
    }
    if (!wants || !can)
    {
        bf2gfx11::setSharedText("bf2_lamps", std::string());
        return 0;
    }
    const std::string text = cardText("openbf2_lamps.hlsl");
    if (text.empty())
    {
        ::renddx9abi::logf("Lamps: shaders/openbf2_lamps.hlsl is not there");
        return 0;
    }
    unsigned hash = 2166136261u;
    for (const char c : text) hash = (hash ^ static_cast<unsigned char>(c)) * 16777619u;
    bf2gfx11::setSharedText("bf2_lamps", text + "\n");
    s.able = true;
    s.hash = (hash & 0x3FFFFFFFu) | 1u;
    return s.hash;
}

bool shown() { return s.data && !s.empty; }

bool draw() { return s.able && s.many && s.there && !s.failed && s_settings.enabled && g_LightManager != 0; }

int brightest(const Vec3& at, float within, Shine* to, int most)
{
    if (!g_LightManager || most <= 0)
        return 0;
    float counts[16] = {};
    int   found = 0;
    most = std::min(most, 16);
    for (const Lamp& lamp : all())
    {
        const float x = lamp.place.x - at.x, y = lamp.place.y - at.y, z = lamp.place.z - at.z, away = std::sqrt(x * x + y * y + z * z);
        const float count = within >= 0.0f && away > lamp.reach + within ? 0.0f : brightness(lamp.colour) * lamp.reach / (lamp.reach + away);
        if (!(count > 0.02f) || (found == most && count <= counts[found - 1]))
            continue;
        int place = found < most ? found++ : found - 1;
        for (; place > 0 && counts[place - 1] < count; --place)
        {
            counts[place] = counts[place - 1];
            to[place] = to[place - 1];
        }
        counts[place] = count;
        const Shine one = { { lamp.place.x, lamp.place.y, lamp.place.z, 1.0f / lamp.reach }, { lamp.colour.x, lamp.colour.y, lamp.colour.z, 0.0f } };
        to[place] = one;
    }
    return found;
}

void frame(float seconds)
{
    ++s.picture;
    s.since += seconds;
    s.there = s.able && dx9rend::engineshader::isThere("shaders/openbf2_hud");
    const bool many = draw(), round = s.able && s.there && s.bounce && s_settings.bounce > 0.0f && g_LightManager != 0;
    const bool pieces = cardparticles::strikesWalls();      // clods bounce off the walls, too: also in a mod without a lamp of ours
    dx9rend::IRenderView* const view = dx9rend::rendererGetRenderView();
    const Vec3 eye = eyeNow();
    if ((!many && !round) || !ready())
    {
        if (pieces && view) leveltree::frame(eye, true);
        none();
        return;
    }
    if (!view)
        return;
    static const std::vector<Lamp> s_none;
    const std::vector<Lamp>& lamps = many ? all() : s_none;
    leveltree::frame(eye, round || pieces || (s_settings.walls && !lamps.empty()));
    if (lamps.empty() && !round)
    {
        none();
        return;
    }
    static std::vector<float>    data;
    static std::vector<unsigned> cells;
    float corner[kLevels][3];
    for (int level = 0; level < kLevels; ++level)
    {
        const float cell = kCell[level];
        corner[level][0] = (std::floor(eye.x / cell) - kAcross / 2) * cell;
        corner[level][1] = (std::floor(eye.y / cell) - kHigh / 2) * cell;
        corner[level][2] = (std::floor(eye.z / cell) - kAcross / 2) * cell;
    }
    data.clear();
    for (int level = 0; level < kLevels; ++level)
        put(data, corner[level][0], corner[level][1], corner[level][2], 1.0f / kCell[level]);
    put(data, static_cast<float>(lamps.size()), 8.0f, static_cast<float>(probes::Grids), 0.0f);
    // The probes read the lamps of the picture before, and the surfaces what the probes have made of them.
    const bool says = round && probes::frame(eye, seconds, s.empty ? 0 : s.data, s.cells, s.walls);
    for (int grid = 0; grid < probes::Grids; ++grid)
        put(data, probes::grids()[grid][0], probes::grids()[grid][1], probes::grids()[grid][2], probes::grids()[grid][3]);
    put(data, says ? s_settings.dynamic ? 2.0f : 1.0f : 0.0f, s_settings.bounce, s_settings.brighter, s_settings.brighterInside);
    // What moves in the light of the brightest near by. A tracer is gone before anybody sees whose shadow that was.
    static std::vector<movers::Light> lights;
    lights.clear();
    for (const Lamp& lamp : lamps)
    {
        movers::Light light;
        light.place = lamp.place;
        light.reach = lamp.who & Line || !s_settings.movers ? 0.0f : lamp.reach;
        light.clear = lamp.clear;
        light.carrier = lamp.carrier;
        lights.push_back(light);
    }
    movers::frame(eye, lights, s.walls, kSlots * kSide * kSide / 2u);
    unsigned news = 0;
    for (const Lamp& lamp : lamps)
    {
        const int   slot = slotOf(lamp, news), moves = lights[static_cast<std::size_t>(&lamp - &lamps[0])].picture;
        const bool  cone = lamp.outer > -1.0f, line = (lamp.who & Line) != 0;
        const float sharp = cone ? 1.0f / std::max(lamp.inner - lamp.outer, 0.001f) : 0.0f;
        put(data, lamp.place.x, lamp.place.y, lamp.place.z, 1.0f / (lamp.reach * lamp.reach));
        put(data, lamp.colour.x, lamp.colour.y, lamp.colour.z, lamp.size > 0.0f ? 1.0f / (lamp.size * lamp.size) : 0.0f);
        if (line) put(data, lamp.way.x, lamp.way.y, lamp.way.z, 0.0f);
        else put(data, lamp.way.x * sharp, lamp.way.y * sharp, lamp.way.z * sharp, cone ? lamp.outer * sharp : -1.0f);
        // A tracer is somewhere else with each picture. When there is no time to look for the walls about it, it lights nothing: it would shine through them.
        const bool blind = line && slot < 0 && s_settings.walls && leveltree::number();
        put(data, reachOf(lamp), asFloat(static_cast<unsigned>(slot + 1)), asFloat(blind ? 0u : lamp.who), asFloat(static_cast<unsigned>(moves + 1)));
    }
    fill(lamps, corner, cells);
    bf2gfx11::writeStorage(device(), s.data, 0, &data[0], static_cast<unsigned>(data.size() * 4));
    bf2gfx11::writeStorage(device(), s.cells, 0, &cells[0], static_cast<unsigned>(cells.size() * 4));
    share();
    s.empty = false;
    s.shown = static_cast<unsigned>(lamps.size());
    s.made += news;
    if (s_settings.log && (s.told += seconds) > 1.0f)
    {
        s.told = 0.0f;
        std::fprintf(stderr, "%s\n", state().c_str());
    }
}

std::string state()
{
    char text[600];
    std::snprintf(text, sizeof(text), "lamps: %s, %u shown, %u flashes, %u numbers in cells, %u pictures of walls made, %s; %s; %s", !s.able ? "not with this mod or renderer" : !s_settings.enabled ? "off" : "on", s.shown,
                  static_cast<unsigned>(s.flashes.size()), s.names, s.made, movers::state().c_str(), leveltree::state().c_str(), probes::state().c_str());
    return text;
}

void forgetLevel()
{
    s.flashes.clear();
    s.now.clear();
    s.slots.assign(s.slots.size(), Slot());
    leveltree::forgetLevel();
    movers::forgetLevel();
    probes::forgetLevel();
    none();
}

void releaseDeviceObjects()
{
    if (s.data && device())
    {
        IDirect3DVertexBuffer9* const buffers[3] = { 0, 0, 0 };
        IDirect3DBaseTexture9* const  textures[3] = { 0, 0, 0 };
        bf2gfx11::shareWithDraws(device(), buffers, textures);
    }
    drop(s.data);
    drop(s.cells);
    drop(s.walls);
    s.failed = false;
    s.slots.clear();
    leveltree::releaseDeviceObjects();
    movers::releaseDeviceObjects();
    probes::releaseDeviceObjects();
}

} // namespace lamps
} // namespace geom
} // namespace hfe
} // namespace dice

#endif // BF2_IMAGE_RENDDX9
