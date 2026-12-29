// [CHOSEN, not recovered] See EffectRounds.h.
#include "EffectRounds.h"

#include "EffectBench.h"
#include "EffectEngine.h"
#include "EffectStore.h"
#include "TracerLights.h"

#include "../Objects/IObjectTemplate.h"

#if !DEDICATED

#include "../Functions/FunctionEngine.h"
#include "../Functions/ModLog.h"

#include "../../Core/Ids.h"
#include "../../Core/WeakPtr.h"
#include "../../Geom/DecalSystem/DecalObjectAccess.h"
#include "../../Math/Mat4.h"
#include "../../Math/Plane3.h"
#include "../../Scene/Object/ObjectManager.h"
#include "../../Scene/Object/ObjectPredicator.h"
#include "../../Scene/Object/ObjectTypes/Base/ObjectTemplateManager.h"
#include "../IGameLogic.h"
#include "../Objects/Fx/DecalTemplate.h"
#include "../Objects/Fx/EffectBundle.h"
#include "../Objects/Fx/EffectBundleTemplate.h"
#include "../Objects/Projectiles/GenericProjectileTemplate.h"
#include "../Objects/IObject.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <set>
#include <vector>

#endif

namespace dice {
namespace hfe {
namespace effects {

bool hasTracer(const world::IObjectTemplate* round)
{
    const Tracer* const tracer = round ? tracerOf(round->getName()) : 0;
    return tracer && (!tracer->effect.empty() || tracer->shines());
}

#if !DEDICATED

namespace {

const std::size_t kMostRounds = 256;            // tracers with an effect in the air

struct Flying
{
    WeakPtr<world::IObject> round, part;
    Vec3                    from;
    float                   visibleFrom, burns, since;
    enum { Dark, Shines, Out } is;
    bool                    light;              // TracerLights.h shows it in the place of its mesh
};
std::vector<Flying> s_flying;

// What the mod says about the tracer of this round: with its own lines, then with those of the tracerTemplate that it names. False: nothing.
bool saidOf(const world::IObjectTemplate* round, Tracer& all)
{
    if (!round)
        return false;
    const Tracer* const own = tracerOf(round->getName());
    const std::string&  named = static_cast<const world::GenericProjectileTemplate*>(round)->getTracerTemplateName();
    const Tracer* const its = named.empty() ? 0 : tracerOf(named);
    if (own) all = *own;
    if (its) all.addFrom(*its);
    if (own || its) all.sized(static_cast<const world::GenericProjectileTemplate*>(round)->m_tracerSizeModifier);
    return own || its;
}

float apart(const Vec3& a, const Vec3& b)
{
    const float x = a.x - b.x, y = a.y - b.y, z = a.z - b.z;
    return std::sqrt(x * x + y * y + z * z);
}

void play(const WeakPtr<world::IObject>& part, bool on)
{
    if (world::IObject* const there = const_cast<WeakPtr<world::IObject>&>(part).get())
        there->handleMessage(static_cast<world::TemplateMessage>(on ? 64 : 65), 0, false);
}

void show(world::IObject& tracer, bool seen)
{
    if (seen) tracer.updateFlags(world::IObject::OFIsVisible, 0u);
    else tracer.updateFlags(0u, world::IObject::OFIsVisible);
}

// Whatever a line from an effect strikes, but not what carries that effect.
class NotIts final : public world::ObjectPredicator
{
public:
    explicit NotIts(const world::IObject* its) : m_its(its) {}
    virtual bool predicate(world::IObject* object)
    {
        const world::IObject* const whole = object ? world::getRootParent(object) : 0;
        return whole && whole != m_its;
    }
    virtual unsigned int getFlags() const { return 0; }
    virtual bool         performCulling(world::IObject*) { return true; }

private:
    const world::IObject* m_its;
};

} // anonymous namespace

float freeWay(const Vec3& from, const Vec3& way, const world::IObject* its, world::IObject** hit, Vec3* faces)
{
    const float whole = std::sqrt(way.x * way.x + way.y * way.y + way.z * way.z);
    if (!world::objectManager || !(whole > 0.001f))
        return 1.0f;
    world::IObject* object = 0;
    Vec3 point = from, normal = { 0.0f, 1.0f, 0.0f };
    int part = 0;
    NotIts others(its ? world::getRootParent(its) : 0);
    if (!world::objectManager->intersectLine(object, point, normal, part, from, way, &others, true, false, true, false, 0u))
        return 1.0f;
    if (hit) *hit = object;
    if (faces) *faces = normal;
    return (std::min)(apart(from, point) / whole, 1.0f);
}

void landed(const world::IObject& round)
{
    tracerlights::ends(round);
    for (std::size_t i = 0; i < s_flying.size(); ++i)
        if (s_flying[i].round.get() == &round)
        {
            play(s_flying[i].part, false);
            show(const_cast<world::IObject&>(round), true);
            s_flying[i] = s_flying.back();
            s_flying.pop_back();
            return;
        }
}

void traced(world::IObject& tracer, world::IObject& weapon)
{
    Tracer said;
    if (!saidOf(tracer.getTemplate(), said) || s_flying.size() >= kMostRounds)
        return;
    const Tracer* const lines = &said;
    landed(tracer);
    const bool light = lines->shines() && tracerlights::drawn();
    if (light) tracerlights::begins(tracer, weapon, *lines);
    Flying one = { tracer.getWeakPtr(), WeakPtr<world::IObject>(), tracer.getAbsolutePosition(), lines->visibleFrom, lines->burns, 0.0f, lines->visibleFrom > 0.0f ? Flying::Dark : Flying::Shines, light };
    world::IObjectTemplate* const made = lines->effect.empty() || !world::objectTemplateManager ? 0 : world::objectTemplateManager->getTemplate(lines->effect);
    world::IObject* before = made ? tracer.getChild() : 0;                  // a round that has flown as a tracer already has its effect
    while (before && before->getTemplate() != made) before = before->getSibling();
    if (before)
        one.part = before->getWeakPtr();
    else if (world::IObject* const object = made && made->getClassID() == world::CID_EffectBundleTemplate ? made->createObject() : 0)
    {
        world::EffectBundle* const part = static_cast<world::EffectBundle*>(object);
        part->overRideTimeToLive(true);         // it lasts as long as the tracer has it
        part->holdBack();
        tracer.addChild(object);
        object->setRelativeTransformation(Mat4::getIdentity());
        object->init();
        one.part = object->getWeakPtr();
    }
    if (one.is == Flying::Dark || light) show(tracer, false);
    if (one.is != Flying::Dark) play(one.part, true);
    s_flying.push_back(one);
}

void rounds(float seconds)
{
    tracerlights::frame(seconds);
    for (std::size_t i = 0; i < s_flying.size(); )
    {
        Flying& one = s_flying[i];
        world::IObject* const tracer = one.round.get();
        if (!tracer)
        {
            one = s_flying.back();
            s_flying.pop_back();
            continue;
        }
        ++i;
        if (one.is == Flying::Out)              // it stays until it has landed: the game flies the same one again, and it is to be seen then
            continue;
        one.since += seconds;
        if (one.is == Flying::Dark && apart(tracer->getAbsolutePosition(), one.from) >= one.visibleFrom)
        {
            if (!one.light) show(*tracer, true);
            play(one.part, true);
            one.is = Flying::Shines;
        }
        if (one.burns > 0.0f && one.since >= one.burns)
        {
            show(*tracer, false);
            play(one.part, false);
            one.is = Flying::Out;
        }
    }
}

void struck(const world::IObject& tracer, const world::IObject* what, const Vec3& at, const Vec3& normal, const Vec3& way)
{
    const bool flesh = what && what->getTemplate() && what->getTemplate()->getClassID() == world::CID_SoldierTemplate;
    const Vec3 none = { 0.0f, 0.0f, 0.0f };
    tracerlights::strikes(tracer, at, flesh ? none : normal, way);
    Tracer said;
    const Tracer* const lines = !flesh && saidOf(tracer.getTemplate(), said) ? &said : 0;
    if (!lines || lines->ricochet.empty() || !(lines->chance > 0.0f))
        return;
    const float length = std::sqrt(way.x * way.x + way.y * way.y + way.z * way.z), into = way.x * normal.x + way.y * normal.y + way.z * normal.z;
    if (!(length > 0.0001f) || into >= 0.0f || -into / length > std::sin(lines->angle * 0.017453293f) || static_cast<float>(std::rand()) >= lines->chance * (static_cast<float>(RAND_MAX) + 1.0f))
        return;
    const Vec3 off = { (way.x - 2.0f * into * normal.x) / length, (way.y - 2.0f * into * normal.y) / length, (way.z - 2.0f * into * normal.z) / length };
    put(lines->ricochet, at, off);
}

void leaves(world::EffectBundle& effect)
{
    const Marked* const mark = effect.getTemplate() ? markOf(effect.getTemplate()->getName()) : 0;
    if (!mark || !world::objectTemplateManager || !gameLogic)
        return;
    world::IObjectTemplate* const made = world::objectTemplateManager->getTemplate(mark->decal);
    if (!made || made->getClassID() != world::CID_DecalTemplate || !static_cast<world::DecalTemplate*>(made)->m_decal)
    {
        static std::set<std::string> told;
        if (told.insert(mark->decal).second)
            modlog::wrong("ObjectTemplate.fx.mark %s: there is no Decal of that name", mark->decal.c_str());
        return;
    }
    const Mat4& stands = effect.getAbsoluteTransformation();
    const Vec3 up = { stands.m[4], stands.m[5], stands.m[6] }, at = effect.getAbsolutePosition();
    const Vec3 from = { at.x + up.x, at.y + up.y, at.z + up.z }, down = { -3.0f * up.x, -3.0f * up.y, -3.0f * up.z };
    world::IObject* hit = 0;
    Vec3 faces = { 0.0f, 1.0f, 0.0f };
    const float free = freeWay(from, down, &effect, &hit, &faces);
    if (free >= 1.0f || hit || !gameLogic->getGroundDecalObject())      // on the ground alone: a decal on a thing needs the face that was struck
        return;
    Mat4 lies = Mat4::getIdentity();                                    // upright along what the ground faces, turned by chance
    const float turn = 6.2831853f * static_cast<float>(std::rand()) / static_cast<float>(RAND_MAX);
    Vec3 ahead = { std::sin(turn), 0.0f, std::cos(turn) };
    const float along = ahead.x * faces.x + ahead.y * faces.y + ahead.z * faces.z;
    ahead = Vec3{ ahead.x - along * faces.x, ahead.y - along * faces.y, ahead.z - along * faces.z };
    const float length = std::sqrt(ahead.x * ahead.x + ahead.y * ahead.y + ahead.z * ahead.z);
    if (!(length > 0.001f))
        return;
    ahead = Vec3{ ahead.x / length, ahead.y / length, ahead.z / length };
    const Vec3 right = { faces.y * ahead.z - faces.z * ahead.y, faces.z * ahead.x - faces.x * ahead.z, faces.x * ahead.y - faces.y * ahead.x };
    const Vec3 rows[3] = { right, faces, ahead };
    for (int r = 0; r < 3; ++r)
    {
        lies.m[4 * r] = rows[r].x;
        lies.m[4 * r + 1] = rows[r].y;
        lies.m[4 * r + 2] = rows[r].z;
    }
    lies.m[12] = from.x + down.x * free;
    lies.m[13] = from.y + down.y * free;
    lies.m[14] = from.z + down.z * free;
    float times = mark->times;                                          // fx.scale of the effect, and of those that it is a part of
    for (const world::IObject* over = &effect; over; over = over->getParent())
        if (over->getTemplate()) times *= scaleOf(over->getTemplate()->getName());
    geom::decal_object::add(gameLogic->getGroundDecalObject(), &lies, static_cast<world::DecalTemplate*>(made)->m_decal, times, 0, 0);
}

// fx.walls: how much of the way from where an effect begins to a part of it, which lies at `offset` in it, that part may have. 1, or less where a ceiling or a wall is between the two: it would be on
// the other side. Then it stays an arm's length before that.
float partOfWay(world::EffectBundle& effect, const float* offset)
{
    const Mat4& lies = effect.getAbsoluteTransformation();
    Vec3 way = { 0.0f, 0.0f, 0.0f }, from = { lies.m[12], lies.m[13], lies.m[14] };
    for (int k = 0; k < 3; ++k) (&way.x)[k] = offset[0] * lies.m[k] + offset[1] * lies.m[4 + k] + offset[2] * lies.m[8 + k];
    const float whole = std::sqrt(way.x * way.x + way.y * way.y + way.z * way.z);
    if (!(whole > 0.25f))
        return 1.0f;
    const float before = 0.12f, beyond = 0.4f, far_ = whole + beyond - before;           // what bursts on a floor is as often as not a finger's breadth below it
    for (int k = 0; k < 3; ++k)
    {
        (&way.x)[k] /= whole;
        (&from.x)[k] += before * (&way.x)[k];
        (&way.x)[k] *= far_;
    }
    const float free = freeWay(from, way, &effect);
    return free >= 1.0f ? 1.0f : (std::max)((before + free * far_ - beyond) / whole, 0.0f);
}

bool shinesOf(const std::string& named, Tracer& all)
{
    const world::IObjectTemplate* const made = world::objectTemplateManager ? world::objectTemplateManager->getTemplate(named) : 0;
    if (made && made->getClassID() == world::CID_GenericProjectileTemplate)
        return saidOf(made, all) && all.shines();
    const Tracer* const said = tracerOf(named);
    if (said) all = *said;
    return said && said->shines();
}

bool floorUnder(world::EffectBundle& effect, Plane3& floor)
{
    // Also in a mod without a line of ours: docs/retail-fixes.md, "What an effect throws goes through the ground". OPENBF2_EFFECTS_2005=1, for tests: ParticleSight.inl.
    static const bool asIn2005 = [] { const char* const word = std::getenv("OPENBF2_EFFECTS_2005"); return word && *word == '1'; }();
    if (asIn2005 || !effect.bounces())                                      // a flash of a muzzle asks for no floor
        return false;
    const Vec3& at = effect.getAbsolutePosition();
    const Vec3 from = { at.x, at.y + 0.3f, at.z }, down = { 0.0f, -60.0f, 0.0f };
    Vec3 faces = { 0.0f, 1.0f, 0.0f };
    const float free = freeWay(from, down, &effect, 0, &faces);
    if (free >= 1.0f || !(faces.y > 0.1f))
        return false;
    floor.normal = faces;
    floor.d = -(faces.x * from.x + faces.y * (from.y + down.y * free) + faces.z * from.z);
    return true;
}

void roundsGone()
{
    s_flying.clear();
    tracerlights::gone();
}

#endif

} // namespace effects
} // namespace hfe
} // namespace dice
