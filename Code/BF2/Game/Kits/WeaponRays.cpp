// [CHOSEN, not recovered] See WeaponRays.h.
#include "WeaponRays.h"

#include "KitContents.h"
#include "KitEngine.h"
#include "WeaponVariants.h"
#include "../GameServer/GameServer.h"
#include "../Objects/Game/Kit.h"
#include "../Objects/Game/Soldier.h"
#include "../Objects/IObject.h"
#include "../Objects/IObjectTemplate.h"
#include "../Objects/IPlayer.h"
#include "../Vision/VisionEngine.h"
#include "../../Core/Ids.h"
#include "../../Scene/Object/ObjectManager.h"
#include "../../Scene/Object/PlayerManager.h"
#if !DEDICATED
#include "RayMath.h"
#include "../IEventListener.h"
#include "../Objects/ICameraObject.h"
#include "../Objects/Visual/LightSource.h"
#include "../Objects/Visual/LightSourceTemplate.h"
#include "../Objects/Weapons/GenericFireArm.h"
#include "../../Core/EventManager.h"
#include "../../Core/WeakPtr.h"
#include "../../IO/Console/Console.h"
#include "../../IO/Input/ControlMap.h"
#include "../../IO/Input/ControlMapManager.h"
#include "../../IO/Input/Input.h"
#include "../../RendMisc/WeaponMarks.h"
#include "../../Scene/Object/ObjectPredicator.h"
#include "../../Scene/Object/ObjectTypes/Base/ObjectTemplateManager.h"
#endif

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <map>
#include <vector>

namespace dice {
namespace hfe {

#if !DEDICATED
namespace io { extern IBase* controlMapManager; }       // Core/Globals.cpp
#endif

namespace kits {

GameServer* server();                           // KitEngine.cpp

namespace weaponrays {

namespace {

std::map<const world::IObjectTemplate*, std::vector<Ray> > s_rays;     // of the weapons that somebody had in hand

// Of a weapon as it is in the hands of a soldier, in the space of its mesh.
const std::vector<Ray>& raysOf(const world::IObjectTemplate* weapon)
{
    auto known = s_rays.find(weapon);
    if (known == s_rays.end())
    {
        const What what = whatIs(weapon);
        known = s_rays.insert(std::make_pair(weapon, raysWith(rack(), what.weapon, what.with, what.mesh))).first;
    }
    return known->second;
}

world::Soldier* soldierOf(const world::IPlayer& player)
{
    world::IObject* const body = player.getIsAlive() ? player.getVehicle() : 0;
    return body && body->getTemplate() && body->getTemplate()->getClassID() == world::CID_SoldierTemplate ? static_cast<world::Soldier*>(body) : 0;
}

world::IObject* weaponOf(const world::Soldier& soldier)
{
    world::IObject* const weapon = soldier.getPose() != world::SoldierPose_Swim ? soldier.getActiveWeapon(0) : 0;
    return weapon && weapon->getTemplate() ? weapon : 0;
}

bool byKey(const std::vector<Hung>& hung)
{
    return std::any_of(hung.begin(), hung.end(), [](const Hung& one) { return one.when == Hung::On; });
}

// Is there anything on it that the key turns on?
bool hasKey(const world::IObjectTemplate* weapon)
{
    if (!raysOf(weapon).empty())
        return true;
    const What what = whatIs(weapon);
    return byKey(hungWith(rack(), what.weapon, what.with, what.mesh));
}

// Does anything shine in this mod at all?
bool any()
{
    const Rack& all = rack();
    if (!all.rays.empty())
        return true;
    for (const auto& one : all.hung)
        if (byKey(one.second))
            return true;
    for (const Accessory& one : all.accessories)
        if (!one.rays.empty() || byKey(one.hung))
            return true;
    return false;
}

} // anonymous namespace

void pressed(world::IPlayer& player)
{
    world::Soldier* const soldier = soldierOf(player);
    const world::IObject* const weapon = soldier ? weaponOf(*soldier) : 0;
    world::Kit* const kit = weapon && hasKey(weapon->getTemplate()) ? soldier->getKit() : 0;
    if (!kit)
        return;
    setShines(kit, !shines(kit));
    if (GameServer* const here = server())
        here->tellKit(kit);
}

world::IObject* inHands(world::IPlayer& player, bool& on)
{
    world::Soldier* const soldier = soldierOf(player);
    on = soldier && shines(soldier->getKit());
    return soldier ? weaponOf(*soldier) : 0;
}

bool shining(world::IPlayer& player, bool infrared)
{
    world::Soldier* const soldier = soldierOf(player);
    const world::IObject* const weapon = soldier && shines(soldier->getKit()) ? weaponOf(*soldier) : 0;
    if (weapon)
        for (const Ray& ray : raysOf(weapon->getTemplate()))
            if (ray.infrared == infrared)
                return true;
    return false;
}

#if !DEDICATED
namespace {

using raymath::Rest;

const float kFar = 350.0f;                      // metres: what shines further away than that is a point nobody sees
const std::size_t kMostLamps = 6;               // that light up what is around them; each costs as much as a muzzle flash that does not end
const std::size_t kMostAsked = 3;               // soldiers in one picture: RayMath.h, goodFor
const char* const kLampName = "openbf2_lamp";

// What was found when it was last asked how far somebody's rays go. Where they come from and point to is looked at in each picture.
struct Other
{
    float reach[kMostRays];                     // to what the ray falls on; negative: on nothing
    Vec3  place[kMostRays], faces[kMostRays];   // where that is, and where it faces to
    bool  dot[kMostRays], source[kMostRays];    // not hidden from the camera
    const world::IObjectTemplate* weapon;
    float asked;                                // State::now
};

// One of the others in this picture.
struct Someone
{
    const world::Soldier*   soldier;
    const world::IObject*   weapon;
    const std::vector<Ray>* rays;
    Other*                  known;
    Vec3                    way, away;          // where he shoots to; from his hands to where others see his weapon
    float                   apart, waits;       // metres to the camera; RayMath.h, nextOnes
    bool                    fresh;              // `known` can be shown
};

struct State
{
    std::vector<WeaponMark>               marks;
    std::map<int, Other>                  others;
    std::vector<Someone>                  some;         // of this picture alone
    std::vector<WeakPtr<world::IObject> > lamps;
    const world::IObject*                 body;         // what the player of this computer is, or sits in; of this picture alone
    const world::IObjectTemplate*         weapon;
    Rest                                  rests[2];     // from the hip, and while he aims
    std::string                           off;          // the script that ends what he sees through his sight now
    float                                 now;          // seconds, since the level began
    int                                   any, views;   // does anything shine in this mod, has a sight scripts of its own? -1: not asked yet on this level
    bool                                  listens;
    bool                                  goggles;      // he sees infrared light in this picture
    std::vector<vision::Shining>          beacons;
} s = { std::vector<WeaponMark>(), std::map<int, Other>(), std::vector<Someone>(), std::vector<WeakPtr<world::IObject> >(), 0, 0, { Rest(), Rest() }, std::string(), 0.0f, -1, -1, false };

Vec3  at(const Vec3& from, const Vec3& way, float metres) { return Vec3{ from.x + way.x * metres, from.y + way.y * metres, from.z + way.z * metres }; }
float dot(const Vec3& a, const Vec3& b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
Vec3  row(const Mat4& m, int i) { return Vec3{ m.m[4 * i], m.m[4 * i + 1], m.m[4 * i + 2] }; }
Vec3  between(const Vec3& from, const Vec3& to, float& length)
{
    const Vec3 way = { to.x - from.x, to.y - from.y, to.z - from.z };
    length = std::sqrt(dot(way, way));
    return length > 1.0e-4f ? Vec3{ way.x / length, way.y / length, way.z / length } : Vec3{ 0.0f, 0.0f, 1.0f };
}
Vec3 placeIn(const Mat4& m, const double (&own)[3], const Vec3& away)
{
    const float x = static_cast<float>(own[0]) + away.x, y = static_cast<float>(own[1]) + away.y, z = static_cast<float>(own[2]) + away.z;
    return Vec3{ m.m[12] + x * m.m[0] + y * m.m[4] + z * m.m[8], m.m[13] + x * m.m[1] + y * m.m[5] + z * m.m[9], m.m[14] + x * m.m[2] + y * m.m[6] + z * m.m[10] };
}

// Whatever stops a bullet stops light as well, but for the soldier who holds the lamp and, on the way to his eyes, the one who looks.
class Stops : public world::ObjectPredicator
{
public:
    Stops(const world::IObject* holder, const world::IObject* looks) : m_holder(holder), m_looks(looks) {}
    virtual bool predicate(world::IObject* object)
    {
        const world::IObject* const whole = object ? world::getRootParent(object) : 0;
        return whole && whole != m_holder && whole != m_looks;
    }
    virtual unsigned int getFlags() const { return 0; }
    virtual bool         performCulling(world::IObject*) { return true; }

private:
    const world::IObject* m_holder;
    const world::IObject* m_looks;
};

// Metres to the first thing on that way, and where it faces to; negative: there is nothing within `reach`.
float stopped(const Vec3& from, const Vec3& way, float reach, const world::IObject* holder, const world::IObject* looks = 0, Vec3* faces = 0)
{
    world::IObject* object = 0;
    Vec3 point = from, normal = { 0.0f, 0.0f, 0.0f };
    int part = 0;
    Stops stops(holder, looks);
    const Vec3 whole = { way.x * reach, way.y * reach, way.z * reach };
    if (!world::objectManager->intersectLine(object, point, normal, part, from, whole, &stops, true, false, true, false, 0u))
        return -1.0f;
    float length = 0.0f;
    between(from, point, length);
    if (faces)
        *faces = normal;
    return length <= reach ? length : -1.0f;
}

bool isSeen(const Vec3& eye, const Vec3& place, const world::IObject* holder)
{
    float length = 0.0f;
    const Vec3 way = between(eye, place, length);
    const float room = 0.12f + 0.004f * length, met = length > room ? stopped(eye, way, length - room, holder, s.body) : -1.0f;
    return met < 0.0f;
}

world::LightSource* newLamp()
{
    if (!world::objectTemplateManager)
        return 0;
    const world::IObjectTemplate* made = world::objectTemplateManager->getTemplate(kLampName);
    if (!made)
    {
        const world::ObjectTemplateManager::OfItsOwn numbers;
        world::LightSourceTemplate* const fresh = static_cast<world::LightSourceTemplate*>(world::objectTemplateManager->createTemplate("LightSource", kLampName));
        if (!fresh)
            return 0;
        fresh->setLightType("Point");
        fresh->setIsDynamic(true);
        fresh->setCastsStaticShadow(false);
        fresh->setCastsDynamicShadow(false);
        fresh->setSupportsPerVertex(true);
        fresh->setSupportsPerPixel(true);
        fresh->setAffectLightmappedObjects(true);
        fresh->setAttenuationRange1(1.0f);
        fresh->setAttenuationRange2(2.0f);
        fresh->setEnabled(false);
        made = fresh;
    }
    world::IObject* const object = made->createObject();
    if (!object)
        return 0;
    object->init();
    s.lamps.push_back(object->getWeakPtr());
    return static_cast<world::LightSource*>(object);
}

// The next lamp of this picture.
void light(std::size_t& used, const Vec3& place, const raymath::Spot& spot, const Ray& ray)
{
    if (used >= kMostLamps || spot.strength <= 0.0f)
        return;
    world::LightSource* const lamp = used < s.lamps.size() ? static_cast<world::LightSource*>(s.lamps[used].get()) : newLamp();
    if (!lamp)
        return;
    ++used;
    Mat4 stands = Mat4::getIdentity();
    stands.m[12] = place.x;
    stands.m[13] = place.y;
    stands.m[14] = place.z;
    const float bright = 1.6f * spot.strength;
    const Vec3 colour = { bright * static_cast<float>(ray.colour[0]), bright * static_cast<float>(ray.colour[1]), bright * static_cast<float>(ray.colour[2]) };
    lamp->setAbsoluteTransformation(stands);
    lamp->setAttenuationRange1(0.35f * spot.range);
    lamp->setAttenuationRange2(spot.range);
    lamp->setColor(colour);
    lamp->setSpecColor(colour);
    if (!lamp->getEnabled())
        lamp->setEnabled(true);
}

void mark(WeaponMark::Kind kind, const Vec3& place, float size, const Ray& ray, float strength, const Vec3* from = 0, bool inHands = false)
{
    WeaponMark one = {};
    one.kind = kind;
    one.at = place;
    one.from = from ? *from : place;
    one.inHands = inHands;
    one.size = size;
    one.red = strength * static_cast<float>(ray.colour[0]);
    one.green = strength * static_cast<float>(ray.colour[1]);
    one.blue = strength * static_cast<float>(ray.colour[2]);
    s.marks.push_back(one);
}

// What the player of this computer has in his hands, as he sees it.
void own(const world::Soldier& soldier, world::IObject& weapon, const std::vector<Ray>& rays, const Mat4& camera, float step, std::size_t& lamps)
{
    if (s.weapon != weapon.getTemplate())
    {
        s.weapon = weapon.getTemplate();
        s.rests[0] = s.rests[1] = Rest();
    }
    const world::GenericFireArm* const gun = weapon.getTemplate()->getClassID() == world::CID_GenericFireArmTemplate ? static_cast<const world::GenericFireArm*>(&weapon) : 0;
    const bool aims = gun && const_cast<world::GenericFireArm*>(gun)->getZoom() != 0;
    const Mat4& held = weapon.getAbsoluteTransformation();
    const Vec3 eye = { camera.m[12], camera.m[13], camera.m[14] }, barrel = row(held, 2);
    const float ahead[3] = { dot(barrel, row(camera, 0)), dot(barrel, row(camera, 1)), dot(barrel, row(camera, 2)) };
    float turned[3];
    s.rests[aims ? 1 : 0].follow(ahead, step, !gun || !gun->isReloading(), turned);
    Vec3 way = at(at(at(Vec3{ 0.0f, 0.0f, 0.0f }, row(camera, 0), turned[0]), row(camera, 1), turned[1]), row(camera, 2), turned[2]);
    const Vec3 none = { 0.0f, 0.0f, 0.0f };
    for (const Ray& ray : rays)
    {
        if (ray.infrared && !s.goggles)
            continue;
        const float reach = static_cast<float>(ray.reach);
        const float first = stopped(eye, way, reach, &soldier);
        const Vec3 from = placeIn(held, ray.from, none);
        float length = 0.0f;
        const Vec3 out = between(from, at(eye, way, first >= 0.0f ? first : reach), length);
        const float met = stopped(from, out, (std::min)(reach, length + 0.1f), &soldier);
        if (ray.lamp)
        {
            const raymath::Spot spot = met >= 0.0f ? raymath::spotOf(met, reach, static_cast<float>(ray.wide)) : raymath::Spot{ 0.0f, 0.0f, 0.0f };
            light(lamps, at(from, out, met - spot.before), spot, ray);
            continue;
        }
        if (met >= 0.0f)
            mark(WeaponMark::Dot, at(from, out, met - 0.01f), raymath::dotSize(met), ray, 1.0f);
        mark(WeaponMark::Line, at(from, out, met >= 0.0f ? (std::min)(met, 5.0f) : 5.0f), 0.0f, ray, 0.10f, &from, true);
    }
}

// What another soldier has in his hands. false: nothing of it can be in the picture. `wide`, `high`: RayMath.h, inPicture.
bool mayShow(int id, const world::IPlayer& player, const world::Soldier& soldier, const world::IObject& weapon, const std::vector<Ray>& rays, const Mat4& camera, float wide,
             float high, Someone& one)
{
    const Vec3 eye = { camera.m[12], camera.m[13], camera.m[14] };
    const Mat4& held = weapon.getAbsoluteTransformation();
    const Vec3 hands = { held.m[12], held.m[13], held.m[14] };
    between(eye, hands, one.apart);
    if (one.apart > kFar || !player.getCamera())
        return false;
    // Where he looks to, which is where he shoots; his weapon on this computer only follows that.
    const world::IObject* const looks = static_cast<const world::IObject*>(player.getCamera()->queryInterface(world::IID_IObject));
    one.way = row(looks ? looks->getAbsoluteTransformation() : held, 2);
    float reach = 0.0f, room = 2.0f;
    for (const Ray& ray : rays)
    {
        if (ray.infrared && !s.goggles)
            continue;
        reach = (std::max)(reach, static_cast<float>(ray.reach));
        room = ray.lamp ? 18.0f : room;         // as far as the light of one shines: RayMath.cpp, spotOf
    }
    if (reach <= 0.0f)
        return false;                           // infrared light alone, and he has no goggles
    const Vec3 ends[2] = { hands, at(hands, one.way, reach) };
    float seen[2][3];
    for (int i = 0; i < 2; ++i)
        for (int axis = 0; axis < 3; ++axis)
            seen[i][axis] = dot(Vec3{ ends[i].x - eye.x, ends[i].y - eye.y, ends[i].z - eye.z }, row(camera, axis));
    if (!raymath::inPicture(seen[0], seen[1], wide, high, room))
        return false;
    one.soldier = &soldier;
    one.weapon = &weapon;
    one.rays = &rays;
    one.known = &s.others[id];
    const float waited = s.now - one.known->asked;
    one.fresh = one.known->weapon == weapon.getTemplate() && waited < 1.5f;
    one.waits = one.fresh ? waited / raymath::goodFor(one.apart) : 1.0e3f - one.apart;       // who has just come into it comes first, near ones before others
    return true;
}

// How far his rays go, and what of them is not hidden from the camera.
void ask(const Someone& one, const Vec3& eye, const Vec3& view)
{
    Other& known = *one.known;
    known.weapon = one.weapon->getTemplate();
    known.asked = s.now;
    for (std::size_t i = 0; i < one.rays->size(); ++i)
    {
        const Ray& ray = (*one.rays)[i];
        const Vec3 from = placeIn(one.weapon->getAbsoluteTransformation(), ray.from, one.away);
        float length = 0.0f;
        const Vec3 here = between(from, eye, length);
        known.reach[i] = stopped(from, one.way, static_cast<float>(ray.reach), one.soldier, 0, &known.faces[i]);
        known.place[i] = at(from, one.way, (std::max)(0.0f, known.reach[i]));
        const Vec3 falls = at(from, one.way, (std::max)(0.0f, known.reach[i] - 0.02f));
        known.dot[i] = !ray.lamp && known.reach[i] >= 0.0f && dot(Vec3{ falls.x - eye.x, falls.y - eye.y, falls.z - eye.z }, view) > 0.0f && isSeen(eye, falls, 0);
        known.source[i] = dot(here, view) < 0.0f && dot(one.way, here) > 0.0f && isSeen(eye, from, one.soldier);
    }
}

void show(const Someone& one, const Vec3& eye, std::size_t& lamps)
{
    const Other& known = *one.known;
    const Vec3& way = one.way;
    for (std::size_t i = 0; i < one.rays->size(); ++i)
    {
        const Ray& ray = (*one.rays)[i];
        if (ray.infrared && !s.goggles)
            continue;
        const Vec3 from = placeIn(one.weapon->getAbsoluteTransformation(), ray.from, one.away);
        float length = 0.0f;
        const Vec3 here = between(from, eye, length);
        const float met = known.reach[i] < 0.0f ? -1.0f : raymath::along({ from.x, from.y, from.z }, { way.x, way.y, way.z }, { known.place[i].x, known.place[i].y, known.place[i].z },
            { known.faces[i].x, known.faces[i].y, known.faces[i].z }, known.reach[i]);
        if (ray.lamp && met >= 0.0f)
        {
            const raymath::Spot spot = raymath::spotOf(met, static_cast<float>(ray.reach), static_cast<float>(ray.wide));
            light(lamps, at(from, way, met - spot.before), spot, ray);
        }
        if (known.dot[i])
            mark(WeaponMark::Dot, at(from, way, met - 0.02f), raymath::dotSize(met), ray, 1.0f);
        const float shine = known.source[i] ? raymath::glare(dot(way, here), ray.lamp ? static_cast<float>(ray.wide) : 4.0f) : 0.0f;
        if (shine > 0.01f)
            mark(WeaponMark::Glow, from, length * (ray.lamp ? 0.008f + 0.045f * shine : 0.002f + 0.012f * shine) + 0.02f, ray, shine);
        if (!ray.lamp && length < 60.0f)
            mark(WeaponMark::Line, at(from, way, met >= 0.0f ? (std::min)(met, 5.0f) : 5.0f), 0.0f, ray, 0.06f, &from);
    }
}

// Of all the others: near ones first, for there are not enough lamps for everybody, and only a few are asked about in one picture.
void others(const Mat4& camera, std::size_t& lamps)
{
    const Vec3 eye = { camera.m[12], camera.m[13], camera.m[14] };
    std::sort(s.some.begin(), s.some.end(), [](const Someone& a, const Someone& b) { return a.apart < b.apart; });
    std::vector<float> waits;
    for (const Someone& one : s.some)
        waits.push_back(one.waits);
    for (const std::size_t i : raymath::nextOnes(waits, kMostAsked))
    {
        othersAway(*s.some[i].weapon, s.some[i].away);
        ask(s.some[i], eye, row(camera, 2));
        s.some[i].fresh = true;
    }
    for (Someone& one : s.some)
        if (one.fresh)
        {
            othersAway(*one.weapon, one.away);
            show(one, eye, lamps);
        }
}

// The beacons that he sees with his goggles: near ones first, and one that is dark in this moment asks nothing of the world.
void flashes(const Mat4& camera)
{
    const Vec3 eye = { camera.m[12], camera.m[13], camera.m[14] }, view = row(camera, 2);
    vision::beacons(eye, s.beacons);
    std::sort(s.beacons.begin(), s.beacons.end(), [](const vision::Shining& a, const vision::Shining& b) { return a.metres < b.metres; });
    const Ray white = { false, { 0.0, 0.0, 0.0 }, { 1.0, 1.0, 1.0 }, 1.0, true, 1.0 };
    int       asked = 0;
    for (const vision::Shining& one : s.beacons)
    {
        if (dot(Vec3{ one.at.x - eye.x, one.at.y - eye.y, one.at.z - eye.z }, view) <= 0.0f)
            continue;
        if (++asked > 16)
            break;
        if (isSeen(eye, one.at, world::getRootParent(const_cast<world::IObject*>(one.on))))
            mark(WeaponMark::Glow, one.at, 0.05f + 0.011f * one.metres, white, 0.9f * one.strength);
    }
}

// The key for flares has no place on foot in the game. In a mod whose weapons shine it gets the one it has in vehicles, unless he has something
// else on that.
void takeKey()
{
    io::IControlMapManager* const all = static_cast<io::IControlMapManager*>(io::controlMapManager);
    io::IControlMap* const feet = all ? all->getControlMap(std::string("InfantryPlayerInputControlMap")) : 0;
    if (!feet || feet->triggerExists(io::PIFlareFire))
        return;
    for (const char* const name : { "InfantryPlayerInputControlMap", "defaultPlayerInputControlMap", "defaultGameControlMap" })
    {
        io::InputDeviceFlags device = io::IDFKeyboard;
        io::InputDeviceAxes axis = io::IDAxis_None;
        io::InputDeviceButtons button = static_cast<io::InputDeviceButtons>(0);
        io::InputDeviceKeys key = io::IDKey_X;
        io::DuplicateKeyVector same;
        io::IControlMap* const map = all->getControlMap(std::string(name));
        if (map && map->findDuplicate(device, axis, button, key, same))
            return;
    }
    feet->addTriggerMapping(io::PIFlareFire, io::IDFKeyboard, io::IDKey_X, 0.0f, false);
}

void run(const std::string& script)
{
    const std::string no;
    io::mainConsole->run(script, no, no, no, no, no, no, no, no, io::Console::ignoredString_);
}

bool haveScripts()
{
    const Rack& all = rack();
    for (const auto& one : all.views)
        if (!one.second.night)
            return true;
    for (const Accessory& one : all.accessories)
        if (one.view.there && !one.view.night)
            return true;
    return false;
}

// The scripts of the mod for a sight that shows the world in another way: only while he aims through it.
void look(const world::IPlayer& player)
{
    const world::Soldier* const soldier = player.hasFirstPersonView() ? soldierOf(player) : 0;
    world::IObject* const weapon = soldier ? weaponOf(*soldier) : 0;
    View view = View();
    bool aims = s.views > 0 && weapon && weapon->getTemplate()->getClassID() == world::CID_GenericFireArmTemplate && static_cast<world::GenericFireArm*>(weapon)->getZoom() != 0;
    if (aims)
    {
        const What what = whatIs(weapon->getTemplate());
        aims = viewWith(rack(), what.weapon, what.with, view, what.mesh) && !view.night;
    }
    const std::string off = aims ? view.off : std::string();
    if (off == s.off)
        return;
    if (!s.off.empty())
        run(s.off);
    s.off = off;
    if (aims)
        run(view.on);
}

class Teller final : public IEventListener
{
public:
    void handleEvent(EventCategory, unsigned int id, EventNode*, void* data) override
    {
        if (id != kWeaponMarksEvent || !data || s.marks.empty())
            return;
        WeaponMarks& answer = *static_cast<WeaponMarks*>(data);
        answer.marks = &s.marks[0];
        answer.count = static_cast<int>(s.marks.size());
    }
};
Teller s_teller;

} // anonymous namespace

void frame(const Mat4& camera, const Mat4* projection, float step)
{
    s.marks.clear();
    const world::IPlayer* const self = world::playerManager ? world::playerManager->getLocalHumanPlayer() : 0;
    if (!self || !world::objectManager)
        return;
    if (s.any < 0)
    {
        s.views = haveScripts() ? 1 : 0;
        s.any = any() ? 1 : 0;
        if (s.any)
            takeKey();
    }
    look(*self);
    s.goggles = vision::amplifies();
    const bool marked = s.goggles && vision::book().hasBeacons();
    if (!s.any && !marked)
        return;
    if (!s.listens && eventManager)
        s.listens = eventManager->registerEventHandler(static_cast<EventCategory>(11), &s_teller, 0);
    s.now += step;
    if (marked)
        flashes(camera);
    if (!s.any)
        return;
    s.some.clear();
    s.body = self->getVehicle() ? world::getRootParent(self->getVehicle()) : 0;
    std::size_t lamps = 0;                      // his own is the first of them
    const bool  eyes = self->hasFirstPersonView();
    const float wide = projection && projection->m[0] > 0.01f ? 1.0f / projection->m[0] : 100.0f, high = projection && projection->m[5] > 0.01f ? 1.0f / projection->m[5] : 100.0f;
    for (world::IPlayer* const player : world::playerManager->getPlayers())
    {
        world::Soldier* const soldier = player ? soldierOf(*player) : 0;
        world::IObject* const weapon = soldier && shines(soldier->getKit()) ? weaponOf(*soldier) : 0;
        if (!weapon)
            continue;
        const std::vector<Ray>& rays = raysOf(weapon->getTemplate());
        Someone one = Someone();
        if (rays.empty())
            continue;
        if (player == self && eyes)
            own(*soldier, *weapon, rays, camera, step, lamps);
        else if (mayShow(player->getId(), *player, *soldier, *weapon, rays, camera, wide, high, one))
            s.some.push_back(one);
    }
    others(camera, lamps);
    for (std::size_t i = lamps; i < s.lamps.size(); ++i)
        if (world::LightSource* const lamp = static_cast<world::LightSource*>(s.lamps[i].get()))
            if (lamp->getEnabled())
                lamp->setEnabled(false);
}
#endif // !DEDICATED

void levelBegins()
{
    s_rays.clear();
#if !DEDICATED
    s.marks.clear();
    s.others.clear();
    s.some.clear();
    s.now = 0.0f;
    s.lamps.clear();                            // the level has taken them with it
    s.weapon = 0;
    s.off.clear();
    s.any = s.views = -1;
#endif
}

} // namespace weaponrays
} // namespace kits
} // namespace hfe
} // namespace dice
