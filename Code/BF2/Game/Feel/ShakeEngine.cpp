// [CHOSEN, not recovered] docs/camera-shake.md. The contract is in the header.
#include "ShakeEngine.h"

#include "FeelEngine.h"
#include "FeelShared.h"
#include "DeathEngine.h"
#include "ShakeComponents.h"

#include "../Common/OpenBF2Channel.h"
#include "../Functions/FunctionEngine.h"
#include "../IGameLogic.h"
#include "../Objects/ICameraObject.h"
#include "../Objects/IObject.h"
#include "../Objects/IObjectTemplate.h"
#include "../Objects/IPlayer.h"
#include "../Objects/PlayerControlObjectTemplate.h"
#include "../../Core/System.h"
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
#include <cstdio>
#include <cstdlib>
#include <map>

namespace dice {
namespace hfe {
namespace feel {

namespace {

// BF2_SHAKE_LOG=<file>: for whoever sets the numbers of a mod, and for our own trials. What burst, was fired or went by, how far off and how much of it was felt, and each picture that was turned.
// At a server: for each blast at a vehicle with players, whether one of them is spared the number of the original game.
std::FILE* journal()
{
    static const char* const path = std::getenv("BF2_SHAKE_LOG");
    static std::FILE* const  file = path && *path ? std::fopen(path, "w") : 0;
    static bool              s_begun = false;
    if (file && !s_begun)
        std::fputs("seconds;what;template;metres;power;felt;degrees;later;roll;side;rise\n", file);
    s_begun = true;
    return file;
}

} // anonymous namespace

bool spares(world::IPlayer& occupant, world::IObject* source)
{
    const bool spared = functions::on(functions::FeelShake) && blowOf(source)
                        && (openbf2_channel::serverClientCapabilities(occupant.getId()) & openbf2_channel::CAP_SHAKE) != 0;
    if (std::FILE* const file = journal())
    {
        std::fprintf(file, ";%s;%s;;;;;;;;\n", spared ? "spared" : "told the old way", source && source->getTemplate() ? source->getTemplate()->getName().c_str() : "");
        std::fflush(file);
    }
    return spared;
}

#if DEDICATED

void note(const char* what, world::IObject* source, float far, float power, float felt)
{
    if (std::FILE* const file = journal())
    {
        std::fprintf(file, "%.3f;%s;%s;%.1f;%.2f;%.2f;;;;;\n", g_system ? g_system->getWallClockTime() : 0.0, what, source && source->getTemplate() ? source->getTemplate()->getName().c_str() : "", far, power, felt);
        std::fflush(file);
    }
}

#else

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
    OneBurst wrecks;
    Angles  shown;                          // what the last picture was turned by
    std::map<const world::IObject*, Vehicle> vehicles;
    int     amount = 100;
    double  clock = 0.0;                    // of the pictures, for the journal
    bool    workshop = false;
    std::vector<Shaken> sources;
    Rumble  trial;                          // a vehicle that goes by on the page alone
    float   trialLeft = 0.0f, trialFar = 0.0f;
} s;

void entry(const char* what, world::IObject* source, float far, float power, float felt, float later)
{
    remember(source, std::string(what) == "goes by" ? Passes : Bursts);
    if (std::FILE* const file = journal())
    {
        std::fprintf(file, "%.3f;%s;%s;%.1f;%.1f;%.1f;%.2f;%.3f;;;\n", s.clock, what, source && source->getTemplate() ? source->getTemplate()->getName().c_str() : "", far, power, felt, degrees(felt), later);
        std::fflush(file);
    }
}

world::IPlayer* self() { return world::playerManager ? world::playerManager->getLocalHumanPlayer() : 0; }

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
            // Further than that it was put somewhere else. A long picture moves it by more than its own time: no single one may count for much.
            one.speed = now < 1500.0f ? one.speed + (std::min)(1.0f, one.since / 0.4f) * (now - one.speed) : 0.0f;
            one.last = at;
            one.since = 0.0f;
        }
        const Rumble* const says = rumbleOf(object);
        if (!says || world::getRootParent(object) == own)
            continue;
        const float far = apart(at, where), near = part(far, says->whole, says->gone);
        const float runs = says->fast > says->slow ? (std::min)(1.0f, (std::max)(0.0f, (one.speed - says->slow) / (says->fast - says->slow))) : one.speed > says->slow ? 1.0f : 0.0f;
        if (!(near > 0.0f) || !(runs > 0.0f))
            continue;
        const float felt = arrives(says->power * near * near, who, OfVehicle, false) * runs;
        s.shaker.hum(degrees(felt), says->frequency);
        if (one.since == 0.0f)
            entry("goes by", object, far, one.speed, felt, 0.0f);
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
    const bool wreck = burstsAsWreck(source);
    if ((wreck && s.wrecks.again(source, s.clock)) || !looksOut(*player) || !eye(where))
        return true;
    const bool  own = hit || (struck && controlled && !isSoldier(controlled) && world::getRootParent(struck) == world::getRootParent(controlled));
    const float far = own ? 0.0f : apart(at, where);
    float       from[2];
    side(at, where, from);
    const float power = blow->burst(wreck);
    const float felt = arrives(power * part(far, blow->whole, blow->gone), feels(*player), OfBlast, own), later = own ? 0.0f : blastDelay(far);
    s.shaker.add(degrees(felt), blow->time, blow->axes, from, later);
    entry(own ? "struck" : wreck ? "wreck" : "blast", source, far, power, felt, later);
    return true;
}

bool answers(world::IObject& weapon) { return blowOf(&weapon) && counts(); }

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
    const float felt = arrives(blow->power * part(far, blow->whole, blow->gone), feels(*player), OfShot, false), later = own ? 0.0f : soundDelay(far);
    s.shaker.add(degrees(felt), blow->time, blow->axes, from, later);
    entry(own ? "own shot" : "shot", &weapon, far, blow->power, felt, later);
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

void remember(world::IObject* source, Kind kind)
{
    if (!s.workshop || !source || !source->getTemplate())
        return;
    const std::string& name = source->getTemplate()->getName();
    if (s.sources.size() < 40 && std::none_of(s.sources.begin(), s.sources.end(), [&](const Shaken& one) { return one.kind == kind && one.name == name; }))
        s.sources.push_back({ name, kind });
}

void note(const char* what, world::IObject* source, float far, float power, float felt)
{
    if (std::FILE* const file = journal())
    {
        std::fprintf(file, "%.3f;%s;%s;%.1f;%.2f;%.2f;;;;;\n", s.clock, what, source && source->getTemplate() ? source->getTemplate()->getName().c_str() : "", far, power, felt);
        std::fflush(file);
    }
}

void shake(Mat4& view, world::IPlayer& player, double seconds)
{
    const float dt = static_cast<float>((std::max)(0.0, seconds));
    const bool  sees = looksOut(player);
    s.shown = Angles();
    s.clock += dt;
    const Moves others = frame(player, sees, dt);
    if (!sees)
    {
        s.shaker.clear();
        return;
    }
    if (functions::on(functions::FeelShake))
    {
        const Vec3 where = { view.m[12], view.m[13], view.m[14] };
        if (!s.vehicles.empty() && counts())
            rolls(player, where, dt);
        if (s.trialLeft > 0.0f)
        {
            const float near = part(s.trialFar, s.trial.whole, s.trial.gone);
            s.trialLeft -= dt;
            s.shaker.hum(degrees(arrives(s.trial.power * near * near, feels(player), OfVehicle, false)), s.trial.frequency);
        }
        s.shaker.step(dt);
    }
    else
        s.shaker.clear();
    Angles now = s.shaker.still() ? Angles() : s.shaker.angles();
    now.roll += others.roll;
    now.side += others.side;
    now.rise += others.rise;
    if (s.amount <= 0 || (now.roll == 0.0f && now.side == 0.0f && now.rise == 0.0f))
        return;
    const float share = 0.01f * static_cast<float>(s.amount);
    now.roll *= share;
    now.side *= share;
    now.rise *= share;
    s.shown = zoomed(now, player.getFov(), player.getCamera()->getActiveFOV());
    turn(view.m, s.shown);
    if (std::FILE* const file = journal())
        std::fprintf(file, "%.3f;picture;;;;;;;%.3f;%.3f;%.3f\n", s.clock, s.shown.roll, s.shown.side, s.shown.rise);
}

void turned(Mat4& camera)
{
    deathStands(camera);                    // docs/death-camera.md
    turn(camera.m, s.shown);
}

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

const std::vector<Shaken>& sources() { return s.sources; }
bool workshop() { return s.workshop; }
void setWorkshop(bool there) { s.workshop = there; }

void attempt(const Shaken& source, float distance)
{
    world::IPlayer* const player = self();
    if (!player || !looksOut(*player))
        return;
    if (source.kind == Stuns)
        return attemptStun(source.name.c_str(), distance);
    if (source.kind == Hits)
        return attemptHit(source.name.c_str(), 25.0f, 0.8f);
    if (source.kind == Frightens)
        return attemptPressed(source.name.c_str(), 100.0f);
    if (source.kind == Passes)
    {
        const Rumble* const rumble = rumbleNamed(source.name);
        s.trial = rumble ? *rumble : Rumble();
        s.trialFar = distance;
        s.trialLeft = rumble && rumble->active ? 2.0f : 0.0f;
        return;
    }
    const Blow* const blow = blowNamed(source.name);
    const float       from[2] = { 0.3f, 0.95f };
    if (blow && blow->active)
        s.shaker.add(degrees(arrives(blow->power * part(distance, blow->whole, blow->gone), feels(*player), OfBlast, false)), blow->time, blow->axes, from, 0.0f);
}

void levelEnds()
{
    deathEnds();
    s.sources.clear();
    s.trialLeft = 0.0f;
    s.shaker.clear();
    s.shown = Angles();
    s.vehicles.clear();
}

#endif // !DEDICATED

} // namespace feel
} // namespace hfe
} // namespace dice
