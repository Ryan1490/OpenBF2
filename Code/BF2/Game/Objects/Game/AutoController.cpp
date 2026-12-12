// [CHOSEN, not recovered] AIX build: BF2142's autoControllers - see AutoController.h.
#include "AutoController.h"

#include "PlayerControlObject.h"
#include "RotationalBundle.h"
#include "../PlayerControlObjectTemplate.h"
#include "../RotationalBundleTemplate.h"
#include "../Weapons/GenericFireArm.h"
#include "../Weapons/FireComponents/FireComp.h"
#include "../IObject.h"
#include "../IObjectTemplate.h"
#include "../IPlayer.h"
#include "../../IGameLogic.h"
#include "../../../Scene/Object/PlayerManager.h"
#include "../../../Scene/Object/ObjectTypes/Game/IPlayerControlObject.h"
#include "../../../Core/System.h"
#include "../../../Core/Ids.h"
#include "../../../Core/ConsoleObjectMacro.h"
#include "../../../IO/Input/Input.h"

#include <cctype>
#include <cmath>
#include <cstdarg>
#include <cstdio>
#include <algorithm>
#include <map>
#include <string>
#include <vector>

namespace dice {
namespace hfe {
namespace world {

namespace {

std::string lowered(const std::string& text)
{
    std::string out(text);
    for (std::string::size_type i = 0; i < out.size(); ++i)
        out[i] = static_cast<char>(std::tolower(static_cast<unsigned char>(out[i])));
    return out;
}

std::map<std::string, AutoControllerTemplate>& registry()
{
    static std::map<std::string, AutoControllerTemplate> templates;
    return templates;
}

AutoControllerTemplate* g_activeAutoController = 0;

} // namespace

// AIX diagnostics: AutoController.log beside the process working directory.
void autoControllerLog(const char* format, ...)
{
    static std::FILE* file = 0;
    static bool opened = false;
    if (!opened)
    {
        opened = true;
        file = std::fopen("AutoController.log", "w");
    }
    if (!file)
        return;
    std::fprintf(file, "[%9.2f] ", WorldPref::getWorldTime());
    va_list args;
    va_start(args, format);
    std::vfprintf(file, format, args);
    va_end(args);
    std::fputc('\n', file);
    std::fflush(file);
}

namespace {

const float kDegrees = 57.295776f;
const float kSteerTime = 0.15f;         // seconds the proportional steering aims to close an error in
const double kSearchPeriod = 0.25;      // seconds between target searches
const int kMaxRayTestsPerSearch = 4;

inline float clampf(float value, float low, float high)
{
    return value < low ? low : (value > high ? high : value);
}

inline float signOf(float value)
{
    return value > 0.0f ? 1.0f : (value < 0.0f ? -1.0f : 0.0f);
}

// Row-vector convention, as the engine's absolute transforms: p' = p * M.
Vec3 transformPoint(const Mat4& m, const Vec3& p)
{
    Vec3 out;
    out.x = p.x * m.m[0] + p.y * m.m[4] + p.z * m.m[8]  + m.m[12];
    out.y = p.x * m.m[1] + p.y * m.m[5] + p.z * m.m[9]  + m.m[13];
    out.z = p.x * m.m[2] + p.y * m.m[6] + p.z * m.m[10] + m.m[14];
    return out;
}

// The point aimed at on a player's controlled object: its root, raised to chest height.
Vec3 aimPointOf(IObject* root)
{
    Vec3 point = root->getAbsolutePosition();
    point.y += root->getTemplate()->getClassID() == CID_SoldierTemplate ? 0.9f : 1.0f;
    return point;
}

bool canSee(const Vec3& eye, const Vec3& point, const IObject* self, const IObject* targetRoot)
{
    IObject* hit = 0;
    Vec3 hitPoint;
    hitPoint.x = hitPoint.y = hitPoint.z = 0.0f;
    if (!checkIfRayHitAnyObjectOrGround(eye, point, self, hit, true, false, false, &hitPoint))
        return true;
    return hit && getRootParent(hit) == targetRoot;
}

// Console bindings.
void consoleCreate(std::string name)
{
    AutoControllerTemplate& entry = registry()[lowered(name)];
    entry = AutoControllerTemplate();
    entry.name = name;
    g_activeAutoController = &entry;
    autoControllerLog("template created: %s", name.c_str());
}

void consoleActive(std::string name)
{
    std::map<std::string, AutoControllerTemplate>::iterator it = registry().find(lowered(name));
    g_activeAutoController = it == registry().end() ? 0 : &it->second;
}

#define AIX_AC_SETTER(field, T) \
    void consoleSet_##field(T value) { if (g_activeAutoController) g_activeAutoController->field = value; }
AIX_AC_SETTER(operatesAlone, bool)
AIX_AC_SETTER(scanningSpeed, float)
AIX_AC_SETTER(fov, float)
AIX_AC_SETTER(accuracy, float)
AIX_AC_SETTER(viewDistance, float)
AIX_AC_SETTER(reactionTime, float)
AIX_AC_SETTER(targetLostTimeout, float)
AIX_AC_SETTER(maxTrackingInput, float)
AIX_AC_SETTER(scanningInputScale, float)
AIX_AC_SETTER(checkLineOfFire, bool)
AIX_AC_SETTER(allowTakeOver, bool)
AIX_AC_SETTER(simpleFirePlan, bool)
AIX_AC_SETTER(useSiren, bool)
AIX_AC_SETTER(sendFireWarning, bool)
AIX_AC_SETTER(reportEnemiesToTeam, bool)
AIX_AC_SETTER(neverAttackDeployer, bool)
AIX_AC_SETTER(onlyAttackNetworkBattlefieldObjects, bool)
AIX_AC_SETTER(reloadOnTeamChange, bool)
AIX_AC_SETTER(discoverCloakedEnemiesDistance, float)
AIX_AC_SETTER(flipOutAtHealth, float)
AIX_AC_SETTER(scanningSpeedWhenFlippingOut, float)
#undef AIX_AC_SETTER

// The list GameLogicObjTemplBFModule::init hands to the console (objTemplGameConsoleObjects):
// a tag of our own would never be registered.
const char* const kAutoControllerConsoleTag = "world.objTemplGame";

} // namespace

const AutoControllerTemplate* findAutoControllerTemplate(const std::string& name)
{
    std::map<std::string, AutoControllerTemplate>::const_iterator it = registry().find(lowered(name));
    return it == registry().end() ? 0 : &it->second;
}

struct AutoControllerState
{
    int    targetPlayerId = -1;
    Vec3   lastSeen;
    double lastSeenTime = 0.0;
    double acquiredTime = 0.0;
    double nextSearchTime = 0.0;
    double nextLogTime = 0.0;
    float  scanDirection = 1.0f;
    bool   targetVisible = false;
    // Weapons currently held on fire; children of the owning PCO, so they live as long as it.
    std::vector<GenericFireArm*> firingWeapons;

    AutoControllerState() { lastSeen.x = lastSeen.y = lastSeen.z = 0.0f; }
};

void destroyAutoControllerState(AutoControllerState* state)
{
    delete state;
}

// Ends a burst: message 9 stops the weapon, the forced-fire flag goes back to retail's value.
void PlayerControlObject::stopAutoControllerFire()
{
    if (!m_autoController)
        return;
    std::vector<GenericFireArm*>& weapons = m_autoController->firingWeapons;
    for (std::vector<GenericFireArm*>::iterator it = weapons.begin(); it != weapons.end(); ++it)
    {
        (*it)->handleMessage(static_cast<TemplateMessage>(9), 0, false);
        (*it)->m_byte208 = false;
    }
    weapons.clear();
}

void PlayerControlObject::updateAutoController(const AutoControllerTemplate* act, float deltaTime)
{
    // Seated players always take precedence over the controller.
    if (isOccupied())
    {
        stopAutoControllerFire();
        return;
    }
    if (!m_autoController)
    {
        m_autoController = new AutoControllerState();
        autoControllerLog("first update: object %s (%p) controller %s team %d operatesAlone %d inputObjects %u weapons %u",
                          getTemplate()->getName().c_str(), static_cast<void*>(this), act->name.c_str(), getTeam(),
                          act->operatesAlone ? 1 : 0, static_cast<unsigned>(m_playerInputObjects.size()),
                          static_cast<unsigned>(m_weapons.size()));
    }

    // The team the controller fights for: the object's own, or the team of whoever sits in
    // another seat of the same vehicle when it may not operate alone.
    int team = 0;
    IObject* const root = getRootParent(this);
    if (act->operatesAlone)
    {
        team = getTeam();
    }
    else if (root)
    {
        IPlayerControlObject* const rootPco =
            static_cast<IPlayerControlObject*>(root->queryInterface(IID_IPlayerControlObject));
        if (rootPco)
        {
            std::map<int, IPlayerControlObject*>* const seats = rootPco->getPcos();
            for (std::map<int, IPlayerControlObject*>::iterator it = seats->begin();
                 it != seats->end(); ++it)
            {
                IPlayerControlObject* const seat = it->second;
                if (!seat || seat->queryInterface(IID_IObject) == static_cast<IObject*>(this))
                    continue;
                if (seat->isOccupied() && seat->getOccupingPlayer())
                {
                    team = seat->getOccupingPlayer()->getTeam();
                    break;
                }
            }
        }
    }
    AutoControllerState& state = *m_autoController;
    const double now = WorldPref::getWorldTime();
    const bool logNow = now >= state.nextLogTime;
    if (logNow)
        state.nextLogTime = now + 2.0;
    if (team == 0)
    {
        if (logNow)
            autoControllerLog("%s (%p): no team, idle", getTemplate()->getName().c_str(), static_cast<void*>(this));
        stopAutoControllerFire();
        return;
    }

    // The weapon: its position is the eye, its forward the current aim.
    IObject* weaponObject = getActiveWeapon(0);
    if (!weaponObject && !m_weapons.empty())
        weaponObject = m_weapons.front();
    IObject* const aimObject = weaponObject ? weaponObject : static_cast<IObject*>(this);
    const Vec3 eye = aimObject->getAbsolutePosition();
    const Mat4& aimTransform = aimObject->getAbsoluteTransformation();
    Vec3 forward;
    forward.x = aimTransform.m[8]; forward.y = aimTransform.m[9]; forward.z = aimTransform.m[10];

    // Target search and tracking.
    IObject* targetRoot = 0;
    Vec3 targetPoint;
    targetPoint.x = targetPoint.y = targetPoint.z = 0.0f;
    if (!act->simpleFirePlan)
    {
        IPlayer* current = state.targetPlayerId >= 0
            ? playerManager->getPlayerFromId(state.targetPlayerId) : 0;
        if (current && (!current->getIsAlive() || current->getTeam() == team || !current->getVehicle()))
            current = 0;
        if (current)
        {
            targetRoot = getRootParent(current->getVehicle());
            targetPoint = aimPointOf(targetRoot);
            const float dx = targetPoint.x - eye.x, dy = targetPoint.y - eye.y, dz = targetPoint.z - eye.z;
            const bool inRange = dx * dx + dy * dy + dz * dz <= act->viewDistance * act->viewDistance;
            state.targetVisible = inRange && canSee(eye, targetPoint, this, targetRoot);
            if (state.targetVisible)
            {
                state.lastSeen = targetPoint;
                state.lastSeenTime = now;
            }
            else if (now - state.lastSeenTime > act->targetLostTimeout)
            {
                current = 0;
            }
        }
        if (!current)
        {
            state.targetPlayerId = -1;
            state.targetVisible = false;
            targetRoot = 0;
            if (now >= state.nextSearchTime)
            {
                state.nextSearchTime = now + kSearchPeriod;
                // Nearest enemies first, inside the cone around the current horizontal aim.
                std::multimap<float, IPlayer*> candidates;
                const float forwardFlat = std::sqrt(forward.x * forward.x + forward.z * forward.z);
                const float halfFov = act->fov * 0.5f;
                const std::list<IPlayer*>& players = playerManager->getPlayers();
                for (std::list<IPlayer*>::const_iterator it = players.begin(); it != players.end(); ++it)
                {
                    IPlayer* const player = *it;
                    if (!player || !player->getIsAlive() || !player->getVehicle())
                        continue;
                    const int playerTeam = player->getTeam();
                    if (playerTeam == team || playerTeam == 0)
                        continue;
                    IObject* const candidateRoot = getRootParent(player->getVehicle());
                    if (!candidateRoot || candidateRoot == root)
                        continue;
                    const Vec3 point = aimPointOf(candidateRoot);
                    const float dx = point.x - eye.x, dy = point.y - eye.y, dz = point.z - eye.z;
                    const float distanceSq = dx * dx + dy * dy + dz * dz;
                    if (distanceSq > act->viewDistance * act->viewDistance)
                        continue;
                    if (halfFov < 180.0f && forwardFlat > 1e-4f)
                    {
                        float off = (std::atan2(dx, dz) - std::atan2(forward.x, forward.z)) * kDegrees;
                        if (off > 180.0f) off -= 360.0f; else if (off < -180.0f) off += 360.0f;
                        if (std::fabs(off) > halfFov)
                            continue;
                    }
                    candidates.insert(std::make_pair(distanceSq, player));
                }
                int tests = 0;
                for (std::multimap<float, IPlayer*>::iterator it = candidates.begin();
                     it != candidates.end() && tests < kMaxRayTestsPerSearch; ++it, ++tests)
                {
                    IObject* const candidateRoot = getRootParent(it->second->getVehicle());
                    const Vec3 point = aimPointOf(candidateRoot);
                    if (canSee(eye, point, this, candidateRoot))
                    {
                        state.targetPlayerId = it->second->getId();
                        state.targetVisible = true;
                        state.lastSeen = point;
                        state.lastSeenTime = now;
                        state.acquiredTime = now;
                        targetRoot = candidateRoot;
                        targetPoint = point;
                        break;
                    }
                }
            }
        }
    }
    const bool tracking = state.targetPlayerId >= 0;
    const Vec3 aimPoint = state.targetVisible ? targetPoint : state.lastSeen;

    // Every weapon of the seat that launches projectiles fires on its own, once aligned: a seat may
    // carry several mounts (the WASP's Phalanx and Sea Sparrow), each with its own bundles.
    std::vector<GenericFireArm*> guns;
    for (std::vector<IObject*>::iterator it = m_weapons.begin(); it != m_weapons.end(); ++it)
    {
        IObject* const object = *it;
        if (!object || object->getTemplate()->getClassID() != CID_GenericFireArmTemplate)
            continue;
        GenericFireArm* const gun = static_cast<GenericFireArm*>(object);
        if (gun->m_fireComp && gun->m_fireComp->launchesProjectiles(0))
            guns.push_back(gun);
    }
    const bool engaging = act->simpleFirePlan
        || (tracking && state.targetVisible && now - state.acquiredTime >= act->reactionTime);
    std::vector<GenericFireArm*> wantGuns;
    for (std::vector<GenericFireArm*>::iterator it = guns.begin(); it != guns.end(); ++it)
    {
        GenericFireArm* const gun = *it;
        bool aligned = act->simpleFirePlan;
        if (!aligned && engaging)
        {
            const Vec3 gunPos = gun->getAbsolutePosition();
            const Mat4& gunTransform = gun->getAbsoluteTransformation();
            const float fx = gunTransform.m[8], fy = gunTransform.m[9], fz = gunTransform.m[10];
            const float dx = aimPoint.x - gunPos.x, dy = aimPoint.y - gunPos.y, dz = aimPoint.z - gunPos.z;
            const float distance = std::sqrt(dx * dx + dy * dy + dz * dz);
            const float forwardLength = std::sqrt(fx * fx + fy * fy + fz * fz);
            if (distance > 1e-3f && forwardLength > 1e-3f && distance <= act->viewDistance)
            {
                const float cosine = (dx * fx + dy * fy + dz * fz) / (distance * forwardLength);
                const float angle = std::acos(clampf(cosine, -1.0f, 1.0f)) * kDegrees;
                float tolerance = std::atan2(3.0f, distance) * kDegrees;
                if (tolerance < 1.5f) tolerance = 1.5f;
                tolerance /= act->accuracy > 0.25f ? act->accuracy : 0.25f;
                aligned = angle <= tolerance;
            }
        }
        if (aligned)
            wantGuns.push_back(gun);
    }
    const bool wantFire = !wantGuns.empty();

    // Steering. Several bundles may read the same input (both WASP mounts read the mouse), so
    // the shared input only carries the common part; each steerable bundle then receives its own
    // correction directly - RotationalBundle keeps the last input it was handed. Their speed
    // limits, acceleration and rotation limits stay authoritative.
    struct BundleSteer { RotationalBundle* bundle; io::PlayerInputMap yaw, pitch, roll; float yawValue, pitchValue, rollValue; };
    std::vector<BundleSteer> steers;
    io::PlayerInput& input = m_unmannedInput;
    for (int i = 0; i < 64; ++i) input.inputs[i] = 0.0f;
    input.mappingFlags = 0;
    const float trackingClamp = act->maxTrackingInput > 0.0f ? act->maxTrackingInput : 1.0f;
    for (std::list<IObject*>::iterator it = m_playerInputObjects.begin(); it != m_playerInputObjects.end(); ++it)
    {
        IObject* const object = *it;
        if (!object || object->getTemplate()->getClassID() != CID_RotationalBundleTemplate)
            continue;
        RotationalBundle* const bundle = static_cast<RotationalBundle*>(object);
        const RotationalBundleTemplate* const t =
            static_cast<const RotationalBundleTemplate*>(object->getTemplate());
        BundleSteer steer = { bundle, t->getInputToYaw(), t->getInputToPitch(), t->getInputToRoll(), 0.0f, 0.0f, 0.0f };
        const bool canYaw = steer.yaw != io::PINone && t->m_maxSpeed.x != 0.0f && t->m_acceleration.x != 0.0f;
        const bool canPitch = steer.pitch != io::PINone && t->m_maxSpeed.y != 0.0f && t->m_acceleration.y != 0.0f;
        // A roll axis bound to the fire button (a Phalanx barrel) spins while firing.
        const bool spinsOnFire = steer.roll == io::PIFire && t->m_maxSpeed.z != 0.0f;
        if (!canYaw) steer.yaw = io::PINone;
        if (!canPitch) steer.pitch = io::PINone;
        if (!spinsOnFire) steer.roll = io::PINone;
        if (!canYaw && !canPitch && !spinsOnFire)
            continue;

        if (spinsOnFire)
            steer.rollValue = wantFire ? 1.0f : 0.0f;
        if (tracking)
        {
            // Relative forward is (sin yaw, -sin pitch, cos pitch): the error is read in the
            // bundle's own frame, so it is the remaining rotation on each axis.
            const Vec3 local = transformPoint(object->getInvAbsoluteTransformation(), aimPoint);
            if (canYaw)
            {
                const float error = std::atan2(local.x, local.z) * kDegrees;
                steer.yawValue = clampf(error / (std::fabs(t->m_maxSpeed.x) * kSteerTime) * signOf(t->m_acceleration.x),
                                        -trackingClamp, trackingClamp);
            }
            if (canPitch)
            {
                const float flat = std::sqrt(local.x * local.x + local.z * local.z);
                const float error = std::atan2(-local.y, flat) * kDegrees;
                steer.pitchValue = clampf(error / (std::fabs(t->m_maxSpeed.y) * kSteerTime) * signOf(t->m_acceleration.y),
                                          -trackingClamp, trackingClamp);
            }
        }
        else if (!act->simpleFirePlan)
        {
            // Sweep with scanningSpeed as the yaw input, turning back at the yaw limits when the
            // bundle has any; pitch returns to level, slowed by scanningInputScale.
            const Vec3& rotation = bundle->getCurrentRotation();
            if (canYaw)
            {
                const float low = t->m_minRotation.x, high = t->m_maxRotation.x;
                if (low != high)
                {
                    if (state.scanDirection > 0.0f && rotation.x >= high - 1.0f) state.scanDirection = -1.0f;
                    else if (state.scanDirection < 0.0f && rotation.x <= low + 1.0f) state.scanDirection = 1.0f;
                }
                steer.yawValue = state.scanDirection * act->scanningSpeed * signOf(t->m_acceleration.x);
            }
            if (canPitch)
            {
                const float value = -rotation.y / (std::fabs(t->m_maxSpeed.y) * 0.5f) * signOf(t->m_acceleration.y);
                steer.pitchValue = clampf(value, -1.0f, 1.0f) * act->scanningInputScale;
            }
        }
        if (steer.yaw != io::PINone)   { input.setInputIsMapped(steer.yaw, true);   input.inputs[steer.yaw] = steer.yawValue; }
        if (steer.pitch != io::PINone) { input.setInputIsMapped(steer.pitch, true); input.inputs[steer.pitch] = steer.pitchValue; }
        if (steer.roll != io::PINone)  { input.setInputIsMapped(steer.roll, true);  input.inputs[steer.roll] = steer.rollValue; }
        steers.push_back(steer);
    }
    handlePlayerInput(0, input, deltaTime, 0);
    for (std::vector<BundleSteer>::iterator it = steers.begin(); it != steers.end(); ++it)
    {
        io::PlayerInput own = input;
        for (int i = 0; i < 64; ++i) own.inputs[i] = 0.0f;
        own.mappingFlags = 0;
        if (it->yaw != io::PINone)   { own.setInputIsMapped(it->yaw, true);   own.inputs[it->yaw] = it->yawValue; }
        if (it->pitch != io::PINone) { own.setInputIsMapped(it->pitch, true); own.inputs[it->pitch] = it->pitchValue; }
        if (it->roll != io::PINone)  { own.setInputIsMapped(it->roll, true);  own.inputs[it->roll] = it->rollValue; }
        it->bundle->handlePlayerInput(0, own, deltaTime, 0);
    }

    if (logNow)
    {
        std::string firingNames;
        for (std::vector<GenericFireArm*>::iterator it = wantGuns.begin(); it != wantGuns.end(); ++it)
            firingNames += (firingNames.empty() ? "" : ",") + (*it)->getTemplate()->getName();
        autoControllerLog("%s (%p): team %d players %u target %d visible %d guns %u firing [%s] bundles %u",
                          getTemplate()->getName().c_str(), static_cast<void*>(this), team,
                          static_cast<unsigned>(playerManager->getPlayers().size()), state.targetPlayerId,
                          state.targetVisible ? 1 : 0, static_cast<unsigned>(guns.size()), firingNames.c_str(),
                          static_cast<unsigned>(steers.size()));
    }

    // Firing: an unoccupied seat's weapons are disabled (m_itemEnabled false) and drop every fire
    // message, so they are enabled while a target is tracked (delayToUse runs out meanwhile), as the
    // artillery does (ArtilleryEvent). Each gun is forced to accept fire without a button, started
    // with message 7, held with 8 and released with 9.
    if (tracking || act->simpleFirePlan)
        for (std::vector<GenericFireArm*>::iterator it = guns.begin(); it != guns.end(); ++it)
            (*it)->enableWeapon();
    std::vector<GenericFireArm*>& firing = state.firingWeapons;
    for (std::vector<GenericFireArm*>::iterator it = firing.begin(); it != firing.end();)
    {
        if (std::find(wantGuns.begin(), wantGuns.end(), *it) == wantGuns.end())
        {
            (*it)->handleMessage(static_cast<TemplateMessage>(9), 0, false);
            (*it)->m_byte208 = false;
            it = firing.erase(it);
        }
        else
        {
            (*it)->handleMessage(static_cast<TemplateMessage>(8), 0, false);
            ++it;
        }
    }
    for (std::vector<GenericFireArm*>::iterator it = wantGuns.begin(); it != wantGuns.end(); ++it)
    {
        if (std::find(firing.begin(), firing.end(), *it) != firing.end())
            continue;
        GenericFireArm* const gun = *it;
        gun->setPlayer(0);
        gun->m_byte208 = true;
        autoControllerLog("%s (%p): fire start with %s", getTemplate()->getName().c_str(),
                          static_cast<void*>(this), gun->getTemplate()->getName().c_str());
        gun->handleMessage(static_cast<TemplateMessage>(7), 0, false);
        firing.push_back(gun);
    }
}

} // namespace world

// autoControllerTemplate.create <name>, .active <name>, then one setter per property.
BF2_CONSOLE_OBJECT("autoControllerTemplate", 2, 0)
BF2_CONSOLE_METHOD_1_STATIC_ACTIVE(create, world::consoleCreate, true, std::string, world::kAutoControllerConsoleTag)
BF2_CONSOLE_METHOD_1_STATIC_ACTIVE(active, world::consoleActive, true, std::string, world::kAutoControllerConsoleTag)
#define AIX_AC_BIND(field, T) \
    BF2_CONSOLE_METHOD_1_STATIC_ACTIVE(field, world::consoleSet_##field, world::g_activeAutoController != 0, T, \
        world::kAutoControllerConsoleTag)
AIX_AC_BIND(operatesAlone, bool)
AIX_AC_BIND(scanningSpeed, float)
AIX_AC_BIND(fov, float)
AIX_AC_BIND(accuracy, float)
AIX_AC_BIND(viewDistance, float)
AIX_AC_BIND(reactionTime, float)
AIX_AC_BIND(targetLostTimeout, float)
AIX_AC_BIND(maxTrackingInput, float)
AIX_AC_BIND(scanningInputScale, float)
AIX_AC_BIND(checkLineOfFire, bool)
AIX_AC_BIND(allowTakeOver, bool)
AIX_AC_BIND(simpleFirePlan, bool)
AIX_AC_BIND(useSiren, bool)
AIX_AC_BIND(sendFireWarning, bool)
AIX_AC_BIND(reportEnemiesToTeam, bool)
AIX_AC_BIND(neverAttackDeployer, bool)
AIX_AC_BIND(onlyAttackNetworkBattlefieldObjects, bool)
AIX_AC_BIND(reloadOnTeamChange, bool)
AIX_AC_BIND(discoverCloakedEnemiesDistance, float)
AIX_AC_BIND(flipOutAtHealth, float)
AIX_AC_BIND(scanningSpeedWhenFlippingOut, float)
#undef AIX_AC_BIND

} // namespace hfe
} // namespace dice
