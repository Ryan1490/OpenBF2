// [CHOSEN, not recovered] See WeatherFx.h and docs/weather.md: the colours, the wind and what lies on things.

#ifdef BF2_IMAGE_RENDDX9

#include "../../../RendDX9Abi/PluginAbi.h"
#include "WeatherFx.h"
#include "AirPictures.h"
#include "CloudPictures.h"
#include "Soaking.h"

#include "../ITerrainEditable.h"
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
#include "../../RendDX9/ShaderLoading.h"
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
const float kHeldSnow   = 0.28f;        // hands that move and a weapon they handle keep a thin coat, not a crust
const double kForgotten = 120.0;        // seconds after which an object that is not drawn is forgotten
const double kFlash     = 0.55;         // seconds that lightning lasts

const weather::Shared* g_shared = 0;
std::vector<Bolt> g_bolts;

struct Soaked : Soaking
{
    bool   roof, bare;                  // bare: it has no roof of its own over the eyes of who looks out of it
    double ray, seen;                   // seconds of g_time
};

struct State
{
    State() : time(0.0), swept(0.0), rays(0), leaves(false), turned(0.0), globalWind(0.0f), sunKnown(false) {}

    double time, swept;                 // seconds; when the forgotten were last looked for
    int    rays;
    std::unordered_map<const void*, Soaked> soaked;
    bool   leaves;                      // `turned` is in use until the level ends
    double turned;                      // the wind the leaves have had, times seconds
    float  globalWind;
    bool   sunKnown;                    // g_look.sunLeft is of the picture before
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
Of255 g_fog, g_seaA, g_seaB;            // the two of the sea are for who is in it: at its surface, and ten metres down

inline float mixed(float a, float b, float share) { return a + (b - a) * share; }
inline float bounded(float value, float low, float high) { return value < low ? low : value > high ? high : value; }
inline float brightness(const float* color) { return 0.3f * color[0] + 0.55f * color[1] + 0.15f * color[2]; }

enum Light { Sun, Sky, TreeSun, TreeSky, Open };         // Open: all that reaches something in the sun, sky and sun together
struct Colour
{
    Vec3 (*get)(const LightManager&);
    void (*set)(LightManager&, const Vec3&);
    Light light;
};
#define WEATHER_COLOUR(NAME, LIGHT) \
    { [](const LightManager& lights) -> Vec3 { return lights.get##NAME(); }, \
      [](LightManager& lights, const Vec3& color) { lights.set##NAME(color); }, LIGHT }
const Colour kColours[] = {
    WEATHER_COLOUR(SunColor, Sun),
    WEATHER_COLOUR(SunSpecColor, Sun),
    WEATHER_COLOUR(StaticSunColor, Sun),
    WEATHER_COLOUR(StaticSpecularColor, Sun),
    WEATHER_COLOUR(TreeSunColor, TreeSun),
    WEATHER_COLOUR(EffectSunColor, Open),
    WEATHER_COLOUR(SkyColor, Sky),
    WEATHER_COLOUR(StaticSkyColor, Sky),
    WEATHER_COLOUR(AmbientColor, Sky),
    WEATHER_COLOUR(TreeAmbientColor, TreeSky),
    WEATHER_COLOUR(TreeSkyColor, TreeSky),
    WEATHER_COLOUR(EffectShadowColor, Sky),
};
#undef WEATHER_COLOUR
const int kColourCount = sizeof(kColours) / sizeof(kColours[0]);

struct Kept
{
    Vec3 own, given;
};
Kept g_kept[kColourCount];
Kept g_groundSky, g_groundSun;
Vec4 g_waterOwn, g_waterGiven;
Vec3 g_waterPaint;                      // the map's
float g_skyGain = 1.0f;
bool g_coloured = false;

inline bool same(const Vec3& a, const Vec3& b) { return a.x == b.x && a.y == b.y && a.z == b.z; }

// How much of its colour the light has lost: in clouds, and as much in fog and in sand. The blue of the night is that of the map, not of a sky.
inline float greyed()
{
    return 0.78f * std::max(g_look.levels.cloud, bounded(std::max(g_look.levels.fog, g_look.levels.sand), 0.0f, 1.0f))
         * (1.0f - std::max(0.7f * g_look.colours.night, bounded(g_look.levels.mapColor, 0.0f, 1.0f)));
}

// In the colour that the light has in this weather.
inline Vec3 lighted(const Vec3& color)
{
    const float* const light = g_look.colours.light;
    const Vec3 result = { color.x * light[0], color.y * light[1], color.z * light[2] };
    return result;
}

// The light of the sky. Clouds hold back the blue and spread the light; lightning adds its own.
Vec3 under(const Vec3& own)
{
    const float grey = brightness(&own.x), share = greyed();
    const float strength = g_skyGain * (1.0f + 0.5f * g_look.flash);
    const Vec3 result = { mixed(own.x, grey, share) * strength, mixed(own.y, grey, share) * strength, mixed(own.z, grey, share) * strength };
    return result;
}

// How far one sees: the fog of the map, or that of the weather where it is nearer. All shaders, those of the mod too, go by these four:
// where it begins, where it ends, how fast its straight part falls, and where that stops.
struct Sight
{
    bool  known;
    float own[4], given[4];
} g_sight;

void thicken()
{
    dx9rend::postProductionGetFogState(g_sight.own);
    g_sight.known = nearerFog(g_sight.own, weather::sightIn(g_look.levels), g_sight.given);
    if (g_sight.known)
        dx9rend::postProductionSetFogState(g_sight.given);
}

void clearUp()
{
    float now[4];
    if (g_sight.known)
    {
        dx9rend::postProductionGetFogState(now);
        if (std::memcmp(now, g_sight.given, sizeof(now)) == 0)      // or somebody else has set it
            dx9rend::postProductionSetFogState(g_sight.own);
    }
    g_sight.known = false;
}

inline float lit(const Vec3& sun, const Vec3& sky)
{
    return brightness(&sky.x) + 0.5f * brightness(&sun.x);
}

inline Vec3 times(const Vec3& a, float by)
{
    const Vec3 result = { a.x * by, a.y * by, a.z * by };
    return result;
}

// How much light a ground in the open, where the camera is, has left of its own.
float leftForGround()
{
    Vec3 temporary;
    const Vec3 sun = *terrain()->getSunColor(&temporary), sky = *terrain()->getGIColorTimes2(&temporary);
    const float own = lit(sun, sky);
    g_skyGain = clouds::skyGain(g_look.levels, brightness(&sky.x), 0.5f * brightness(&sun.x), g_look.colours.night);
    if (own < 0.001f)
        return 1.0f;
    g_look.skyShare = brightness(&under(sky).x) / own;
    g_look.sunShare = 0.5f * brightness(&sun.x) / own;
    return g_look.skyShare + g_look.sunShare * g_look.sunLeft * g_look.sunInSand;
}

// Trees have a light of their own, most of it from the sky on many maps: under clouds they would shine beside a ground that has lost
// its sun. They get no more of theirs than the ground has left of its own. `sun` and `sky` are the map's, `given` what they get.
float leftForTrees(const Vec3& sun, const Vec3& sky, const Vec3& givenSun, const Vec3& givenSky, float ground)
{
    const float tree = lit(givenSun, givenSky);
    if (tree < 0.001f)
        return 1.0f;
    return std::min(1.0f, ground * lit(sun, sky) / tree);
}

// Smoke and dust have one colour for the sun, with the sky in it, and one for the shade: under clouds the first is that of the ground.
Vec3 inTheOpen(const Vec3& own, float ground)
{
    const float grey = brightness(&own.x), share = greyed();
    const Vec3 result = { mixed(own.x, grey, share) * ground, mixed(own.y, grey, share) * ground, mixed(own.z, grey, share) * ground };
    return result;
}

void colour()
{
    LightManager& lights = *g_LightManager;
    const float ground = leftForGround(), direct = g_look.sunLeft * g_look.sunInSand;
    const float trees = leftForTrees(lights.getTreeSunColor(), lights.getTreeAmbientColor(), times(lights.getTreeSunColor(), direct),
                                     under(lights.getTreeAmbientColor()), ground);
    g_look.trunks = leftForTrees(lights.getStaticSunColor(), lights.getStaticSkyColor(), times(lights.getStaticSunColor(), direct),
                                 under(lights.getStaticSkyColor()), ground);
    for (int i = 0; i < kColourCount; ++i)
    {
        const Vec3 own = kColours[i].get(lights);
        Vec3 given = own;
        switch (kColours[i].light)
        {
        case Sun:     given = times(own, direct); break;     // our own shaders go by the shade of the clouds beside that
        case Sky:     given = under(own); break;
        case TreeSun: given = times(own, trees * direct); break;
        case TreeSky: given = times(under(own), trees); break;
        case Open:    given = inTheOpen(own, ground); g_look.smoke = own; break;
        }
        given = lighted(given);
        g_kept[i].own = own;
        g_kept[i].given = given;
        kColours[i].set(lights, given);
    }
    Vec3 temporary;
    g_groundSky.own = *terrain()->getGIColorTimes2(&temporary);
    g_groundSky.given = lighted(under(g_groundSky.own));
    terrain()->setGIColor(g_groundSky.given.x, g_groundSky.given.y, g_groundSky.given.z);
    g_look.groundSky = 0.5f * brightness(&g_groundSky.given.x);
    // Its shaders go by the shade of the clouds themselves. The one of an editor, for a terrain that is being changed, knows of none.
    g_groundSun.own = *terrain()->getSunColor(&temporary);
    const float through = terrain()->queryInterface(kIID_ITerrainEditable) ? g_look.sunMean : 1.0f;
    g_groundSun.given = lighted(times(g_groundSun.own, through * g_look.sunInSand));
    terrain()->setSunColor(g_groundSun.given.x, g_groundSun.given.y, g_groundSun.given.z);
    Vec4 temporary4;
    g_waterOwn = *terrain()->getWaterSpecularColor(&temporary4);
    g_waterGiven = g_waterOwn;
    g_waterGiven.x *= direct * g_look.colours.light[0];
    g_waterGiven.y *= direct * g_look.colours.light[1];
    g_waterGiven.z *= direct * g_look.colours.light[2];
    terrain()->setWaterSpecularColor(g_waterGiven.x, g_waterGiven.y, g_waterGiven.z, g_waterGiven.w);
    g_waterPaint = terrain()->getWaterColor();
    terrain()->setWaterColor(lighted(under(g_waterPaint)));

    g_seaA.read(&dx9rend::postProductionGetWaterFogColorA255);
    g_seaB.read(&dx9rend::postProductionGetWaterFogColor255);
    float given[3];
    for (int k = 0; k < 3; ++k)
    {
        g_look.haze[k] = std::min(1.0f, g_look.colours.haze[k] + 0.12f * g_look.flash);
        given[k] = 255.0f * g_look.haze[k];
    }
    dx9rend::postProductionSetFogColor255(given);
    // Under the surface it is as the map has it, with the light that is left.
    const Vec3 all = { ground, ground, ground }, left = lighted(all);
    const float deep[3] = { left.x, left.y, left.z };
    float seaA[3], seaB[3];
    for (int k = 0; k < 3; ++k)
    {
        seaA[k] = std::min(255.0f, g_seaA.own[k] * deep[k]);
        seaB[k] = std::min(255.0f, g_seaB.own[k] * deep[k]);
    }
    dx9rend::postProductionSetWaterFogColorA255(seaA);
    dx9rend::postProductionSetWaterFogColorB255(seaB);
    thicken();
    g_coloured = true;
}

void uncolour()
{
    if (!g_coloured)
        return;
    g_coloured = false;
    clearUp();
    // What somebody else has set in the meantime stays.
    if (g_LightManager)
        for (int i = 0; i < kColourCount; ++i)
            if (same(kColours[i].get(*g_LightManager), g_kept[i].given))
                kColours[i].set(*g_LightManager, g_kept[i].own);
    if (g_Terrain)
    {
        terrain()->setGIColor(g_groundSky.own.x, g_groundSky.own.y, g_groundSky.own.z);
        terrain()->setSunColor(g_groundSun.own.x, g_groundSun.own.y, g_groundSun.own.z);
        terrain()->setWaterSpecularColor(g_waterOwn.x, g_waterOwn.y, g_waterOwn.z, g_waterOwn.w);
        terrain()->setWaterColor(g_waterPaint);
    }
    g_seaA.back(&dx9rend::postProductionSetWaterFogColorA255, &dx9rend::postProductionGetWaterFogColorA255);
    g_seaB.back(&dx9rend::postProductionSetWaterFogColorB255, &dx9rend::postProductionGetWaterFogColor255);
    g_fog.back(&dx9rend::postProductionSetFogColor255, &dx9rend::postProductionGetFogColor255);
}

// What the clouds leave of the sun on the whole, for the ground that is too far away for their shade.
float meanSun()
{
    const int kPlaces = 32;
    static float found[kPlaces];
    static unsigned next = 0;
    for (int i = 0; i < (g_state.sunKnown ? 1 : kPlaces); ++i, ++next)
    {
        const float x = std::fmod(next * 0.754877666f, 1.0f), z = std::fmod(next * 0.569840291f, 1.0f);
        const Vec3 place = { (x - 0.5f) * 8000.0f, 0.0f, (z - 0.5f) * 8000.0f };
        found[next % kPlaces] = clouds::sunThrough(g_look.field, place, g_look.sun);
        next &= 0xFFFF;
    }
    float sum = 0.0f;
    for (int i = 0; i < kPlaces; ++i)
        sum += found[i];
    return sum / kPlaces;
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

Vec3 g_eye = { 0.0f, 0.0f, 0.0f };      // of the last picture

void findBolts(const Vec3& eye)
{
    g_eye = eye;
    g_bolts.clear();
    g_look.flash = 0.0f;
    if (g_shared->area <= 0.0f)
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

const unsigned int kSoldierId = 50391;       // world::IID_ISoldier: Core/Ids.h has symbols that XpLightManager.cpp has too

// The vehicle itself, without who sits in it.
class OwnRoot : public world::ObjectPredicator
{
public:
    virtual bool predicate(world::IObject* object) { return staticMeshRootParent(object) == root && !object->queryInterface(kSoldierId); }
    virtual unsigned int getFlags() const { return 0; }
    virtual bool performCulling(world::IObject*) { return true; }
    virtual bool predicateSurface(int) { return true; }
    const void* root;
};

// Whoever sits in something without a roof sits in the weather. Of five lines upwards from around his eyes most pass by the vehicle itself; a cage of pipes is no roof.
bool openAbove(world::IObject* root)
{
    static OwnRoot own;
    own.root = root;
    static const float kAround[5][2] = { { 0.0f, 0.0f }, { 0.35f, 0.0f }, { -0.35f, 0.0f }, { 0.0f, 0.35f }, { 0.0f, -0.35f } };
    int closed = 0;
    for (int i = 0; i < 5; ++i)
    {
        const Vec3 from = { g_eye.x + kAround[i][0], g_eye.y + 0.1f, g_eye.z + kAround[i][1] };
        world::IObject* object = 0;
        Vec3 point = {}, normal = {};
        int part = 0;
        closed += traceMeshLine(sunHeightLine(from, 4.0f), &own, false, false, object, point, normal, part) ? 1 : 0;
    }
    return closed < 3;
}

bool roofOver(world::IObject* root, const Vec3& position)
{
    static OtherRoots others;
    others.root = root;
    world::IObject* object = 0;
    Vec3 point = {}, normal = {};
    int part = 0;
    return traceMeshLine(roofLine(position, kSkyRay, root), &others, false, false, object, point, normal, part);
}

} // anonymous namespace

Settings& settings()
{
    static Settings value = { clouds::Full, true, 1.0f, true, 3, 2, air::Shafts };
    return value;
}

bool nearerFog(const float own[4], float sight, float given[4])
{
    const float end = own[1];
    if (sight <= 0.0f || !(end > 1.0f))
        return false;
    const float share = bounded((1.3f * end - sight) / (0.8f * end), 0.0f, 1.0f);
    if (share <= 0.0f)
        return false;
    // Close to the three twentieths that air of one thickness leaves at that distance, and nothing beyond it.
    const float through = std::min(sight, end);
    const float thick[4] = { 0.0f, 1.15f * through, 1.84f, 0.3f };
    for (int i = 0; i < 4; ++i)
        given[i] = mixed(own[i], thick[i], share * share * (3.0f - 2.0f * share));
    return true;
}

const std::vector<Bolt>& bolts() { return g_bolts; }
const weather::Weather* current() { return g_shared ? g_shared->weather : 0; }
const weather::Shared* shared()
{
    if (!g_shared && classManager)
        g_shared = static_cast<const weather::Shared*>(static_cast<void*>(
            classManager->getSimpleSingleton(renddx9abi::HostString(weather::kSingleton))));
    return g_shared;
}

bool tellIfSeen()
{
    // Asked first, and by everybody: on a night map, which may be the first one, the shaders that answer it are away.
    const bool shadows = sunshadows::possible(), able = shadows && drawable();
    if (shared())
        g_shared->unseen = !able;
    return able && sunshadows::supported();
}

Frame::Frame(double seconds)
{
    g_look.shown = false;
    g_look.flash = 0.0f;
    seconds = seconds > 0.0 ? std::min(seconds, 0.5) : 0.0;
    g_look.seconds = seconds;
    g_state.time += seconds;
    g_state.rays = 0;
    shared();

    // The leaves go on from where they are, whatever comes after.
    if (g_state.leaves)
        if (world::WindManager* const wind = windManager())
        {
            g_state.globalWind = wind->getGlobalWindSpeed();
            g_state.turned += static_cast<double>(g_state.globalWind) * seconds;
        }

    const bool able = tellIfSeen();
    const weather::Weather* const now = !able || (g_shared && g_shared->hidden) ? 0 : current();
    if (!now || !now->active())
    {
        forgetMirrors();
        g_state.sunKnown = false;
    }
    if (!now || !now->active() || !g_LightManager || !g_Terrain || !dx9rend::g_raShaderConstants
        || dx9rend::rendererGetHemiRenderMode() != 0)
        return;
    if (dx9rend::modShaderRules().thermal)
    {
        float fog[3];
        dx9rend::postProductionGetFogColor255(fog);
        if (fog[0] == 0.0f)             // what a thermal sight of such a mod is known by: it sees through all this
            return;
    }

    const Vec3 eye = *reinterpret_cast<const Vec3*>(&dx9rend::rendererGetRenderView()->getViewMatrixPtr()->m[12]);
    const float half = g_shared->half;
    const float x = half > 0.0f ? eye.x / half : 0.0f, z = half > 0.0f ? eye.z / half : 0.0f;
    g_look.clock = now->now();
    const weather::Land* const land = g_shared->land;
    const bool known = land && land->ready();
    const weather::Weather::Place place = { x, z, 0.0f, known ? eye.y - land->highest() : 0.0f };
    g_look.levels = now->levelsAt(place);
    g_look.layer = now->layerAt(x, z);
    g_look.over = now->over(place);
    const weather::State& state = now->state();
    const float fallen = now->fallenAt(x, z);
    g_look.wet = mixed(state.wetBefore, state.wet, fallen);
    g_look.cover = mixed(state.coverBefore, state.cover, fallen);
    float speed = 0.0f, from = 0.0f;
    now->windAt(g_look.clock, speed, from);
    const float angle = from * 3.14159265f / 180.0f;
    g_look.windX = -speed * std::sin(angle);
    g_look.windZ = -speed * std::cos(angle);
    g_look.shown = true;

    const Vec3 down = g_LightManager->getSunDirection();
    const float length = std::sqrt(down.x * down.x + down.y * down.y + down.z * down.z);
    const Vec3 above = { 0.0f, 1.0f, 0.0f };
    g_look.sun = length > 0.001f ? times(down, (down.y > 0.0f ? 1.0f : -1.0f) / length) : above;
    clouds::Field& field = g_look.field;
    field.weather = now;
    field.half = half;
    // High above the ground the wind is stronger, and never quite still.
    const float drift = static_cast<float>(seconds) * (1.6f * speed + 4.0f);
    field.drift[0] += drift * std::sin(angle);
    field.drift[1] += 0.6f * static_cast<float>(seconds);       // their shapes change
    field.drift[2] += drift * std::cos(angle);
    float low = 0.0f, top = 0.0f;
    heights(low, top);
    clouds::place(field, g_look.layer, known ? land->highest() : std::min(top, low + 600.0f), eye.y);    // some maps have a mast that reaches further
    const float cloud = g_look.levels.cloud;
    const bool volume = settings().clouds > clouds::Flat && clouds::shapesMade();
    const float left = volume ? clouds::sunThrough(field, eye, g_look.sun) : 1.0f - 0.95f * cloud * std::sqrt(cloud);
    // A cloud comes and goes within a second, however fast one drives under it.
    if (!g_state.sunKnown)
        g_look.sunLeft = left;
    else
        g_look.sunLeft += (left - g_look.sunLeft) * (1.0f - std::exp(-static_cast<float>(seconds) / 0.4f));
    g_look.sunMean = volume ? meanSun() : g_look.sunLeft;
    g_look.sunInSand = clouds::sunThroughSand(g_look.levels);
    g_state.sunKnown = true;

    if (!g_state.leaves)
        if (world::WindManager* const wind = windManager())
        {
            g_state.leaves = true;
            g_state.globalWind = wind->getGlobalWindSpeed();
            const float begun = *reinterpret_cast<const float*>(dx9rend::raShaderConstantsAt(148));
            g_state.turned = static_cast<double>(g_state.globalWind) * begun;
        }

    findBolts(eye);
    g_fog.read(&dx9rend::postProductionGetFogColor255);
    const Vec3 sunColour = g_LightManager->getSunColor();
    const float fogColour[3] = { g_fog.own[0] / 255.0f, g_fog.own[1] / 255.0f, g_fog.own[2] / 255.0f };
    const float sunRgb[3] = { sunColour.x, sunColour.y, sunColour.z };
    g_look.colours = clouds::coloursFor(g_look.levels, fogColour, sunRgb, g_look.over);
    clouds::seeFar(field, g_look.colours, g_look.over);
    std::memcpy(g_shared->shown[0], g_look.colours.haze, sizeof(g_shared->shown[0]));
    clouds::seenAs(g_look.colours, g_shared->shown[1]);
    colour();
    // Mist and sand are as grey for a mirror as a closed sky.
    dimMirrors(std::max(g_look.levels.cloud, std::max(0.9f * g_look.levels.fog, 0.7f * g_look.levels.sand)), g_look.levels.storm);
}

Frame::~Frame()
{
    uncolour();
}

bool active() { return g_look.shown; }
bool fallsHere(float& rain, float& snow, float& wet)
{
    if (!g_look.shown || !current())
        return false;
    rain = g_look.levels.rain;
    snow = g_look.levels.snow;
    wet = current()->wet();
    return true;
}

float sunLeft() { return g_look.shown ? g_look.sunLeft * g_look.sunInSand : 1.0f; }
float trunkLight() { return g_look.shown ? g_look.trunks : 1.0f; }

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

void soak(world::IObject* root, const Vec3& position, bool firstPerson, bool inside, float out[3])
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
    if (first && g_state.rays >= kMostRays)
        return;                             // dry in this picture: nobody has looked up from there yet
    Soaked& one = first ? g_state.soaked[root] : known->second;
    if (first || (g_state.time - one.ray > kRayEvery && g_state.rays < kMostRays))
    {
        ++g_state.rays;
        one.roof = roofOver(root, position);
        one.bare = inside && openAbove(root);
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
        soakFor(one, open, g_look.levels.rain, g_look.levels.snow, passed);
    }
    if ((inside && !one.bare) || !settings().surfaces)
        return;
    out[0] = one.wet;
    out[1] = firstPerson && !inside ? std::min(one.cover, kHeldSnow) : one.cover;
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
    g_look.sunLeft = g_look.sunInSand = 1.0f;
}

} // namespace weatherfx
} // namespace geom
} // namespace hfe
} // namespace dice

#endif // BF2_IMAGE_RENDDX9
