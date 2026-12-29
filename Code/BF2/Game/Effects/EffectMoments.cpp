// [CHOSEN, not recovered] See EffectMoments.h.
#include "EffectMoments.h"

#if !DEDICATED

#include "EffectEngine.h"
#include "EffectStore.h"

#include "../Kits/KitEngine.h"
#include "../Kits/WeaponRays.h"
#include "../Kits/WeaponVariants.h"

#include "../../Core/Ids.h"
#include "../../Core/WeakPtr.h"
#include "../../Math/Mat4.h"
#include "../../Scene/Object/ObjectManager.h"
#include "../../Scene/Object/ObjectTypes/Base/ObjectTemplateManager.h"
#include "../../Scene/Object/PlayerManager.h"
#include "../Objects/ObjectLayoutAccess.h"
#include "../Objects/Fx/EffectBundle.h"
#include "../Objects/Fx/EffectBundleTemplate.h"
#include "../Objects/Game/EngineBase.h"
#include "../Objects/GameLogicComp/ArmorGLComp.h"
#include "../Objects/IObject.h"
#include "../Objects/IObjectTemplate.h"
#include "../Objects/IPlayer.h"
#include "../Objects/Weapons/GenericFireArm.h"

#include <algorithm>
#include <cmath>
#include <unordered_map>
#include <vector>

namespace dice {
namespace hfe {
namespace effects {

namespace {

const std::size_t kMostGuns = 128;              // that have fired near by and are still there
const float       kFar = 120.0f;                // metres: the smoke of a barrel further away than that is a point

struct Gun
{
    WeakPtr<world::IObject>               weapon;
    float                                 heat = 0.0f;          // 1: hot
    bool                                  hot = false;
    std::vector<WeakPtr<world::IObject> > parts;                // of each moment of its template, in their order; made when first needed
    std::vector<char>                     lasts;                // those that play while it is in somebody's hands
    unsigned                              held = 0;             // the picture in which it was
};
std::unordered_map<const world::IObject*, Gun> s_guns;

struct Known { Habits habits; unsigned version = 0; bool lasts = false; };
std::unordered_map<const world::IObjectTemplate*, Known> s_known;       // which weapons have such lines at all is asked at each shot
unsigned s_picture = 0;
std::unordered_map<const world::IObject*, WeakPtr<world::IObject> > s_engines;      // of vehicles whose effects go by it
int      s_anyLasts = -1;                       // does anything hang on weapons in this mod that plays while they are held? -1: not asked yet on this level

// Its own lines, and what hangs on it: a weapon with accessories has a template of its own.
const Known& knownOf(const world::IObjectTemplate* made)
{
    Known& known = s_known[made];
    const unsigned version = habitsVersion();
    if (known.version == version)
        return known;
    known = Known();
    known.version = version;
    if (const Habits* const said = habits(made->getName()))
        known.habits = *said;
    const kits::What what = kits::whatIs(made);
    for (const kits::Hung& hung : kits::hungWith(kits::rack(), what.weapon, what.with, what.mesh))
    {
        static const Moment::When kWhens[] = { Moment::On, Moment::Always, Moment::Fire, Moment::Hot };
        const Moment moment = { kWhens[hung.when], hung.effect, true, { static_cast<float>(hung.from[0]), static_cast<float>(hung.from[1]), static_cast<float>(hung.from[2]) } };
        known.habits.moments.push_back(moment);
        known.lasts = known.lasts || hung.when == kits::Hung::On || hung.when == kits::Hung::Always;
    }
    return known;
}

const Habits* habitsOf(const world::IObject& weapon)
{
    const Known* const known = weapon.getTemplate() ? &knownOf(weapon.getTemplate()) : 0;
    return known && !known->habits.moments.empty() ? &known->habits : 0;
}

bool seenByHolder(const world::IObject& weapon)
{
    const world::IPlayer* const here = world::playerManager ? world::playerManager->getLocalHumanPlayer() : 0;
    return here && here->hasFirstPersonView() && here->getVehicle() && world::getRootParent(here->getVehicle()) == world::getRootParent(&weapon);
}

world::IObject* engineIn(world::IObject& object)
{
    for (world::IObject* child = object.getChild(); child; child = child->getSibling())
    {
        if (child->getTemplate() && child->getTemplate()->getClassID() == world::CID_EngineTemplate)
            return child;
        if (world::IObject* const within = engineIn(*child))
            return within;
    }
    return 0;
}

bool isBundle(const world::IObject* object)
{
    return object && object->getTemplate() && object->getTemplate()->getClassID() == world::CID_EffectBundleTemplate;
}

bool endsWith(const std::string& name, const char* end)
{
    const std::string last(end);
    if (name.size() < last.size())
        return false;
    for (std::size_t i = 0; i < last.size(); ++i)
        if ((name[name.size() - last.size() + i] | 32) != (last[i] | 32)) return false;
    return true;
}

// Where its fire comes out: that of the muzzle effect that it has for this view, those of first person and of the others being two in many mods.
Mat4 muzzleOf(const world::IObject& weapon)
{
    const bool own = seenByHolder(weapon);
    const world::IObject* first = 0;
    for (const world::IObject* child = weapon.getChild(); child; child = child->getSibling())
    {
        if (!isBundle(child))
            continue;
        const std::string& name = child->getTemplate()->getName();
        if (endsWith(name, own ? "_1p" : "_3p"))
            return child->getRelativeTransformation();
        if (!first && !endsWith(name, own ? "_3p" : "_1p"))
            first = child;
    }
    return first ? first->getRelativeTransformation() : Mat4::getIdentity();
}

world::EffectBundle* partOf(Gun& gun, world::IObject& weapon, const Habits& habits, std::size_t which)
{
    if (gun.parts.size() < habits.moments.size())
        gun.parts.resize(habits.moments.size());
    if (world::IObject* const there = gun.parts[which].get())
        return static_cast<world::EffectBundle*>(there);
    const Moment& moment = habits.moments[which];
    world::IObjectTemplate* const made = world::objectTemplateManager ? world::objectTemplateManager->getTemplate(moment.effect) : 0;
    world::IObject* const object = made && made->getClassID() == world::CID_EffectBundleTemplate ? made->createObject() : 0;
    if (!object)
        return 0;
    Mat4 place = muzzleOf(weapon);
    if (moment.placed)
    {
        Vec3 away = { 0.0f, 0.0f, 0.0f };       // others see the weapon elsewhere than he does
        if (!seenByHolder(weapon))
            kits::othersAway(weapon, away);
        place = Mat4::getIdentity();
        place.m[12] = moment.at[0] + away.x;
        place.m[13] = moment.at[1] + away.y;
        place.m[14] = moment.at[2] + away.z;
    }
    world::EffectBundle* const part = static_cast<world::EffectBundle*>(object);
    part->overRideTimeToLive(true);             // it lasts as long as the weapon has it
    part->holdBack();                           // a shot begins what the weapon has in its files, not this one
    weapon.addChild(object);
    object->setRelativeTransformation(place);
    object->init();
    gun.parts[which] = object->getWeakPtr();
    return part;
}

void play(world::EffectBundle* part, bool on) { if (part) part->handleMessage(static_cast<world::TemplateMessage>(on ? 64 : 65), 0, false); }

// What plays for as long as somebody holds the weapon: always, or while lasers and lamps are on.
void held()
{
    if (s_anyLasts < 0)
    {
        const kits::Rack& all = kits::rack();
        const auto lasts = [](const std::vector<kits::Hung>& hung) {
            return std::any_of(hung.begin(), hung.end(), [](const kits::Hung& one) { return one.when == kits::Hung::On || one.when == kits::Hung::Always; }); };
        s_anyLasts = 0;
        for (const auto& one : all.hung) s_anyLasts = lasts(one.second) ? 1 : s_anyLasts;
        for (const kits::Accessory& one : all.accessories) s_anyLasts = lasts(one.hung) ? 1 : s_anyLasts;
    }
    if (s_anyLasts == 0 || !world::playerManager)
        return;
    ++s_picture;
    for (world::IPlayer* const player : world::playerManager->getPlayers())
    {
        bool on = false;
        world::IObject* const weapon = player ? kits::weaponrays::inHands(*player, on) : 0;
        if (!weapon || !knownOf(weapon->getTemplate()).lasts || (!s_guns.count(weapon) && s_guns.size() >= kMostGuns))
            continue;
        const Habits& habits = knownOf(weapon->getTemplate()).habits;
        Gun& gun = s_guns[weapon];
        if (gun.weapon.get() != weapon)
        {
            gun = Gun();
            gun.weapon = weapon->getWeakPtr();
        }
        gun.held = s_picture;
        gun.lasts.resize(habits.moments.size(), 0);
        for (std::size_t i = 0; i < habits.moments.size(); ++i)
        {
            const Moment::When when = habits.moments[i].when;
            const char wanted = when == Moment::Always || (when == Moment::On && on) ? 1 : 0;
            if (gun.lasts[i] != wanted)
                play(partOf(gun, *weapon, habits, i), wanted != 0);
            gun.lasts[i] = wanted;
        }
    }
    for (std::pair<const world::IObject* const, Gun>& one : s_guns)     // put away
        if (one.second.held != s_picture)
            for (std::size_t i = 0; i < one.second.lasts.size(); ++i)
            {
                if (one.second.lasts[i] && one.second.weapon.get() && i < one.second.parts.size())
                    play(static_cast<world::EffectBundle*>(one.second.parts[i].get()), false);
                one.second.lasts[i] = 0;
            }
}

} // anonymous namespace

Vec3 muzzleAt(const world::IObject& weapon)
{
    const Mat4  in = muzzleOf(weapon);
    const Mat4& at = weapon.getVisualAbsoluteTransformation();
    return Vec3{ in.m[12] * at.m[0] + in.m[13] * at.m[4] + in.m[14] * at.m[8] + at.m[12],
                 in.m[12] * at.m[1] + in.m[13] * at.m[5] + in.m[14] * at.m[9] + at.m[13],
                 in.m[12] * at.m[2] + in.m[13] * at.m[6] + in.m[14] * at.m[10] + at.m[14] };
}

float measured(const world::IObject& effect, EffectLines::Driver by)
{
    typedef world::object_detail::LayoutAccess L;
    if (by == EffectLines::ByHeat || by == EffectLines::ByAmmo)
    {
        for (const world::IObject* over = effect.getParent(); over; over = over->getParent())
        {
            if (!over->getTemplate() || over->getTemplate()->getClassID() != world::CID_GenericFireArmTemplate)
                continue;
            if (by == EffectLines::ByHeat)
            {
                const std::unordered_map<const world::IObject*, Gun>::const_iterator gun = s_guns.find(over);
                return gun == s_guns.end() ? 0.0f : (std::min)(gun->second.heat, 1.0f);
            }
            world::GenericFireArm* const weapon = const_cast<world::GenericFireArm*>(static_cast<const world::GenericFireArm*>(over));
            const int holds = weapon->getMagSize();
            return holds > 0 ? (std::min)((std::max)(static_cast<float>(weapon->getAmmoInMag(0)) / static_cast<float>(holds), 0.0f), 1.0f) : 0.0f;
        }
        return 0.0f;
    }
    world::IObject* const whole = world::getRootParent(const_cast<world::IObject*>(&effect));
    if (!whole || whole == &effect)
        return 0.0f;
    if (by == EffectLines::ByDamage)
    {
        world::IArmorGLComp* const armour = static_cast<world::IArmorGLComp*>(L::armorComponent(whole));
        return armour && armour->getMaxHitPoints() > 0.0f ? (std::min)((std::max)(1.0f - armour->getHitPoints() / armour->getMaxHitPoints(), 0.0f), 1.0f) : 0.0f;
    }
    WeakPtr<world::IObject>& known = s_engines[whole];
    if (!known.get())
        if (world::IObject* const found = engineIn(*whole)) known = found->getWeakPtr();
    world::EngineBase* const engine = known.get() ? static_cast<world::EngineBase*>(known.get()) : 0;
    return engine && engine->requested() ? (std::min)(0.25f + 0.75f * engine->getEngineIntensity(), 1.0f) : 0.0f;      // a quarter: it runs and does nothing
}

void fired(world::IObject& weapon)
{
    static const Habits s_plain;                // it plays nothing, but something asks how hot it is
    const Habits* habits = habitsOf(weapon);
    if (!habits && anyHeat()) habits = &s_plain;
    if (!habits)
        return;
    if (!s_guns.count(&weapon))
    {
        if (s_guns.size() >= kMostGuns)
            return;
        Mat4 eye = Mat4::getIdentity();
        float reach = 0.0f;
        world::objectManager->getCameraInfo(&eye, &reach, 0);
        const Vec3& at = weapon.getAbsolutePosition();
        const float x = at.x - eye.m[12], y = at.y - eye.m[13], z = at.z - eye.m[14];
        if (x * x + y * y + z * z > kFar * kFar)
            return;
    }
    Gun& gun = s_guns[&weapon];
    if (gun.weapon.get() != &weapon)
    {
        gun = Gun();
        gun.weapon = weapon.getWeakPtr();
    }
    gun.heat = (std::min)(gun.heat + 1.0f / static_cast<float>((std::max)(habits->shots, 1)), 1.6f);
    for (std::size_t i = 0; i < habits->moments.size(); ++i)
        if (habits->moments[i].when == Moment::Fire || (habits->moments[i].when == Moment::Hot && gun.heat >= 1.0f && !gun.hot))
            play(partOf(gun, weapon, *habits, i), true);
    gun.hot = gun.hot || gun.heat >= 1.0f;
}

void moments(float seconds)
{
    held();
    for (std::unordered_map<const world::IObject*, Gun>::iterator i = s_guns.begin(); i != s_guns.end(); )
    {
        Gun& gun = i->second;
        world::IObject* const weapon = gun.weapon.get();
        const Habits* const habits = weapon ? habitsOf(*weapon) : 0;
        const bool counts = habits || (weapon && anyHeat());
        gun.heat -= counts ? seconds / (std::max)(habits ? habits->cools : 8.0f, 0.1f) : gun.heat;
        if (gun.hot && gun.heat < 0.25f)
        {
            for (std::size_t k = 0; habits && k < habits->moments.size() && k < gun.parts.size(); ++k)
                if (habits->moments[k].when == Moment::Hot) play(static_cast<world::EffectBundle*>(gun.parts[k].get()), false);
            gun.hot = false;
        }
        gun.heat = (std::max)(gun.heat, 0.0f);
        i = weapon && counts ? std::next(i) : s_guns.erase(i);      // its parts belong to the weapon, and go with it
    }
}

void momentsGone()
{
    s_guns.clear();
    s_engines.clear();
    s_known.clear();
    s_anyLasts = -1;
}

} // namespace effects
} // namespace hfe
} // namespace dice

#endif // !DEDICATED
