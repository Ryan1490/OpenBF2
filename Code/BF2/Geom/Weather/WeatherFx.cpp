// [CHOSEN, not recovered] See WeatherFx.h and docs/weather.md: the colours, the wind and what lies on things.

#ifdef BF2_IMAGE_RENDDX9

#include "../../../RendDX9Abi/PluginAbi.h"
#include "WeatherFx.h"

#include "../MeshLines.h"
#include "../StaticMesh.h"
#include "../SunShadows.h"
#include "../Terrain.h"
#include "../XpLightManager.h"

#include "../../Core/ClassManager.h"
#include "../../Game/Objects/IObject.h"
#include "../../Game/Weather/WeatherEngine.h"
#include "../../RendDX9/PostProductionFrameWork.h"
#include "../../RendDX9/RendDX9Base.h"
#include "../../RendMisc/IRenderView.h"
#include "../../Scene/Object/ObjectManager.h"
#include "../../Scene/Object/ObjectPredicator.h"
#include "../../Scene/Object/WindManager.h"
#include "../../../RendDX9Abi/Frontier.h"
#include "../../../RendDX9Abi/PluginEntry.h"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <unordered_map>

#undef min
#undef max

namespace dice {
namespace hfe {
extern IBase* objectManager;
namespace dx9rend { extern void* g_raShaderConstants; }     // RenderQueues.cpp
namespace geom {
extern LightManager* g_LightManager;
extern IBase* g_Terrain;

namespace weatherfx {

Look g_look = Look();

namespace {

const float kSkyRay     = 80.0f;        // metres over an object in which a roof is looked for
const double kRayEvery  = 0.4;          // seconds
const int   kMostRays   = 8;            // in one picture
const double kForgotten = 120.0;        // seconds after which an object that is not drawn is forgotten
const double kFlash     = 0.55;         // seconds that lightning lasts

const weather::Shared* g_shared = 0;
std::vector<Bolt> g_bolts;

struct Soaked
{
    float  wet, cover;
    float  open;                        // 0 to 1, follows the last ray
    bool   roof;
    double ray, seen;                   // seconds of g_time
};

struct State
{
    State() : time(0.0), swept(0.0), rays(0), leaves(false), turned(0.0), globalWind(0.0f) {}

    double time, swept;                 // seconds; when the forgotten were last looked for
    int    rays;
    std::unordered_map<const void*, Soaked> soaked;
    bool   leaves;                      // `turned` is in use until the level ends
    double turned;                      // the wind the leaves have had, times seconds
    float  globalWind;
} g_state;

// A colour that the engine keeps divided by 255: read back and set each time, it would wander off.
struct Of255
{
    void read(void (*get)(float*))
    {
        float found[3];
        get(found);
        if (!known || std::memcmp(found, left, sizeof(found)) != 0)
            std::memcpy(own, found, sizeof(found));
        known = true;
    }
    void back(void (*set)(const float*), void (*get)(float*))
    {
        set(own);
        get(left);
    }

    bool  known;
    float own[3], left[3];              // the map's, and what the getter answers once it is put back
};
Of255 g_fog, g_seaA, g_seaB;            // the two of the sea are of the camera's two sides of its surface

inline float mixed(float a, float b, float share) { return a + (b - a) * share; }
inline float bounded(float value, float low, float high) { return value < low ? low : value > high ? high : value; }
inline float brightness(const float* color) { return 0.3f * color[0] + 0.55f * color[1] + 0.15f * color[2]; }

struct Colour
{
    Vec3 (*get)(const LightManager&);
    void (*set)(LightManager&, const Vec3&);
    bool sun, tree;
};
#define WEATHER_COLOUR(NAME, SUN, TREE) \
    { [](const LightManager& lights) -> Vec3 { return lights.get##NAME(); }, \
      [](LightManager& lights, const Vec3& color) { lights.set##NAME(color); }, SUN, TREE }
const Colour kColours[] = {
    WEATHER_COLOUR(SunColor, true, false),
    WEATHER_COLOUR(SunSpecColor, true, false),
    WEATHER_COLOUR(StaticSunColor, true, false),
    WEATHER_COLOUR(StaticSpecularColor, true, false),
    WEATHER_COLOUR(TreeSunColor, true, true),
    WEATHER_COLOUR(EffectSunColor, true, false),
    WEATHER_COLOUR(SkyColor, false, false),
    WEATHER_COLOUR(StaticSkyColor, false, false),
    WEATHER_COLOUR(AmbientColor, false, false),
    WEATHER_COLOUR(TreeAmbientColor, false, true),
    WEATHER_COLOUR(TreeSkyColor, false, true),
    WEATHER_COLOUR(EffectShadowColor, false, false),
};
#undef WEATHER_COLOUR
const int kColourCount = sizeof(kColours) / sizeof(kColours[0]);

struct Kept
{
    Vec3 own, given;
};
Kept g_kept[kColourCount];
Kept g_groundSun, g_groundSky;
Vec4 g_waterOwn, g_waterGiven;
Vec3 g_waterPaint;                      // the map's
bool g_coloured = false;

inline bool same(const Vec3& a, const Vec3& b) { return a.x == b.x && a.y == b.y && a.z == b.z; }

Vec3 under(const Vec3& own, bool sun)
{
    const float cloud = g_look.levels.cloud;
    const float c[3] = { own.x, own.y, own.z };
    float out[3];
    if (sun)
        for (int k = 0; k < 3; ++k)
            out[k] = c[k] * g_look.sunLeft;
    else
    {
        // Clouds hold back the blue and spread the light; a storm holds back the light too.
        const float grey = brightness(c), share = 0.75f * cloud;
        const float strength = (1.0f + 0.12f * cloud) * (1.0f - 0.22f * g_look.levels.storm);
        for (int k = 0; k < 3; ++k)
            out[k] = mixed(c[k], grey, share) * strength * (1.0f + 1.2f * g_look.flash)
                   + (c[k] > 0.02f ? 0.22f * g_look.flash : 0.0f);      // a sight for the night has taken this colour out
    }
    const Vec3 result = { out[0], out[1], out[2] };
    return result;
}

inline float lit(const Vec3& sun, const Vec3& sky)
{
    return brightness(&sky.x) + 0.5f * brightness(&sun.x);
}

// Trees have a light of their own, most of it from the sky on many maps: under clouds they would shine beside a ground that has lost
// its sun. They get no more of theirs than the ground has left of its own.
float leftForTrees(const Vec3& treeSun, const Vec3& treeSky)
{
    Vec3 temporary;
    const Vec3 groundSun = *terrain()->getSunColor(&temporary);
    const Vec3 groundSky = *terrain()->getGIColorTimes2(&temporary);
    const float ground = lit(groundSun, groundSky), tree = lit(under(treeSun, true), under(treeSky, false));
    if (ground < 0.001f || tree < 0.001f)
        return 1.0f;
    const float left = lit(under(groundSun, true), under(groundSky, false)) / ground * lit(treeSun, treeSky) / tree;
    return std::min(1.0f, left) * (1.0f - 0.3f * g_look.wet);           // wet leaves are darker, as the ground is
}

void colour()
{
    LightManager& lights = *g_LightManager;
    const float trees = leftForTrees(lights.getTreeSunColor(), lights.getTreeAmbientColor());
    for (int i = 0; i < kColourCount; ++i)
    {
        g_kept[i].own = kColours[i].get(lights);
        g_kept[i].given = under(g_kept[i].own, kColours[i].sun);
        if (kColours[i].tree)
        {
            g_kept[i].given.x *= trees;
            g_kept[i].given.y *= trees;
            g_kept[i].given.z *= trees;
        }
        kColours[i].set(lights, g_kept[i].given);
    }
    Vec3 temporary;
    g_groundSun.own = *terrain()->getSunColor(&temporary);
    g_groundSky.own = *terrain()->getGIColorTimes2(&temporary);
    g_groundSun.given = under(g_groundSun.own, true);
    g_groundSky.given = under(g_groundSky.own, false);
    terrain()->setSunColor(g_groundSun.given.x, g_groundSun.given.y, g_groundSun.given.z);
    terrain()->setGIColor(g_groundSky.given.x, g_groundSky.given.y, g_groundSky.given.z);
    Vec4 temporary4;
    g_waterOwn = *terrain()->getWaterSpecularColor(&temporary4);
    g_waterGiven = g_waterOwn;
    g_waterGiven.x *= g_look.sunLeft;
    g_waterGiven.y *= g_look.sunLeft;
    g_waterGiven.z *= g_look.sunLeft;
    terrain()->setWaterSpecularColor(g_waterGiven.x, g_waterGiven.y, g_waterGiven.z, g_waterGiven.w);
    g_waterPaint = terrain()->getWaterColor();
    terrain()->setWaterColor(under(g_waterPaint, false));

    g_fog.read(&dx9rend::postProductionGetFogColor255);
    g_seaA.read(&dx9rend::postProductionGetWaterFogColorA255);
    g_seaB.read(&dx9rend::postProductionGetWaterFogColor255);
    const float cloud = g_look.levels.cloud;
    g_look.airShare = 0.9f * cloud;
    const float grey = brightness(g_fog.own) / 255.0f * (1.0f - 0.08f * cloud) * (1.0f - 0.45f * g_look.levels.storm);
    const float tint[3] = { 0.96f, 1.0f, 1.05f };
    float given[3];
    for (int k = 0; k < 3; ++k)
    {
        g_look.air[k] = std::min(1.0f, grey * tint[k] + 0.12f * g_look.flash);
        g_look.haze[k] = mixed(g_fog.own[k] / 255.0f, g_look.air[k], g_look.airShare);
        given[k] = 255.0f * g_look.haze[k];
    }
    dx9rend::postProductionSetFogColor255(given);
    // The sea has a fog of its own, of the colour of the sky that it mirrors.
    float seaA[3], seaB[3];
    for (int k = 0; k < 3; ++k)
    {
        seaA[k] = mixed(g_seaA.own[k], 255.0f * g_look.air[k], g_look.airShare);
        seaB[k] = mixed(g_seaB.own[k], 255.0f * g_look.air[k], g_look.airShare);
    }
    dx9rend::postProductionSetWaterFogColorA255(seaA);
    dx9rend::postProductionSetWaterFogColorB255(seaB);
    g_coloured = true;
}

void uncolour()
{
    if (!g_coloured)
        return;
    g_coloured = false;
    // What somebody else has set in the meantime stays.
    if (g_LightManager)
        for (int i = 0; i < kColourCount; ++i)
            if (same(kColours[i].get(*g_LightManager), g_kept[i].given))
                kColours[i].set(*g_LightManager, g_kept[i].own);
    if (g_Terrain)
    {
        terrain()->setSunColor(g_groundSun.own.x, g_groundSun.own.y, g_groundSun.own.z);
        terrain()->setGIColor(g_groundSky.own.x, g_groundSky.own.y, g_groundSky.own.z);
        terrain()->setWaterSpecularColor(g_waterOwn.x, g_waterOwn.y, g_waterOwn.z, g_waterOwn.w);
        terrain()->setWaterColor(g_waterPaint);
    }
    g_seaA.back(&dx9rend::postProductionSetWaterFogColorA255, &dx9rend::postProductionGetWaterFogColorA255);
    g_seaB.back(&dx9rend::postProductionSetWaterFogColorB255, &dx9rend::postProductionGetWaterFogColor255);
    g_fog.back(&dx9rend::postProductionSetFogColor255, &dx9rend::postProductionGetFogColor255);
}

// How bright lightning is `age` seconds after it struck: it flickers.
float flicker(double age, unsigned number)
{
    if (age < 0.0 || age >= kFlash)
        return 0.0f;
    const float t = static_cast<float>(age);
    const float again = 0.12f + 0.16f * static_cast<float>((number >> 8) & 255) / 255.0f;
    const float first = std::exp(-t * 13.0f);
    const float second = t > again ? 0.8f * std::exp(-(t - again) * 11.0f) : 0.0f;
    const float third = (number & 4096) && t > 2.1f * again ? 0.6f * std::exp(-(t - 2.1f * again) * 12.0f) : 0.0f;
    return std::min(1.0f, std::max(first, std::max(second, third)));
}

void findBolts(const Vec3& eye)
{
    g_bolts.clear();
    g_look.flash = 0.0f;
    if (g_look.levels.storm <= 0.0f || g_shared->area <= 0.0f)
        return;
    static std::vector<weather::Strike> found;
    found.clear();
    g_shared->weather->strikes(g_look.clock - kFlash, g_look.clock, found);
    for (size_t i = 0; i < found.size(); ++i)
    {
        Bolt bolt;
        bolt.age = g_look.clock - found[i].time;
        bolt.light = flicker(bolt.age, found[i].number) * found[i].strength;
        if (bolt.light < 0.01f)
            continue;
        bolt.place.x = found[i].x * g_shared->area;
        bolt.place.z = found[i].z * g_shared->area;
        bolt.place.y = 0.0f;
        bolt.strength = found[i].strength;
        bolt.inside = found[i].inside;
        bolt.number = found[i].number;
        const float x = bolt.place.x - eye.x, z = bolt.place.z - eye.z;
        const float far1 = std::sqrt(x * x + z * z) / 900.0f;
        g_look.flash += bolt.light * (bolt.inside ? 0.5f : 1.0f) / (1.0f + far1 * far1);
        g_bolts.push_back(bolt);
    }
    g_look.flash = std::min(1.0f, g_look.flash);
}

world::WindManager* windManager()
{
    IBase* const found = classManager->getSingleton(renddx9abi::HostString("WindManager"));
    return static_cast<world::WindManager*>(static_cast<void*>(found));
}

class OtherRoots : public world::ObjectPredicator
{
public:
    virtual bool predicate(world::IObject* object) { return staticMeshRootParent(object) != root; }
    virtual unsigned int getFlags() const { return 0; }
    virtual bool performCulling(world::IObject*) { return true; }
    virtual bool predicateSurface(int) { return true; }
    const void* root;
};

bool roofOver(world::IObject* root, const Vec3& position)
{
    static OtherRoots others;
    others.root = root;
    world::IObject* object = 0;
    Vec3 point = {}, normal = {};
    int part = 0;
    return traceMeshLine(roofLine(position, kSkyRay, root), &others, false, false, object, point, normal, part);
}

float towards(float value, float goal, double seconds, float up, float down)
{
    const float pace = goal > value ? up : down;
    return goal + (value - goal) * static_cast<float>(std::exp(-seconds / pace));
}

} // anonymous namespace

Settings& settings()
{
    static Settings value = { 1.0f, true };
    return value;
}

const std::vector<Bolt>& bolts() { return g_bolts; }
const weather::Weather* current() { return g_shared ? g_shared->weather : 0; }

Frame::Frame(double seconds)
{
    g_look.shown = false;
    g_look.sunLeft = 1.0f;
    g_look.flash = 0.0f;
    seconds = seconds > 0.0 ? std::min(seconds, 0.5) : 0.0;
    g_look.seconds = seconds;
    g_state.time += seconds;
    g_state.rays = 0;
    if (!g_shared && classManager)
        g_shared = static_cast<const weather::Shared*>(static_cast<void*>(
            classManager->getSimpleSingleton(renddx9abi::HostString(weather::kSingleton))));

    // The leaves go on from where they are, whatever comes after.
    if (g_state.leaves)
        if (world::WindManager* const wind = windManager())
        {
            g_state.globalWind = wind->getGlobalWindSpeed();
            g_state.turned += static_cast<double>(g_state.globalWind) * seconds;
        }

    const weather::Weather* const now = current();
    if (!now || !now->active())
        forgetMirrors();
    if (!now || !now->active() || !g_LightManager || !g_Terrain || !dx9rend::g_raShaderConstants
        || dx9rend::rendererGetHemiRenderMode() != 0 || !sunshadows::supported())
        return;
    float fog[3];
    dx9rend::postProductionGetFogColor255(fog);
    if (fog[0] == 0.0f)                 // what a thermal sight is known by: it sees through all this
        return;

    g_look.clock = now->now();
    g_look.levels = now->levels();
    g_look.wet = now->wet();
    g_look.cover = now->cover();
    float speed = 0.0f, from = 0.0f;
    now->windAt(g_look.clock, speed, from);
    const float angle = from * 3.14159265f / 180.0f;
    g_look.windX = -speed * std::sin(angle);
    g_look.windZ = -speed * std::cos(angle);
    const float cloud = g_look.levels.cloud;
    g_look.sunLeft = 1.0f - 0.95f * cloud * std::sqrt(cloud);
    g_look.shown = true;

    if (!g_state.leaves)
        if (world::WindManager* const wind = windManager())
        {
            g_state.leaves = true;
            g_state.globalWind = wind->getGlobalWindSpeed();
            const float begun = *reinterpret_cast<const float*>(dx9rend::raShaderConstantsAt(148));
            g_state.turned = static_cast<double>(g_state.globalWind) * begun;
        }

    const Vec3 eye = *reinterpret_cast<const Vec3*>(&dx9rend::rendererGetRenderView()->getViewMatrixPtr()->m[12]);
    findBolts(eye);
    colour();
    dimMirrors(g_look.levels.cloud, g_look.levels.storm);
}

Frame::~Frame()
{
    uncolour();
}

bool active() { return g_look.shown; }
float sunLeft() { return g_look.shown ? g_look.sunLeft : 1.0f; }

float leafWind(float shipped)
{
    if (!g_state.leaves || !dx9rend::g_raShaderConstants)
        return shipped;
    const float time = *reinterpret_cast<const float*>(dx9rend::raShaderConstantsAt(148));
    if (!(time > 0.01f))
        return shipped;
    // What a helicopter adds stays as it is.
    return static_cast<float>(g_state.turned / time) + (shipped - g_state.globalWind);
}

Sway sway()
{
    Sway result = { 1.0f, 1.0f };
    if (g_look.shown)
    {
        const float speed = std::sqrt(g_look.windX * g_look.windX + g_look.windZ * g_look.windZ);
        result.faster = 1.0f + 0.1f * std::min(speed, 20.0f);
        result.wider = 1.0f + 0.07f * std::min(speed, 20.0f);
    }
    return result;
}

void soak(world::IObject* root, const Vec3& position, bool inside, float out[3])
{
    out[0] = out[1] = out[2] = 0.0f;
    if (!g_look.shown || !root || (g_look.wet <= 0.0f && g_look.cover <= 0.0f && g_look.levels.rain <= 0.0f && g_look.levels.snow <= 0.0f
                                   && g_state.soaked.empty()))
        return;
    if (g_state.time - g_state.swept > kForgotten)
    {
        g_state.swept = g_state.time;
        for (std::unordered_map<const void*, Soaked>::iterator it = g_state.soaked.begin(); it != g_state.soaked.end();)
            if (g_state.time - it->second.seen > kForgotten)
                it = g_state.soaked.erase(it);
            else
                ++it;
    }

    const std::unordered_map<const void*, Soaked>::iterator known = g_state.soaked.find(root);
    const bool first = known == g_state.soaked.end() || g_state.time - known->second.seen > kForgotten;
    Soaked& one = first ? g_state.soaked[root] : known->second;
    if (first || (g_state.time - one.ray > kRayEvery && g_state.rays < kMostRays))
    {
        ++g_state.rays;
        one.roof = roofOver(root, position);
        one.ray = g_state.time;
    }
    const float open = one.roof ? 0.0f : 1.0f;
    if (first)
    {
        // It was somewhere before it came into the picture: as wet as the ground it stands on.
        one.open = open;
        one.wet = open * g_look.wet;
        one.cover = open * g_look.cover;
        one.seen = g_state.time;
    }
    const double passed = g_state.time - one.seen;
    if (passed > 0.0)
    {
        one.seen = g_state.time;
        one.open = towards(one.open, open, passed, 0.5f, 0.5f);
        const float rain = g_look.levels.rain, snow = g_look.levels.snow;
        const float wet = std::min(1.0f, rain * 2.2f) * open;
        const float cover = std::min(1.0f, snow * 1.6f) * open;
        const float before = one.cover;
        one.wet = towards(one.wet, wet, passed, 14.0f, 55.0f);
        one.cover = towards(one.cover, cover, passed, 40.0f, 35.0f);
        if (one.cover < before)             // melted
            one.wet = std::min(1.0f, one.wet + 0.7f * (before - one.cover));
        if (one.wet < 0.002f)
            one.wet = 0.0f;
        if (one.cover < 0.002f)
            one.cover = 0.0f;
    }
    if (inside || !settings().surfaces)
        return;
    out[0] = one.wet;
    out[1] = one.cover;
    out[2] = one.open * std::min(1.0f, g_look.levels.rain * 2.0f);
}

void tellSoldier(const float soaked[3])
{
    if (g_shared)
        std::memcpy(g_shared->soldier, soaked, sizeof(g_shared->soldier));
}

void forgetState()
{
    uncolour();
    forgetMirrors();
    g_state = State();
    g_fog.known = g_seaA.known = g_seaB.known = false;
    g_bolts.clear();
    g_look = Look();
    g_look.sunLeft = 1.0f;
}

} // namespace weatherfx
} // namespace geom
} // namespace hfe
} // namespace dice

#endif // BF2_IMAGE_RENDDX9
