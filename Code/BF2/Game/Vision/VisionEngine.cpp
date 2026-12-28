// [CHOSEN, not recovered] See VisionEngine.h and docs/visions.md.
#include "VisionEngine.h"

#include "../Functions/ModLog.h"
#include "../Functions/FunctionEngine.h"
#include "../IGameLogic.h"
#include "../Common/OpenBF2Channel.h"
#include "../Kits/WeaponRays.h"
#include "../Objects/GameLogicComp/IArmorGLComp.h"
#include "../Objects/IObject.h"
#include "../Objects/IObjectTemplate.h"
#include "../Objects/IPlayer.h"
#include "../Objects/IWeaponObject.h"
#include "../Objects/ObjectLayoutAccess.h"
#include "../../Core/IBase.h"
#include "../../Core/Ids.h"
#include "../../Core/System.h"
#include "../../Core/WeakPtr.h"
#include "../../Scene/Object/ObjectManager.h"
#include "../../Scene/Object/ObjectTypes/Game/IPlayerControlObject.h"
#include "../../Scene/Object/PlayerManager.h"
#if !DEDICATED
#include "../IEventListener.h"
#include "../GraphicsSettingsEngine.h"
#include "../../Sound/BfSound.h"
#include "../Main/ViewNow.h"
#include "../Command/CommandEngine.h"
#include "../Command/CommandLink.h"
#include "../Objects/Projectiles/SmokeClouds.h"
#include "../Squads/SquadEngine.h"
#include "../../Core/EventManager.h"
#include "../../IO/Input/Input.h"
#include "../../Menu/HudExtended/HudValues.h"
#include "../../RendMisc/VisionLook.h"
#endif

#include <algorithm>
#include <cmath>
#include <map>
#include <unordered_map>

namespace dice {
namespace hfe {
namespace vision {

namespace {

VisionBook s_book;
// Of the templates that were asked for already: bots ask many times in a second.
std::unordered_map<const world::IObjectTemplate*, const Device*> s_devices;

const Device* deviceOf(const world::IObjectTemplate* made)
{
    if (!made)
        return 0;
    const auto there = s_devices.find(made);
    return there != s_devices.end() ? there->second : (s_devices[made] = s_book.device(made->getName()));
}

world::IPlayerControlObject* seatOf(world::IObject* object) { return object ? static_cast<world::IPlayerControlObject*>(object->queryInterface(world::IID_IPlayerControlObject)) : 0; }

// What he looks through: the weapon in his hands or of his seat, then the seat, then the vehicle.
const Device* deviceOf(world::IPlayer& player, std::string& model, world::IObject*& weapon)
{
    weapon = 0;
    world::IObject* const seat = player.getIsAlive() ? player.getVehicle() : 0;
    if (!seat || s_book.empty())
        return 0;
    world::IPlayerControlObject* const control = seatOf(seat);
    weapon = control ? control->getActiveWeapon(0) : 0;
    world::IObject* const root = world::getRootParent(seat);
    for (world::IObject* const one : { weapon, seat, root })
    {
        const Device* const device = one ? deviceOf(one->getTemplate()) : 0;
        if (device)
        {
            model = one->getTemplate()->getName();
            return device;
        }
    }
    return 0;
}

} // anonymous namespace

void says(const std::string& model, const std::string& line, const std::vector<std::string>& words)
{
    std::string complaint;
    s_devices.clear();
    if (!s_book.says(model, line, words, complaint))
        modlog::wrong("%s: ObjectTemplate.%s of %s: %s", modlog::where().c_str(), line.c_str(), model.c_str(), complaint.c_str());
}

const VisionBook& book() { return s_book; }

bool throughSmoke(world::IPlayer& player, float metres)
{
    std::string         model;
    world::IObject*     weapon = 0;
    const Device* const device = deviceOf(player, model, weapon);
    if (!device || !device->throughSmoke || metres > device->range)
        return false;
    for (const Sense& one : device->senses)
        if (warm(one.kind))
            return true;
    return false;
}

float darkness() { return static_cast<float>(functions::number(functions::VisionDarkness)); }

float atNight(world::IPlayer& player)
{
    std::string         model;
    world::IObject*     weapon = 0;
    const Device* const device = deviceOf(player, model, weapon);
    float               metres = 0.0f;
    if (device)
        for (const Sense& one : device->senses)
            metres = (std::max)(metres, amplified(one.kind) ? 5000.0f : warm(one.kind) ? device->range : 0.0f);
    return metres;
}

bool lit(const Vec3& place, bool goggles)
{
    struct Lamp { Vec3 at; bool open; };
    static std::vector<Lamp> s_lamps;
    static double            s_at = -1.0;
    const double             now = g_system ? g_system->getExactTime() : 0.0;
    if (s_at < 0.0 || now < s_at || now - s_at > 0.25)
    {
        s_at = now;
        s_lamps.clear();
        for (world::IPlayer* const player : world::playerManager->getPlayers())
        {
            const bool open = player && kits::weaponrays::shining(*player, false);
            if (open || (player && kits::weaponrays::shining(*player, true)))
                s_lamps.push_back(Lamp{ player->getVehicle()->getAbsolutePosition(), open });
        }
    }
    for (const Lamp& one : s_lamps)
    {
        const float x = one.at.x - place.x, y = one.at.y - place.y, z = one.at.z - place.z;
        if ((one.open || goggles) && x * x + y * y + z * z < 9.0f)
            return true;
    }
    return false;
}

#if !DEDICATED

namespace {

struct Warm                                         // what is remembered of a vehicle
{
    float engine = 0.0f, barrel = 0.0f;
    int   shots = 0;
    bool  seen = false;
};

struct Here
{
    Goggles                                goggles;
    Seen                                   seen;
    double                                 at = 0.0, vehiclesAt = -1.0, warmedAt = -1.0;
    std::vector<WeakPtr<world::IObject> >  vehicles;
    std::map<const world::IObject*, Warm>  warmth;
    std::vector<HeatThing>                 things, elsewhere;      // of the player's own picture; of a camera's
    int                                    changes = 0;
    double                                 askedAt = -100.0;       // a camera that sees warmth was drawn
    Wheel                                  wheel;
    double                                 heldAt = -1.0, waysAt = -1.0;    // since when he holds the key; when the names of the keys were read
    std::vector<WeakPtr<world::IObject> >  shine;                  // what has a beacon
    double                                 shineAt = -1.0;
} s_here;

double clock() { return g_system ? g_system->getExactTime() : 0.0; }

// On a server that does not know of all this nobody has more than he would have there.
bool allowed() { return gameLogic && (gameLogic->isServer() || (openbf2_channel::clientServerCapabilities() & openbf2_channel::CAP_SIGHTS)); }

world::IArmorGLComp* armorOf(world::IObject* object) { return static_cast<world::IArmorGLComp*>(world::object_detail::LayoutAccess::armorComponent(object)); }

const Warmth& warmthOf(const world::IObject& object)
{
    static const Warmth s_none;
    const Warmth* const own = object.getTemplate() ? s_book.warmth(object.getTemplate()->getName()) : 0;
    return own ? *own : s_none;
}

// All vehicles of the level, once in two seconds: a new one is cold for that long.
void countVehicles()
{
    if (s_here.vehiclesAt >= 0.0 && s_here.at >= s_here.vehiclesAt && s_here.at - s_here.vehiclesAt < 2.0)
        return;
    s_here.vehiclesAt = s_here.at;
    s_here.vehicles.clear();
    for (std::pair<const world::IObject* const, Warm>& one : s_here.warmth)
        one.second.seen = false;
    for (const std::pair<const unsigned int, world::IObject*>& one : world::objectManager->getAllObjectsFromGrid())
    {
        world::IObject* const object = one.second;
        if (!object || object->getParent() || !object->getTemplate() || object->getTemplate()->getClassID() == world::CID_SoldierTemplate || !seatOf(object))
            continue;
        s_here.vehicles.push_back(object->getWeakPtr());
        s_here.warmth[object].seen = true;
    }
    for (std::map<const world::IObject*, Warm>::iterator it = s_here.warmth.begin(); it != s_here.warmth.end();)
        it = it->second.seen ? std::next(it) : s_here.warmth.erase(it);
}

void warmVehicles()
{
    const double gone = s_here.warmedAt < 0.0 || s_here.at < s_here.warmedAt ? 0.0 : s_here.at - s_here.warmedAt;
    if (gone < 0.1 && s_here.warmedAt >= 0.0)
        return;
    s_here.warmedAt = s_here.at;
    for (const WeakPtr<world::IObject>& weak : s_here.vehicles)
    {
        world::IObject* const object = weak.get();
        if (!object)
            continue;
        Warm&                              warm = s_here.warmth[object];
        world::IPlayerControlObject* const seat = seatOf(object);
        warm.engine = engineAfter(warm.engine, seat && seat->getOccupingPlayer(), static_cast<float>(gone), warmthOf(*object));
        warm.barrel = barrelAfter(warm.barrel, warm.shots, static_cast<float>(gone));
        warm.shots = 0;
    }
}

bool hidden(const Vec3& eye, const Vec3& at, bool through)
{
    return through ? world::smoke::blocks(eye, at, world::smoke::Settings::Thermal) : world::smoke::hides(eye, at);
}

void add(world::IObject& object, float heat, const Warmth* spots, const Warm* warm, std::vector<HeatThing>& into)
{
    HeatThing thing;
    thing.geometry = world::object_detail::LayoutAccess::geometry(&object);
    thing.heat = heat;
    if (!thing.geometry)
        return;
    const Mat4& lies = object.getAbsoluteTransformation();
    for (std::size_t i = 0; spots && warm && i < spots->spots.size() && thing.spots < kHeatSpots; ++i)
    {
        const Spot& spot = spots->spots[i];
        const float now = spot.heat * (spot.of == Spot::Engine ? warm->engine : warm->barrel);
        if (now <= 0.01f)
            continue;
        HeatSpot& out = thing.spot[thing.spots++];
        for (int k = 0; k < 3; ++k)
            out.place[k] = lies.m[12 + k] + spot.place[0] * lies.m[k] + spot.place[1] * lies.m[4 + k] + spot.place[2] * lies.m[8 + k];
        out.radius = spot.radius;
        out.heat = now;
    }
    if (thing.heat > 0.004f || thing.spots)
        into.push_back(thing);
}

// Soldiers, and vehicles with all that hangs on them and has a mesh of its own.
void collect(const Vec3& eye, float range, bool throughSmoke, std::vector<HeatThing>& into)
{
    const float reach = 1.25f * range;
    const auto  within = [&](const Vec3& at) { const float x = at.x - eye.x, y = at.y - eye.y, z = at.z - eye.z; return x * x + y * y + z * z < reach * reach; };
    into.clear();
    const float bodies = static_cast<float>(functions::number(functions::VisionBodies)), engines = static_cast<float>(functions::number(functions::VisionVehicles));
    world::IPlayer* const self = world::playerManager->getLocalHumanPlayer();
    for (world::IPlayer* const player : world::playerManager->getPlayers())
    {
        world::IObject* const body = player ? player->getDefaultVehicle() : 0;
        if (!body || player == self || (!player->getIsAlive() && !player->getIsManDown()))
            continue;
        const Vec3 at = body->getAbsolutePosition();
        if (!within(at) || hidden(eye, Vec3{ at.x, at.y + 0.6f, at.z }, throughSmoke))
            continue;
        const Warmth& own = warmthOf(*body);
        add(*body, own.body >= 0.0f ? own.body : bodies, 0, 0, into);
    }
    for (const WeakPtr<world::IObject>& weak : s_here.vehicles)
    {
        world::IObject* const object = weak.get();
        if (!object || !within(object->getAbsolutePosition()) || hidden(eye, object->getAbsolutePosition(), throughSmoke))
            continue;
        const Warmth&               own = warmthOf(*object);
        const Warm&                 warm = s_here.warmth[object];
        world::IArmorGLComp* const  armor = armorOf(object);
        const bool                  wreck = armor && armor->getHitPoints() <= 0.0f;
        const float                 heat = wreck ? (own.wreck >= 0.0f ? own.wreck : engines) : own.body >= 0.0f ? own.body : 0.45f * engines * warm.engine;
        std::vector<world::IObject*> next(1, object);
        for (int i = 0; !next.empty() && i < 60; ++i)
        {
            world::IObject* const one = next.back();
            next.pop_back();
            add(*one, heat, i ? 0 : &own, i ? 0 : &warm, into);
            for (world::IObject* child = one->getChild(); child; child = child->getSibling())
                if (!child->getTemplate() || child->getTemplate()->getClassID() != world::CID_SoldierTemplate)
                    next.push_back(child);
        }
    }
}

void answer(VisionLook& look)
{
    const Goggles& now = s_here.goggles;
    const float    shown = now.shown();
    look.kind = now.now();
    look.cover = shown < 1.0f ? (shown < 0.5f ? 2.0f * shown : 2.0f - 2.0f * shown) : 0.0f;
    look.way = now.device().transition == "iris" ? 1 : now.device().transition == "blur" ? 2 : 0;
    look.range = now.device().range;
    look.time = static_cast<float>(std::fmod(s_here.at, 3600.0));
    look.weak = (std::max)(0.0f, (std::min)(1.0f, (12.0f - s_here.seen.battery) / 12.0f));
    if (command::state().jam.camera)
        look.weak = (std::max)(look.weak, 0.6f);
    look.things = s_here.things.data();
    look.count = static_cast<int>(s_here.things.size());
}

// What the HUD tells of them, and the wheel.
void ways()
{
    const Goggles& now = s_here.goggles;
    if (!now.has())
    {
        s_here.wheel.closes();
        s_here.heldAt = -1.0;
    }
    else if (s_here.heldAt >= 0.0 && !s_here.wheel.isOpen() && s_here.at - s_here.heldAt > 0.22)
        s_here.wheel.opens(static_cast<int>(now.device().senses.size()));
    Seen& seen = s_here.seen;
    seen.wheel = s_here.wheel.isOpen();
    seen.pointed = s_here.wheel.pointed();
    const std::size_t count = now.has() ? now.device().senses.size() : 0u;
    if (seen.ways.size() != count || s_here.waysAt < 0.0 || s_here.at < s_here.waysAt || s_here.at - s_here.waysAt > 0.5)
    {
        s_here.waysAt = s_here.at;
        seen.ways.resize(count);
        for (std::size_t i = 0; i < count; ++i)
        {
            const int key = now.device().senses[i].key, setting = key ? graphics::settingNamed("vision.key." + std::to_string(key)) : -1;
            seen.ways[i].key = setting < 0 ? std::string() : graphics::value(setting);
        }
    }
    const Kind chosen = now.chosen();
    for (std::size_t i = 0; i < count; ++i)
    {
        seen.ways[i].kind = now.device().senses[i].kind;
        seen.ways[i].on = seen.ways[i].kind == chosen;
    }
}

class Answers final : public IEventListener
{
public:
    void handleEvent(EventCategory, unsigned int id, EventNode*, void* data) override
    {
        if (id == kVisionEvent && data)
            answer(*static_cast<VisionLook*>(data));
    }
} s_answers;
bool s_started = false;

} // anonymous namespace

void started()
{
    if (!s_started && eventManager)
        s_started = eventManager->registerEventHandler(static_cast<EventCategory>(11), &s_answers, 0);
}

void stopped()
{
    if (s_started && eventManager)
        eventManager->unregisterEventHandler(static_cast<EventCategory>(11), &s_answers);
    s_started = false;
}

void frame()
{
    const double now = clock(), gone = (std::max)(0.0, (std::min)(0.25, now - s_here.at));
    s_here.at = now;
    if (!world::playerManager || !world::objectManager)
        return;
    if (!s_book.empty() || (now >= s_here.askedAt && now - s_here.askedAt < 5.0))
    {
        countVehicles();
        warmVehicles();
    }
    if (s_book.empty())
        return;
    started();
    world::IPlayer* const self = world::playerManager->getLocalHumanPlayer();
    std::string           model;
    world::IObject*       weapon = 0;
    const Device* const   device = self && allowed() ? deviceOf(*self, model, weapon) : 0;
    s_here.goggles.hold(model, device);
    world::IWeaponObject* const gun = weapon ? static_cast<world::IWeaponObject*>(weapon->queryInterface(world::IID_IWeaponObject)) : 0;
    s_here.goggles.step(gone, gun && gun->getZoom() != 0);
    s_here.seen.has = s_here.goggles.has();
    s_here.seen.kind = s_here.goggles.now();
    s_here.seen.battery = s_here.goggles.battery();
    s_here.seen.range = s_here.goggles.has() ? s_here.goggles.device().range : 0.0f;
    ways();
    if (s_here.changes != s_here.goggles.changes())
    {
        s_here.changes = s_here.goggles.changes();
        if (!s_here.goggles.device().sound.empty() && g_bfSound)
            g_bfSound->playSound(s_here.goggles.device().sound);
    }
    const float* const camera = viewnow::sight().camera.m;
    if (vision::warm(s_here.goggles.now()) && viewnow::sight().known)
        collect(Vec3{ camera[12], camera[13], camera[14] }, s_here.goggles.device().range, s_here.goggles.device().throughSmoke, s_here.things);
    else
        s_here.things.clear();
}

void through(const std::string& kind, float range, const float place[16], VisionLook& look)
{
    Kind sees = Day;
    if (!kindNamed(kind, sees) || sees == Day)
        return;
    s_here.askedAt = s_here.at = clock();
    look = VisionLook();
    look.kind = sees;
    look.range = range;
    look.time = static_cast<float>(std::fmod(s_here.at, 3600.0));
    if (vision::warm(sees))
        collect(Vec3{ place[12], place[13], place[14] }, range, false, s_here.elsewhere);
    else
        s_here.elsewhere.clear();
    look.things = s_here.elsewhere.data();
    look.count = static_cast<int>(s_here.elsewhere.size());
}

bool amplifies()
{
    if (s_here.goggles.has() && amplified(s_here.goggles.now()))
        return true;
    world::IPlayer* const self = world::playerManager ? world::playerManager->getLocalHumanPlayer() : 0;
    return self && self->getIsAlive() && self->getNightVision();
}

void beacons(const Vec3& eye, std::vector<Shining>& out)
{
    const double now = clock();
    out.clear();
    if (!s_book.hasBeacons() || !world::objectManager)
        return;
    if (s_here.shineAt < 0.0 || now < s_here.shineAt || now - s_here.shineAt > 1.0)
    {
        std::unordered_map<const world::IObjectTemplate*, bool> known;
        s_here.shineAt = now;
        s_here.shine.clear();
        for (const std::pair<const unsigned int, world::IObject*>& one : world::objectManager->getAllObjectsFromGrid())
        {
            const world::IObjectTemplate* const made = one.second ? one.second->getTemplate() : 0;
            if (!made)
                continue;
            const auto there = known.find(made);
            if (there != known.end() ? there->second : (known[made] = s_book.beacons(made->getName()) != 0))
                s_here.shine.push_back(one.second->getWeakPtr());
        }
    }
    for (const WeakPtr<world::IObject>& weak : s_here.shine)
    {
        world::IObject* const object = weak.get();
        const std::vector<Beacon>* const all = object && object->getTemplate() ? s_book.beacons(object->getTemplate()->getName()) : 0;
        if (!all)
            continue;
        const Mat4& lies = object->getAbsoluteTransformation();
        for (const Beacon& beacon : *all)
        {
            Shining one;
            one.strength = flash(beacon, now, static_cast<int>(reinterpret_cast<std::size_t>(object) >> 5));
            if (one.strength <= 0.01f)
                continue;
            const float* const own = beacon.place;
            one.at = Vec3{ lies.m[12] + own[0] * lies.m[0] + own[1] * lies.m[4] + own[2] * lies.m[8], lies.m[13] + own[0] * lies.m[1] + own[1] * lies.m[5] + own[2] * lies.m[9],
                           lies.m[14] + own[0] * lies.m[2] + own[1] * lies.m[6] + own[2] * lies.m[10] };
            one.on = object;
            const float x = one.at.x - eye.x, y = one.at.y - eye.y, z = one.at.z - eye.z;
            one.metres = std::sqrt(x * x + y * y + z * z);
            if (one.metres < beacon.reach)
                out.push_back(one);
        }
    }
}

bool pressed(const std::string& key)
{
    if (key.empty() || s_book.empty() || !s_here.goggles.has())
        return false;
    static const int s_next = graphics::settingNamed("vision.key.next");
    if (s_next >= 0 && graphics::value(s_next) == key)
    {
        if (!hud::extended::hasWheel())                 // the HUD of the mod draws none
            return s_here.goggles.next();
        s_here.heldAt = clock();
        return true;
    }
    for (int i = 1; i <= kKeys; ++i)
    {
        const int setting = graphics::settingNamed("vision.key." + std::to_string(i));
        if (setting >= 0 && graphics::value(setting) == key)
            return s_here.goggles.press(i);
    }
    return false;
}

// Pressed shortly: the next one. Held: what he points at.
void released(const std::string& key)
{
    static const int s_next = graphics::settingNamed("vision.key.next");
    if (s_here.heldAt < 0.0 || (!key.empty() && (s_next < 0 || graphics::value(s_next) != key)))
        return;
    if (!key.empty())
    {
        const int way = letGo(s_here.wheel, clock() - s_here.heldAt);
        way == kNextWay ? s_here.goggles.next() : s_here.goggles.choose(way);
    }
    s_here.wheel.closes();
    s_here.heldAt = -1.0;
}

void moves(long x, long y)
{
    if (s_here.wheel.isOpen())
        s_here.wheel.moves(static_cast<float>(x) / 160.0f, static_cast<float>(-y) / 160.0f);
}

bool takes(io::PlayerInput& input)
{
    if (!s_here.wheel.isOpen())
        return false;
    for (const int which : { static_cast<int>(io::PIMouseLookX), static_cast<int>(io::PIMouseLookY), static_cast<int>(io::PICameraX), static_cast<int>(io::PICameraY) })
        input.setInput(static_cast<io::PlayerInputMap>(which), 0.0f);
    return true;
}

void fired(world::IObject& weapon)
{
    if (s_book.empty())
        return;
    const std::map<const world::IObject*, Warm>::iterator there = s_here.warmth.find(world::getRootParent(&weapon));
    if (there != s_here.warmth.end())
        ++there->second.shots;
}

const Seen& seen() { return s_here.seen; }

#endif // !DEDICATED

void levelEnds()
{
    s_book.clear();
    s_devices.clear();
#if !DEDICATED
    s_here = Here();
#endif
}

} // namespace vision
} // namespace hfe
} // namespace dice
