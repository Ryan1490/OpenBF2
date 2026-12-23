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

// Does anything shine in this mod at all?
bool any()
{
    const Rack& all = rack();
    if (!all.rays.empty())
        return true;
    for (const Accessory& one : all.accessories)
        if (!one.rays.empty())
            return true;
    return false;
}

} // anonymous namespace

void pressed(world::IPlayer& player)
{
    world::Soldier* const soldier = soldierOf(player);
    const world::IObject* const weapon = soldier ? weaponOf(*soldier) : 0;
    world::Kit* const kit = weapon && !raysOf(weapon->getTemplate()).empty() ? soldier->getKit() : 0;
    if (!kit)
        return;
    setShines(kit, !shines(kit));
    if (GameServer* const here = server())
        here->tellKit(kit);
}

#if !DEDICATED
namespace {

using raymath::Rest;

const float kFar = 350.0f;                      // metres: what shines further away than that is a point nobody sees
const std::size_t kMostLamps = 6;               // that light up what is around them; each costs as much as a muzzle flash that does not end
const char* const kLampName = "openbf2_lamp";

// How far others' rays go is asked for in every third picture; where they come from and point to in each.
struct Other
{
    float reach[kMostRays];                     // to what the ray falls on; negative: on nothing
    bool  dot[kMostRays], source[kMostRays];    // not hidden from the camera
    const world::IObjectTemplate* weapon;
};

struct State
{
    std::vector<WeaponMark>               marks;
    std::map<int, Other>                  others;
    std::vector<WeakPtr<world::IObject> > lamps;
    const world::IObject*                 body;         // what the player of this computer is, or sits in; of this picture alone
    const world::IObjectTemplate*         weapon;
    Rest                                  rests[2];     // from the hip, and while he aims
    std::string                           off;          // the script that ends what he sees through his sight now
    unsigned int                          picture;
    int                                   any, views;   // does anything shine in this mod, has a sight scripts of its own? -1: not asked yet on this level
    bool                                  listens;
} s = { std::vector<WeaponMark>(), std::map<int, Other>(), std::vector<WeakPtr<world::IObject> >(), 0, 0, { Rest(), Rest() }, std::string(), 0, -1, -1, false };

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

// Metres to the first thing on that way; negative: there is nothing within `reach`.
float stopped(const Vec3& from, const Vec3& way, float reach, const world::IObject* holder, const world::IObject* looks = 0)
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

// What another soldier has in his hands.
void others(int id, const world::IPlayer& player, const world::Soldier& soldier, const world::IObject& weapon, const std::vector<Ray>& rays, const Mat4& camera, std::size_t& lamps)
{
    const Vec3 eye = { camera.m[12], camera.m[13], camera.m[14] }, view = row(camera, 2);
    const Mat4& held = weapon.getAbsoluteTransformation();
    float apart = 0.0f;
    between(eye, Vec3{ held.m[12], held.m[13], held.m[14] }, apart);
    if (apart > kFar || !player.getCamera())
        return;
    // Where he looks to, which is where he shoots; his weapon on this computer only follows that.
    const world::IObject* const looks = static_cast<const world::IObject*>(player.getCamera()->queryInterface(world::IID_IObject));
    const Vec3 way = row(looks ? looks->getAbsoluteTransformation() : held, 2);
    Vec3 away = { 0.0f, 0.0f, 0.0f };
    othersAway(weapon, away);
    Other& known = s.others[id];
    const bool asks = known.weapon != weapon.getTemplate() || (s.picture + static_cast<unsigned int>(id)) % 3u == 0u;
    known.weapon = weapon.getTemplate();
    for (std::size_t i = 0; i < rays.size(); ++i)
    {
        const Ray& ray = rays[i];
        const Vec3 from = placeIn(held, ray.from, away);
        float length = 0.0f;
        const Vec3 here = between(from, eye, length);
        if (asks)
        {
            known.reach[i] = stopped(from, way, static_cast<float>(ray.reach), &soldier);
            const Vec3 falls = at(from, way, (std::max)(0.0f, known.reach[i] - 0.02f));
            known.dot[i] = !ray.lamp && known.reach[i] >= 0.0f && dot(Vec3{ falls.x - eye.x, falls.y - eye.y, falls.z - eye.z }, view) > 0.0f && isSeen(eye, falls, 0);
            known.source[i] = dot(here, view) < 0.0f && dot(way, here) > 0.0f && isSeen(eye, from, &soldier);
        }
        const float met = known.reach[i];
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

void frame(const Mat4& camera, float step)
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
    if (!s.any)
        return;
    if (!s.listens && eventManager)
        s.listens = eventManager->registerEventHandler(static_cast<EventCategory>(11), &s_teller, 0);
    ++s.picture;
    s.body = self->getVehicle() ? world::getRootParent(self->getVehicle()) : 0;
    std::size_t lamps = 0;
    const bool eyes = self->hasFirstPersonView();
    for (int pass = 0; pass < 2; ++pass)        // his own first: of the lamps there are not enough for everybody
        for (world::IPlayer* const player : world::playerManager->getPlayers())
        {
            if (!player || (player == self) != (pass == 0))
                continue;
            world::Soldier* const soldier = soldierOf(*player);
            world::IObject* const weapon = soldier && shines(soldier->getKit()) ? weaponOf(*soldier) : 0;
            if (!weapon)
                continue;
            const std::vector<Ray>& rays = raysOf(weapon->getTemplate());
            if (rays.empty())
                continue;
            if (pass == 0 && eyes)
                own(*soldier, *weapon, rays, camera, step, lamps);
            else
                others(player->getId(), *player, *soldier, *weapon, rays, camera, lamps);
        }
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
