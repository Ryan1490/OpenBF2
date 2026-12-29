// [CHOSEN, not recovered] docs/death-camera.md. The contract is in the header; how the view goes on in time is DeathRules.
#include "DeathEngine.h"

#if !DEDICATED

#include "DeathRules.h"
#include "ShakeComponents.h"
#include "FeelShared.h"

#include "../Common/OpenBF2Channel.h"
#include "../Functions/FunctionEngine.h"
#include "../IGameLogic.h"
#include "../Kits/SpawnCamera.h"
#include "../Objects/Game/Soldier.h"
#include "../Objects/Game/SoldierTemplate.h"
#include "../Objects/GameLogicComp/IArmorGLComp.h"
#include "../Objects/ICameraObject.h"
#include "../Objects/IObject.h"
#include "../Objects/IObjectTemplate.h"
#include "../Objects/IPlayer.h"
#include "../Objects/ObjectLayoutAccess.h"
#include "../../Animation/BoneAnimation/BoneManager.h"
#include "../../Animation/BoneAnimation/Skeleton.h"
#include "../../Core/Ids.h"
#include "../../Core/System.h"
#include "../Utility/Vars.h"
#include "../../Core/WeakPtr.h"
#include "../../Physics/HeightmapCluster.h"
#include "../../RendMisc/FeelLook.h"
#include "../../Scene/Object/ObjectManager.h"
#include "../../Scene/Object/ObjectPredicator.h"
#include "../../Scene/Object/PlayerManager.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>

namespace dice {
namespace hfe {
namespace world { extern IBase* heightmapCluster; }                      // Core/Globals.cpp
namespace feel {

namespace {

const int    kTraces = 6;                   // CameraViewMode: the camera of the dead goes round his body
const float  kPi = 3.14159265f;
const double kFresh = 0.4;                  // seconds between what has killed him and the word of it

struct
{
    LastView view;
    int      manner = 2;
    double   clock = 0.0;                   // of the pictures
    WeakPtr<world::IObject> body, vehicle;
    Fall     onFoot, inVehicle;             // of the last ones that he had
    bool     has = false, sits = false;     // his body has the component; he was in a vehicle
    bool     died = false;                  // a picture of him dead has been made since he lived
    bool     lives = false;
    float    radius = 0.0f, life = 100.0f, lost = 0.0f;
    Point    middle = { 0.0f, 0.0f, 0.0f };
    float    facing = 0.0f;                 // where he looked when he still stood
    double   burstAt = -1000.0, struckAt = -1000.0;
    float    angle = 0.0f, mouse[2] = { 0.0f, 0.0f };
    bool     skips = false, ours = false, looks = false;
    Mat4     shown = Mat4::getIdentity();
} s;

// BF2_DEATH_LOG=<file>: each picture of ours, and the microseconds that it took, for our own trials.
std::FILE* journal()
{
    static const char* const path = std::getenv("BF2_DEATH_LOG");
    static std::FILE* const  file = path && *path ? std::fopen(path, "w") : 0;
    static bool              s_begun = false;
    if (file && !s_begun)
        std::fputs("seconds;alive;down;cause;x;y;z;yaw;pitch;roll;dark;black;left;leaves;us;skullY;skullYaw;skullPitch;skullRoll\n", file);
    s_begun = true;
    return file;
}

world::IPlayer* self() { return world::playerManager ? world::playerManager->getLocalHumanPlayer() : 0; }

bool counts()
{
    return functions::on(functions::FeelDeath) && gameLogic && gameLogic->getGameStatus() == GameStatus_Playing
           && (gameLogic->isServer() || openbf2_channel::clientServerCapabilities() != 0);
}

// Walls, ground, vehicles and wrecks; nobody who walks or lies about, nothing that he has dropped, and not what he sat in.
class Solid : public world::ObjectPredicator
{
public:
    explicit Solid(const world::IObject* own) : m_own(own) {}
    virtual bool predicate(world::IObject* object)
    {
        const world::IObjectTemplate* const made = object ? object->getTemplate() : 0;
        const unsigned int kind = made ? made->getClassID() : 0;
        return made && kind != world::CID_SoldierTemplate && kind != world::CID_KitTemplate && kind != world::CID_GenericProjectileTemplate && kind != world::CID_GenericFireArmTemplate
               && kind != world::CID_FreeCameraTemplate && (!m_own || world::getRootParent(object) != m_own);
    }
    virtual unsigned int getFlags() const { return 0; }
    virtual bool         performCulling(world::IObject*) { return true; }

private:
    const world::IObject* const m_own;
};

float sea() { return world::heightmapCluster ? static_cast<world::IHeightmapCluster*>(world::heightmapCluster)->getSeaWaterLevel() : -1.0e6f; }

mapviews::Met meets(const Point& from, const Point& way, float reach, const world::IObject* own, bool wet)
{
    mapviews::Met met = { mapviews::Sky, reach };
    if (!world::objectManager)
        return met;
    const Vec3 start = { from.x, from.y, from.z }, along = { way.x * reach, way.y * reach, way.z * reach };
    world::IObject* object = 0;
    Vec3  point = start, normal = { 0.0f, 0.0f, 0.0f };
    int   part = 0;
    Solid solid(own);
    if (world::objectManager->intersectLine(object, point, normal, part, start, along, &solid, false, false, true, false, 0))
    {
        const float x = point.x - start.x, y = point.y - start.y, z = point.z - start.z;
        met.what = object ? mapviews::Object : mapviews::Ground;
        met.distance = std::sqrt(x * x + y * y + z * z);
    }
    const float down = !wet && way.y < -0.0001f ? (sea() - start.y) / way.y : -1.0f;
    if (down > 0.0f && down < met.distance)
    {
        met.what = mapviews::Water;
        met.distance = down;
    }
    return met;
}

world::IArmorGLComp* armorOf(world::IObject* body)
{
    return body ? static_cast<world::IArmorGLComp*>(static_cast<void*>(world::object_detail::LayoutAccess::armorComponent(body))) : 0;
}

bool intoHead(const world::IObject& body, world::IArmorGLComp& armor)
{
    const world::SoldierTemplate* const made = static_cast<const world::SoldierTemplate*>(body.getTemplate());
    const int name = anim::BoneManager::getInstance().getBoneNameIndex("head");
    const int head = made && made->getSkeleton3P() && name >= 0 ? made->getSkeleton3P()->getBoneIndex(static_cast<short>(name)) : -1;
    return head >= 0 && armor.getLastHitBoneIndex() == head;
}

Cause causeOf(world::IObject* body, const Point& eyes)
{
    const bool struck = s.clock - s.struckAt < kFresh;
    if (s.clock - s.burstAt < kFresh)
        return Cause::Blast;
    if (eyes.y < sea() + 0.05f)
        return Cause::Water;
    world::IArmorGLComp* const armor = isSoldier(body) ? armorOf(body) : 0;
    return !struck ? Cause::Other : armor && intoHead(*body, *armor) ? Cause::Head : Cause::Shot;
}

// While he lives: what will have to be known of him when he does not.
void remembers(world::IPlayer& player, world::IObject* body)
{
    world::IObject* const seat = player.getVehicle();
    world::IObject* const whole = seat ? world::getRootParent(seat) : 0;
    const unsigned int    kind = whole && whole->getTemplate() ? whole->getTemplate()->getClassID() : 0;
    if (!s.body.get() || s.body.get() != body)
        s.body = body->getWeakPtr();
    const Fall* const own = fallOf(body);
    s.has = own != 0;
    if (own)
        s.onFoot = *own;
    s.sits = whole && whole != body && kind != world::CID_ParachuteTemplate && kind != world::CID_LadderContainerTemplate && kind != world::CID_ZiplineContainerTemplate && armorOf(whole) != 0;
    s.radius = 0.0f;
    if (s.sits)
    {
        const Fall* const its = fallOf(whole);
        if (s.vehicle.get() != whole)
            s.vehicle = whole->getWeakPtr();
        s.has = s.has || its;
        s.inVehicle = its ? *its : s.onFoot;
        if (!its)
            s.inVehicle.distance = 0.0f;    // the metres of a soldier are not the sizes of a vehicle
        s.radius = (std::min)(20.0f, (std::max)(1.5f, whole->getPhysicBoundingRadius()));
    }
    const Vec3& at = (s.sits ? whole : body)->getAbsolutePosition();
    s.middle = Point{ at.x, at.y, at.z };
    if (world::IArmorGLComp* const armor = armorOf(body))
    {
        const float whole2 = armor->getMaxHitPoints(), life = whole2 > 0.0f ? 100.0f * armor->getHitPoints() / whole2 : 100.0f;
        if (life > 0.5f)
            s.life = life;                  // what the last one has taken is all that was left
    }
}

} // anonymous namespace

int  deathManner() { return s.manner; }
void setDeathManner(int manner) { s.manner = (std::min)(2, (std::max)(0, manner)); }

void deathLooks(float right, float down)
{
    // As Soldier::handlePlayerInput reads it.
    static float* const across = Vars::getFloat("phy-soldier-look-factor-x", 5.0f);
    static float* const high = Vars::getFloat("phy-soldier-look-factor-y", 5.0f);
    s.mouse[0] += right * *across;
    s.mouse[1] -= down * *high;             // up is negative there
    s.looks = true;
}

void deathSkips() { s.skips = true; }

void deathBurst(const Vec3& at, float radius)
{
    world::IPlayer* const player = self();
    world::IObject* const body = player ? player->getDefaultVehicle() : 0;
    if (!body)
        return;
    const Vec3& here = body->getAbsolutePosition();
    const float x = here.x - at.x, y = here.y - at.y, z = here.z - at.z, far = std::sqrt(x * x + y * y + z * z);
    if (far > 1.3f * radius + 1.0f)
        return;
    s.burstAt = s.clock;
    if (far > 0.1f)
        s.angle = std::atan2(x, z);
}

void deathStruck(world::IPlayer& player, float angle)
{
    if (&player != self())
        return;
    s.struckAt = s.clock;
    s.angle = angle;
}

bool deathHas() { return s.ours; }

bool deathStands(Mat4& camera)
{
    if (s.ours)
        camera = s.shown;
    return s.ours;
}

bool deathWaits() { return s.has && counts() && (!s.died || s.view.leaves()); }

void deathVeil(FeelLook& look)
{
    look.awaited = look.awaited || functions::on(functions::FeelDeath);
    if (!s.ours || spawncamera::takes())
        return;
    const Veil veil = s.view.veil();
    look.dark = veil.dark;
    look.black = veil.black;
    look.grey = (std::max)(look.grey, veil.grey);
}

void deathEnds()
{
    const int manner = s.manner;
    s = decltype(s)();
    s.manner = manner;
}

void deathView(Mat4& camera, world::IPlayer& player, double seconds)
{
    const std::chrono::steady_clock::time_point begun = std::chrono::steady_clock::now();
    const float step = static_cast<float>((std::max)(0.0, (std::min)(seconds, 0.1)));
    s.clock += seconds;
    s.ours = false;
    const float mouse[2] = { s.mouse[0], s.mouse[1] };
    const bool  skips = s.skips, looks = s.looks;
    s.mouse[0] = s.mouse[1] = 0.0f;
    s.skips = s.looks = false;
    if (!counts() || player.getOverheadCameraEnabled())
    {
        s.view.clear();
        s.died = s.lives = s.has = false;
        return;
    }
    Moment                now;
    world::IObject* const body = player.getDefaultVehicle();
    now.alive = player.getIsAlive();
    now.down = now.alive && player.getIsManDown();
    now.eyes = standOf(camera.m);
    if (now.alive && !body)
        return;
    if (now.alive)
    {
        if (!now.down)
        {
            remembers(player, body);
            s.facing = std::atan2(camera.m[8], camera.m[10]);
        }
        s.died = false;
        s.lives = true;
    }
    else
        s.died = true;
    if (!s.has || (!now.alive && !s.lives && !s.view.has()))
    {
        s.view.clear();
        return;
    }
    if (now.down && isSoldier(body))
    {
        Mat4 head = Mat4::getIdentity();
        now.known = static_cast<world::Soldier*>(body)->headOfBody(head);
        if (now.known)
            now.head = standOf(head.m);
        const unsigned int last = player.getSpawnAtTick(), tick = static_cast<unsigned int>(WorldPref::getTickCount());
        now.left = last > tick ? static_cast<float>(last - tick) / 30.0f : 0.0f;
    }
    world::IObject* const lay = s.body.get();
    if (!s.sits && lay)                     // it may still roll down a slope
    {
        const Vec3& at = lay->getAbsolutePosition();
        s.middle = Point{ at.x, at.y, at.z };
    }
    now.body = s.middle;
    now.radius = s.sits ? s.radius : 0.0f;
    now.cause = causeOf(lay, now.known ? now.head.at : now.eyes.at);
    const float from = s.angle + kPi - s.facing;
    now.from[0] = std::sin(from);
    now.from[1] = std::cos(from);
    now.strength = s.life / 60.0f;
    now.mouse[0] = mouse[0];
    now.mouse[1] = mouse[1];
    now.skips = skips;
    now.looks = looks;
    const world::ICameraObject* const free = player.getCamera();
    now.flies = !now.alive && free && static_cast<int>(free->getViewMode()) != kTraces;

    const bool            wet = now.cause == Cause::Water;
    world::IObject* const own = s.sits ? s.vehicle.get() : 0;
    const Eye             eye = [own, wet](const Point& at, const Point& way, float reach) { return meets(at, way, reach, own, wet); };
    const Manner          manner = spawncamera::still() || s.manner == 0 ? Manner::Still : s.manner == 1 ? Manner::Soft : Manner::Whole;
    Stand                 seen;
    if (!s.view.step(now, s.sits ? s.inVehicle : s.onFoot, manner, eye, step, seen))
    {
        if (!now.alive)
            s.lives = false;
        return;
    }
    matrixOf(seen, camera.m);
    s.shown = camera;
    s.ours = true;
    if (std::FILE* const file = journal())
    {
        const Held held = heldOf(seen.turn), skull = heldOf(now.head.turn);
        const Veil veil = s.view.veil();
        std::fprintf(file, "%.3f;%d;%d;%d;%.2f;%.2f;%.2f;%.1f;%.1f;%.1f;%.2f;%.2f;%.1f;%d;%.1f;%.2f;%.1f;%.1f;%.1f\n", s.clock, now.alive, now.down, static_cast<int>(now.cause), seen.at.x, seen.at.y, seen.at.z, held.yaw, held.pitch,
                     held.roll, veil.dark, veil.black, now.left, s.view.leaves(),
                     std::chrono::duration<double, std::micro>(std::chrono::steady_clock::now() - begun).count(), now.head.at.y, skull.yaw, skull.pitch, skull.roll);
        std::fflush(file);
    }
}

} // namespace feel
} // namespace hfe
} // namespace dice

#endif // !DEDICATED
