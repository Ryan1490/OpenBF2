// [CHOSEN, not recovered] See EffectBench.h.
#include "EffectBench.h"
#include "EffectEngine.h"
#include "EffectVeils.h"

#include "../../Core/Ids.h"
#include "../../Core/WeakPtr.h"
#include "../../Math/Mat4.h"
#include "../../Math/Vec3.h"
#include "../../Scene/Object/ObjectManager.h"
#include "../../Scene/Object/ObjectTypes/Base/ObjectTemplateManager.h"
#include "../../Physics/HeightmapCluster.h"
#include "../IGameLogic.h"
#include "../Objects/Fx/EffectBundle.h"
#include "../Objects/IObject.h"
#include "../Objects/IObjectTemplate.h"
#include "../Objects/Projectiles/GenericProjectileTemplate.h"
#include "../Objects/Projectiles/SmokeClouds.h"

#include <cmath>
#include <vector>
#include <cstdio>

namespace dice {
namespace hfe {
namespace world { extern IBase* heightmapCluster; }

namespace effects {

#if !DEDICATED

namespace {

const float kBehind = 80.0f, kFar = 500.0f;     // metres: where a flying one begins and where it ends

struct Bench
{
    Trial                    trial;
    bool                     on = false;
    WeakPtr<world::IObject>  object;
    Vec3                     from = { 0.0f, 0.0f, 0.0f };
    Vec3                     way = { 0.0f, 0.0f, 1.0f };
    float                    gone = 0.0f;       // metres
    float                    since = 0.0f;      // seconds
};
Bench s_bench;
std::vector<WeakPtr<world::IObject> > s_placed;        // those at places of their own, before the last one

bool isEffect(const world::IObjectTemplate* made)
{
    const unsigned int kind = made ? made->getClassID() : 0u;
    return kind == world::CID_EffectBundleTemplate || kind == world::CID_WheelEffectBundleTemplate || kind == world::CID_AirDraftEffectBundleTemplate;
}

void take(world::IObject* object)
{
    if (!object || !world::objectManager)
        return;
    object->handleMessage(static_cast<world::TemplateMessage>(1), 0, false);     // its sources stop; what hangs in the air stays until it is gone
    world::objectManager->destroyObject(object);
}

// What one stands on there: the ground, or a thing on it that is not higher than the eye.
float floorUnder(const Vec3& at)
{
    world::IHeightmapCluster* const land = static_cast<world::IHeightmapCluster*>(world::heightmapCluster);
    float high = land ? static_cast<float>(land->getHeightInWorldCoords(at.x, at.z)) : at.y - 1.7f;
    world::IObject* hit = 0;
    Vec3 point = { 0.0f, 0.0f, 0.0f };
    const Vec3 from = { at.x, at.y + 0.5f, at.z }, to = { at.x, high, at.z };
    if (from.y > high && world::checkIfRayHitAnyObjectOrGround(from, to, 0, hit, false, false, true, &point) && point.y > high)
        high = point.y;
    return high;
}

Mat4 placed(const Vec3& at, const Vec3& ahead)
{
    Mat4 stands = Mat4::getIdentity();
    const float across = std::sqrt(ahead.x * ahead.x + ahead.z * ahead.z);
    const Vec3 right = { across > 0.001f ? ahead.z / across : 1.0f, 0.0f, across > 0.001f ? -ahead.x / across : 0.0f };
    stands.m[0] = right.x; stands.m[1] = right.y; stands.m[2] = right.z;
    stands.m[4] = ahead.y * right.z - ahead.z * right.y;
    stands.m[5] = ahead.z * right.x - ahead.x * right.z;
    stands.m[6] = ahead.x * right.y - ahead.y * right.x;
    stands.m[8] = ahead.x; stands.m[9] = ahead.y; stands.m[10] = ahead.z;
    stands.m[12] = at.x; stands.m[13] = at.y; stands.m[14] = at.z;
    return stands;
}

// Another one of it. False: the game made none.
bool begin()
{
    Bench& bench = s_bench;
    world::IObjectTemplate* const made = world::objectTemplateManager ? world::objectTemplateManager->getTemplate(bench.trial.effect) : 0;
    if (!isEffect(made) || !world::objectManager)
        return false;
    Mat4 eye = Mat4::getIdentity();
    float reach = 0.0f;
    world::objectManager->getCameraInfo(&eye, &reach, 0);
    Vec3 ahead = { eye.m[8], eye.m[9], eye.m[10] };
    Vec3 at = { eye.m[12], eye.m[13], eye.m[14] };
    if (bench.trial.fixed)
    {
        const Vec3 up = { 0.0f, 0.0f, 1.0f };
        at = Vec3{ bench.trial.at[0], bench.trial.at[1], bench.trial.at[2] };
        ahead = up;
    }
    else if (bench.trial.speed > 0.0f)
    {
        at.x += eye.m[0] * bench.trial.ahead - ahead.x * kBehind;
        at.y += eye.m[1] * bench.trial.ahead - ahead.y * kBehind + 1.0f;
        at.z += eye.m[2] * bench.trial.ahead - ahead.z * kBehind;
    }
    else
    {
        const float flat = std::sqrt(ahead.x * ahead.x + ahead.z * ahead.z);
        ahead.x = flat > 0.001f ? ahead.x / flat : 0.0f;
        ahead.y = 0.0f;
        ahead.z = flat > 0.001f ? ahead.z / flat : 1.0f;
        at.x += ahead.x * bench.trial.ahead;
        at.z += ahead.z * bench.trial.ahead;
        at.y = floorUnder(at);
    }
    world::IObject* const object = made->createObject();
    if (!object)
        return false;
    object->setAbsoluteTransformation(placed(at, ahead));
    if (made->getClassID() == world::CID_EffectBundleTemplate)
        static_cast<world::EffectBundle*>(object)->overRideTimeToLive(true);    // a fire hangs on something in a match; alone it would go out after half a second
    object->init();
    object->handleMessage(static_cast<world::TemplateMessage>(0), 0, false);
    const Explodes here = { made, at, Vec3{ 0.0f, 1.0f, 0.0f }, false, 0, 0, at, Vec3{ 0.0f, 1.0f, 0.0f } };
    if (throwsUp() && bench.trial.speed <= 0.0f) explodes(here);
    bench.object = object->getWeakPtr();
    bench.from = at;
    bench.way = ahead;
    bench.gone = 0.0f;
    bench.since = 0.0f;
    return true;
}

} // anonymous namespace

std::string play(const Trial& trial)
{
    // What stands at a place of its own stays until openbf2.effects.stop; there is room for a few.
    if (trial.fixed && s_bench.on && s_bench.trial.fixed && s_placed.size() < 32)
    {
        s_placed.push_back(s_bench.object);
        s_bench = Bench();
    }
    else if (!trial.fixed || s_bench.on)
        stop();
    if (!gameLogic || !gameLogic->isServer())
        return "only in a match of this computer";
    if (!isEffect(world::objectTemplateManager ? world::objectTemplateManager->getTemplate(trial.effect) : 0))
        return "the mod has no effect of the name " + trial.effect;
    s_bench.trial = trial;
    if (!begin())
        return "the game made none of it";
    s_bench.on = true;
    return trial.effect;
}

std::string smoke(const std::string& round, const std::string& place)
{
    if (!gameLogic || !gameLogic->isServer())
        return "only in a match of this computer";
    if (!world::smoke::fillsRooms())
        return "the mod has no smoke that fills rooms: openbf2.smoke.volume 1";
    const world::IObjectTemplate* const made = world::objectTemplateManager ? world::objectTemplateManager->getTemplate(round) : 0;
    if (!made || made->getClassID() != world::CID_GenericProjectileTemplate)
        return "the mod has no round of the name " + round;
    world::smoke::Settings settings = static_cast<const world::GenericProjectileTemplate*>(made)->smoke;
    if (!settings.used())
        return round + " has no lines ObjectTemplate.smoke";
    settings.startDelay = 0.0f;
    Vec3 at = { 0.0f, 0.0f, 0.0f };
    float metres = 12.0f;
    if (std::sscanf(place.c_str(), "%f/%f/%f", &at.x, &at.y, &at.z) != 3)
    {
        std::sscanf(place.c_str(), "%f", &metres);
        Mat4  eye = Mat4::getIdentity();
        float reach = 0.0f;
        if (!world::objectManager)
            return "no match";
        world::objectManager->getCameraInfo(&eye, &reach, 0);
        const float flat = std::sqrt(eye.m[8] * eye.m[8] + eye.m[10] * eye.m[10]);
        at = Vec3{ eye.m[12] + (flat > 0.001f ? eye.m[8] / flat * metres : 0.0f), eye.m[13], eye.m[14] + (flat > 0.001f ? eye.m[10] / flat : 1.0f) * metres };
        at.y = floorUnder(at) + 0.05f;
    }
    world::smoke::burst(at, settings);
    char text[96];
    std::snprintf(text, sizeof(text), "%.2f/%.2f/%.2f", at.x, at.y, at.z);
    return text;
}

void stop()
{
    take(s_bench.object.get());
    s_bench = Bench();
    for (WeakPtr<world::IObject>& one : s_placed) take(one.get());
    s_placed.clear();
}

void frame(float seconds)
{
    settle(seconds);
    Bench& bench = s_bench;
    if (!bench.on || seconds <= 0.0f)
        return;
    bench.since += seconds;
    world::IObject* const object = bench.object.get();
    bool over = !object;
    if (object && bench.trial.speed > 0.0f)
    {
        bench.gone += bench.trial.speed * seconds;
        const Vec3 at = { bench.from.x + bench.way.x * bench.gone, bench.from.y + bench.way.y * bench.gone, bench.from.z + bench.way.z * bench.gone };
        object->setAbsoluteTransformation(placed(at, bench.way));
        over = bench.gone > kBehind + kFar;
    }
    if (bench.trial.every > 0.0f ? bench.since >= bench.trial.every : over)
    {
        take(object);
        bench.on = bench.trial.every > 0.0f && begin();
    }
}

void again()
{
    if (s_bench.trial.effect.empty())
        return;
    take(s_bench.object.get());
    s_bench.on = begin();
}

bool put(const std::string& effect, const Vec3& at, const Vec3& up)
{
    world::IObjectTemplate* const made = world::objectTemplateManager ? world::objectTemplateManager->getTemplate(effect) : 0;
    world::IObject* const object = isEffect(made) && world::objectManager ? made->createObject() : 0;
    if (!object)
        return false;
    const Vec3 flat = { std::fabs(up.y) > 0.9f ? 0.0f : -up.x * up.y, std::fabs(up.y) > 0.9f ? 0.0f : 1.0f, std::fabs(up.y) > 0.9f ? 1.0f : -up.z * up.y };
    Mat4 stands = Mat4::getIdentity();
    Vec3 right = { up.y * flat.z - up.z * flat.y, up.z * flat.x - up.x * flat.z, up.x * flat.y - up.y * flat.x };
    const float length = std::sqrt(right.x * right.x + right.y * right.y + right.z * right.z);
    if (length > 0.001f)
    {
        right.x /= length; right.y /= length; right.z /= length;
        stands.m[0] = right.x; stands.m[1] = right.y; stands.m[2] = right.z;
        stands.m[4] = up.x; stands.m[5] = up.y; stands.m[6] = up.z;
        stands.m[8] = right.y * up.z - right.z * up.y; stands.m[9] = right.z * up.x - right.x * up.z; stands.m[10] = right.x * up.y - right.y * up.x;
    }
    stands.m[12] = at.x; stands.m[13] = at.y; stands.m[14] = at.z;
    object->setAbsoluteTransformation(stands);
    object->init();
    object->handleMessage(static_cast<world::TemplateMessage>(0), 0, false);
    return true;
}

#else

std::string play(const Trial&) { return std::string(); }
void stop() {}
void again() {}
bool put(const std::string&, const Vec3&, const Vec3&) { return false; }
void frame(float) {}

#endif

} // namespace effects
} // namespace hfe
} // namespace dice
