// [CHOSEN, not recovered] AIX build: BF2142's autoControllers - see AutoController.h.
#include "AutoController.h"

#include "PlayerControlObject.h"
#include "RotationalBundle.h"
#include "../PlayerControlObjectTemplate.h"
#include "../RotationalBundleTemplate.h"
#include "../Weapons/GenericFireArm.h"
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
#include <map>
#include <string>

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
    bool   firing = false;
    GenericFireArm* firingWeapon = 0;   // a child of the owning PCO, so it lives as long as it

    AutoControllerState() { lastSeen.x = lastSeen.y = lastSeen.z = 0.0f; }
};

void destroyAutoControllerState(AutoControllerState* state)
{
    delete state;
}

// Ends a burst: message 9 stops the weapon, the forced-fire flag goes back to retail's value.
void PlayerControlObject::stopAutoControllerFire()
{
    if (!m_autoController || !m_autoController->firing)
        return;
    GenericFireArm* const weapon = m_autoController->firingWeapon;
    if (weapon)
    {
        weapon->handleMessage(static_cast<TemplateMessage>(9), 0, false);
        weapon->m_byte208 = false;
    }
    m_autoController->firing = false;
    m_autoController->firingWeapon = 0;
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

    // Decide on firing before steering, so the scale applies to non-firing input only.
    bool wantFire = act->simpleFirePlan;
    if (!wantFire && tracking && state.targetVisible && now - state.acquiredTime >= act->reactionTime)
    {
        const float dx = aimPoint.x - eye.x, dy = aimPoint.y - eye.y, dz = aimPoint.z - eye.z;
        const float distance = std::sqrt(dx * dx + dy * dy + dz * dz);
        const float forwardLength = std::sqrt(forward.x * forward.x + forward.y * forward.y + forward.z * forward.z);
        if (distance > 1e-3f && forwardLength > 1e-3f)
        {
            const float cosine = (dx * forward.x + dy * forward.y + dz * forward.z) / (distance * forwardLength);
            const float angle = std::acos(clampf(cosine, -1.0f, 1.0f)) * kDegrees;
            float tolerance = std::atan2(1.0f, distance) * kDegrees;
            if (tolerance < 1.0f) tolerance = 1.0f;
            tolerance /= act->accuracy > 0.25f ? act->accuracy : 0.25f;
            wantFire = angle <= tolerance;
        }
    }

    // Steering: each rotational bundle that reads player input is driven through its own
    // mapped inputs, so its speed limits, acceleration and limits stay authoritative.
    io::PlayerInput& input = m_unmannedInput;
    for (int i = 0; i < 64; ++i) input.inputs[i] = 0.0f;
    input.mappingFlags = 0;
    const float trackingClamp = act->maxTrackingInput > 0.0f ? act->maxTrackingInput : 1.0f;
    // scanningInputScale slows the sweep only; tracking a target runs at full input.
    const float scale = (tracking || wantFire) ? 1.0f : act->scanningInputScale;
    for (std::list<IObject*>::iterator it = m_playerInputObjects.begin(); it != m_playerInputObjects.end(); ++it)
    {
        IObject* const object = *it;
        if (!object || object->getTemplate()->getClassID() != CID_RotationalBundleTemplate)
            continue;
        RotationalBundle* const bundle = static_cast<RotationalBundle*>(object);
        const RotationalBundleTemplate* const t =
            static_cast<const RotationalBundleTemplate*>(object->getTemplate());
        const io::PlayerInputMap yawInput = t->getInputToYaw();
        const io::PlayerInputMap pitchInput = t->getInputToPitch();
        const bool canYaw = yawInput != io::PINone && t->m_maxSpeed.x != 0.0f && t->m_acceleration.x != 0.0f;
        const bool canPitch = pitchInput != io::PINone && t->m_maxSpeed.y != 0.0f && t->m_acceleration.y != 0.0f;
        if (!canYaw && !canPitch)
            continue;

        if (tracking || act->simpleFirePlan)
        {
            if (act->simpleFirePlan && !tracking)
                continue;
            // Relative forward is (sin yaw, -sin pitch, cos pitch): the error is read in the
            // bundle's own frame, so it is the remaining rotation on each axis.
            const Vec3 local = transformPoint(object->getInvAbsoluteTransformation(), aimPoint);
            if (canYaw)
            {
                const float error = std::atan2(local.x, local.z) * kDegrees;
                const float value = error / (std::fabs(t->m_maxSpeed.x) * kSteerTime) * signOf(t->m_acceleration.x);
                input.setInputIsMapped(yawInput, true);
                input.inputs[yawInput] = clampf(value, -trackingClamp, trackingClamp) * scale;
            }
            if (canPitch)
            {
                const float flat = std::sqrt(local.x * local.x + local.z * local.z);
                const float error = std::atan2(-local.y, flat) * kDegrees;
                const float value = error / (std::fabs(t->m_maxSpeed.y) * kSteerTime) * signOf(t->m_acceleration.y);
                input.setInputIsMapped(pitchInput, true);
                input.inputs[pitchInput] = clampf(value, -trackingClamp, trackingClamp) * scale;
            }
        }
        else
        {
            const Vec3& rotation = bundle->getCurrentRotation();
            if (canYaw)
            {
                // Sweep, turning back at the yaw limits when the bundle has any.
                const float low = t->m_minRotation.x, high = t->m_maxRotation.x;
                if (low != high)
                {
                    if (state.scanDirection > 0.0f && rotation.x >= high - 1.0f) state.scanDirection = -1.0f;
                    else if (state.scanDirection < 0.0f && rotation.x <= low + 1.0f) state.scanDirection = 1.0f;
                }
                input.setInputIsMapped(yawInput, true);
                input.inputs[yawInput] = state.scanDirection * act->scanningSpeed
                                       * signOf(t->m_acceleration.x) * scale;
            }
            if (canPitch)
            {
                // Return to level while scanning.
                const float value = -rotation.y / (std::fabs(t->m_maxSpeed.y) * 0.5f) * signOf(t->m_acceleration.y);
                input.setInputIsMapped(pitchInput, true);
                input.inputs[pitchInput] = clampf(value, -1.0f, 1.0f) * scale;
            }
        }
    }
    handlePlayerInput(0, input, deltaTime, 0);

    if (logNow)
    {
        unsigned bundles = 0;
        for (std::list<IObject*>::iterator it = m_playerInputObjects.begin(); it != m_playerInputObjects.end(); ++it)
            if (*it && (*it)->getTemplate()->getClassID() == CID_RotationalBundleTemplate)
                ++bundles;
        autoControllerLog("%s (%p): team %d players %u target %d visible %d wantFire %d weapon %s class %u bundles %u",
                          getTemplate()->getName().c_str(), static_cast<void*>(this), team,
                          static_cast<unsigned>(playerManager->getPlayers().size()), state.targetPlayerId,
                          state.targetVisible ? 1 : 0, wantFire ? 1 : 0,
                          weaponObject ? weaponObject->getTemplate()->getName().c_str() : "-",
                          weaponObject ? weaponObject->getTemplate()->getClassID() : 0u, bundles);
    }

    // Firing: the weapon is forced to accept fire without a button, as the artillery does
    // (ArtilleryEvent), then held with message 8 and released with message 9.
    GenericFireArm* weapon = 0;
    if (weaponObject && weaponObject->getTemplate()->getClassID() == CID_GenericFireArmTemplate)
        weapon = static_cast<GenericFireArm*>(weaponObject);
    // An unoccupied seat's weapon is disabled (m_itemEnabled false) and drops every fire message.
    // Enable it as soon as a target is tracked so its delayToUse has run out once aligned; the
    // artillery enables its gun the same way before firing (ArtilleryEvent). No-op when enabled.
    if (weapon && (tracking || wantFire))
        weapon->enableWeapon();
    if (wantFire && weapon)
    {
        if (!state.firing || state.firingWeapon != weapon)
        {
            stopAutoControllerFire();
            weapon->setPlayer(0);
            weapon->m_byte208 = true;
            autoControllerLog("%s (%p): fire start with %s", getTemplate()->getName().c_str(),
                              static_cast<void*>(this), weapon->getTemplate()->getName().c_str());
            weapon->handleMessage(static_cast<TemplateMessage>(7), 0, false);
            state.firing = true;
            state.firingWeapon = weapon;
        }
        else
        {
            weapon->handleMessage(static_cast<TemplateMessage>(8), 0, false);
        }
    }
    else
    {
        stopAutoControllerFire();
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
