// [CHOSEN, not recovered] docs/camera-shake.md. The contract is in the header.
#include "ShakeEngine.h"

#include "ShakeComponents.h"

#include "../Common/OpenBF2Channel.h"
#include "../Functions/FunctionEngine.h"
#include "../IGameLogic.h"
#include "../Objects/ICameraObject.h"
#include "../Objects/IObject.h"
#include "../Objects/IObjectTemplate.h"
#include "../Objects/IPlayer.h"
#include "../Objects/PlayerControlObjectTemplate.h"
#include "../../Core/Ids.h"
#include "../../Core/WeakPtr.h"
#include "../../Scene/Object/ObjectTypes/Game/IPlayerControlObject.h"
#include "../../Scene/Object/PlayerManager.h"
#if !DEDICATED
#include "../Kits/SpawnCamera.h"
#include "../Main/ViewNow.h"
#include "../../Sound/BfSound.h"
#include "../../Sound/TimedSound.h"
#endif

#include <algorithm>
#include <cmath>
#include <map>

namespace dice {
namespace hfe {
namespace feel {

bool spares(world::IPlayer& occupant, world::IObject* source)
{
    return functions::on(functions::FeelShake) && blowOf(source)
           && (openbf2_channel::serverClientCapabilities(occupant.getId()) & openbf2_channel::CAP_SHAKE) != 0;
}

#if !DEDICATED

namespace {

struct Vehicle
{
    WeakPtr<world::IObject> object;
    Vec3   last = { 0.0f, 0.0f, 0.0f };
    float  speed = 0.0f, since = -1.0f;     // metres a second; seconds since `last`, before the first one -1
};

struct
{
    Shaker  shaker;
    Angles  shown;                          // what the last picture was turned by
    std::map<const world::IObject*, Vehicle> vehicles;
    int     amount = 100;
} s;

world::IPlayer* self() { return world::playerManager ? world::playerManager->getLocalHumanPlayer() : 0; }

bool isSoldier(world::IObject* object) { return object && object->getTemplate() && object->getTemplate()->getClassID() == world::CID_SoldierTemplate; }

// A seat without a roof. On foot, and on a ladder or a parachute, there is none either.
bool isOpen(world::IObject* seat)
{
    if (!seat || isSoldier(seat))
        return true;
    return seat->queryInterface(world::IID_IPlayerControlObject) && seat->getTemplate()
           && static_cast<const world::PlayerControlObjectTemplate*>(seat->getTemplate())->getIsOpenVehicle();
}

// The seat says it first; one without a roof has nothing of the armour around it; the others go by the vehicle.
Response feels(world::IPlayer& player)
{
    world::IObject* const seat = player.getVehicle();
    if (const Response* const own = responseOf(seat))
        return *own;
    if (isOpen(seat))
    {
        const Response* const body = responseOf(player.getDefaultVehicle());
        return body ? *body : usual(true);
    }
    for (world::IObject* above = seat->getParent(); above; above = above->getParent())
        if (const Response* const one = responseOf(above))
            return *one;
    return usual(false);
}

bool eye(Vec3& at)
{
    const viewnow::Sight& sight = viewnow::sight();
    if (!sight.known)
        return false;
    at.x = sight.camera.m[12];
    at.y = sight.camera.m[13];
    at.z = sight.camera.m[14];
    return true;
}

float apart(const Vec3& a, const Vec3& b)
{
    const float x = a.x - b.x, y = a.y - b.y, z = a.z - b.z;
    return std::sqrt(x * x + y * y + z * z);
}

// To the right and ahead, as the head stands.
void side(const Vec3& at, const Vec3& where, float from[2])
{
    const float* const m = viewnow::sight().camera.m;
    const float x = at.x - where.x, y = at.y - where.y, z = at.z - where.z, far = std::sqrt(x * x + y * y + z * z);
    from[0] = far > 0.01f ? (x * m[0] + y * m[1] + z * m[2]) / far : 0.0f;
    from[1] = far > 0.01f ? (x * m[8] + y * m[9] + z * m[10]) / far : 1.0f;
}

bool looksOut(world::IPlayer& player)       // through his own eyes, from the seat
{
    const world::ICameraObject* const camera = player.getCamera();
    if (!camera || !player.getIsAlive() || player.getOverheadCameraEnabled() || spawncamera::watches() || spawncamera::mate() >= 0)
        return false;
    const int mode = static_cast<int>(camera->getViewMode());
    return mode == 1 || mode == 2;
}

void rolls(world::IPlayer& player, const Vec3& where, float dt)
{
    world::IObject* const own = player.getVehicle() ? world::getRootParent(player.getVehicle()) : 0;
    const Response        who = feels(player);
    for (std::map<const world::IObject*, Vehicle>::iterator it = s.vehicles.begin(); it != s.vehicles.end();)
    {
        Vehicle&              one = it->second;
        world::IObject* const object = one.object.get();
        if (!object)
        {
            it = s.vehicles.erase(it);
            continue;
        }
        ++it;
        const Vec3 at = object->getAbsolutePosition();
        // By its places, for the one of another player has no speed of its own here at each moment.
        if (one.since < 0.0f || one.since > 1.0f)
        {
            one.last = at;
            one.since = 0.0f;
            one.speed = 0.0f;
            continue;
        }
        one.since += dt;
        if (one.since >= 0.1f)
        {
            const float now = apart(at, one.last) / one.since;
            one.speed = now < 1500.0f ? 0.5f * (one.speed + now) : 0.0f;                // further than that it was put somewhere else
            one.last = at;
            one.since = 0.0f;
        }
        const Rumble* const says = rumbleOf(object);
        if (!says || world::getRootParent(object) == own)
            continue;
        const float near = part(apart(at, where), says->whole, says->gone);
        const float runs = says->fast > says->slow ? (std::min)(1.0f, (std::max)(0.0f, (one.speed - says->slow) / (says->fast - says->slow))) : one.speed > says->slow ? 1.0f : 0.0f;
        if (near > 0.0f && runs > 0.0f)
            s.shaker.hum(degrees(arrives(says->power * near * near, who, OfVehicle, false) * runs), says->frequency);
    }
}

} // anonymous namespace

bool counts()
{
    return functions::on(functions::FeelShake)
           && ((gameLogic && gameLogic->isServer()) || (openbf2_channel::clientServerCapabilities() & openbf2_channel::CAP_SHAKE) != 0);
}

bool blast(const Vec3& at, world::IObject* source, world::IObject* struck, world::IObject* controlled, bool hit)
{
    const Blow* const      blow = blowOf(source);
    world::IPlayer* const  player = self();
    Vec3                   where;
    if (!blow || !player || !counts())
        return false;
    if (!looksOut(*player) || !eye(where))
        return true;
    const bool  own = hit || (struck && controlled && !isSoldier(controlled) && world::getRootParent(struck) == world::getRootParent(controlled));
    const float far = own ? 0.0f : apart(at, where);
    float       from[2];
    side(at, where, from);
    s.shaker.add(degrees(arrives(blow->power * part(far, blow->whole, blow->gone), feels(*player), OfBlast, own)), blow->time, blow->axes, from, own ? 0.0f : blastDelay(far));
    return true;
}

void fired(world::IObject& weapon, const Vec3& muzzle)
{
    const Blow* const     blow = blowOf(&weapon);
    world::IPlayer* const player = self();
    Vec3                  where;
    if (!blow || !player || !counts() || !looksOut(*player) || !eye(where))
        return;
    const bool  own = player->getVehicle() && world::getRootParent(&weapon) == world::getRootParent(player->getVehicle());
    const float far = own ? 0.0f : apart(muzzle, where);
    float       from[2];
    side(muzzle, where, from);
    s.shaker.add(degrees(arrives(blow->power * part(far, blow->whole, blow->gone), feels(*player), OfShot, false)), blow->time, blow->axes, from, own ? 0.0f : soundDelay(far));
}

void vehicleComes(world::IObject* object)
{
    if (!object)
        return;
    Vehicle one;
    one.object = object->getWeakPtr();
    s.vehicles[object] = one;
}

void vehicleGoes(world::IObject* object) { s.vehicles.erase(object); }

void shake(Mat4& view, world::IPlayer& player, double seconds)
{
    const float dt = static_cast<float>((std::max)(0.0, seconds));
    s.shown = Angles();
    if (!looksOut(player) || !functions::on(functions::FeelShake))
    {
        s.shaker.clear();
        return;
    }
    const Vec3 where = { view.m[12], view.m[13], view.m[14] };
    if (!s.vehicles.empty() && counts())
        rolls(player, where, dt);
    s.shaker.step(dt);
    if (s.shaker.still() || s.amount <= 0)
        return;
    const float share = 0.01f * static_cast<float>(s.amount);
    Angles      now = s.shaker.angles();
    now.roll *= share;
    now.side *= share;
    now.rise *= share;
    s.shown = zoomed(now, player.getFov(), player.getCamera()->getActiveFOV());
    turn(view.m, s.shown);
}

void turned(Mat4& camera) { turn(camera.m, s.shown); }

int amount() { return s.amount; }
void setAmount(int percent) { s.amount = (std::min)(100, (std::max)(0, percent)); }

void attempt(float power, float distance, float time)
{
    world::IPlayer* const player = self();
    if (!player || !looksOut(*player))
        return;
    Blow        blow;
    const float ahead[2] = { 0.3f, 0.95f };
    s.shaker.add(degrees(arrives(power * part(distance, 15.0f, 120.0f), feels(*player), OfBlast, false)), time, blow.axes, ahead, 0.0f);
}

void levelEnds()
{
    s.shaker.clear();
    s.shown = Angles();
    s.vehicles.clear();
}

#endif // !DEDICATED

} // namespace feel
} // namespace hfe
} // namespace dice
