// [CHOSEN, not recovered] AIX build: an autoController's defence against enemy projectiles. Nothing
// here is BF2 or BF2142 code (BF2142's autoControllers never aim at projectiles). With
// autoControllerTemplate.targetProjectiles 1, the seat looks at the armored projectiles in flight
// around it (IAIObjectEnvironment::getProjectileThreats, read in the engine's registry), picks one
// whose path comes at it (AI/AIInterface/ProjectileDefense.h), and, over the plan's input of this
// tick, turns to the meeting point with the turret aim of the bots (mouseControlLookAtDirection,
// as EntryMouseTurretAimAt) and fires the weapon that takes it (weaponTemplate.projectileTargets)
// once the predicted miss is small. The threat is kept while it stays valid; then the plan's
// own target gets the seat back. A bot that is not an autoController never gets here.

#include "BotMain.h"
#include "AutoControllerLog.h"
#include "../AIKnowledge/Information.h"
#include "../AIKnowledge/IPIArmament.h"
#include "../AIKnowledge/IPIControlInfo.h"
#include "../AIKnowledge/IPIMobile.h"
#include "../AIKnowledge/WeaponInfo.h"
#include "../AIPlanInterpreter/MouseControl.h"
#include "../AIUtils/WeaponInfoManager.h"
#include "../Main/CommonSingletonServer.h"
#include "../Main/InformationManager.h"
#include "../../../AIInterface/AutoControllerTemplate.h"
#include "../../../AIInterface/ProjectileDefense.h"
#include "../../../AIInterface/BFKnowledge/AIPlayer.h"
#include "../../../AIInterface/BFKnowledge/BFObjectEnvironment.h"
#include "../../../AIInterface/BFKnowledge/BFPhysics.h"
#include "../../../AIInterface/BFKnowledge/BFTimer.h"
#include "../../../AIInterface/BFKnowledge/IWeapon.h"
#include "../../../../Game/Objects/IPlayer.h"
#include "../../../../IO/Input/PlayerInput.h"
#include "../../../../Math/Mat4.h"
#include "../../../../Math/Vec3.h"
#include <vector>

namespace dice {
namespace hfe {
namespace ai {

namespace {

namespace pd = projectile_defense;

// Fire once the shot along the barrel would pass the meeting point closer than this (m). Rounds
// with a proximity fuse (the Phalanx: triggerRadius 2) and the weapon's own spread do the rest.
const float kFireMiss = 3.0f;

inline pd::V3 v3(const Vec3& v)
{
    pd::V3 r = {v.x, v.y, v.z};
    return r;
}

inline pd::V3 translation(const Mat4& m)
{
    pd::V3 r = {m.m[12], m.m[13], m.m[14]};
    return r;
}

inline pd::V3 forward(const Mat4& m)
{
    pd::V3 r = {m.m[8], m.m[9], m.m[10]};
    return pd::normalized(r);
}

} // namespace

bool Bot::isAutoControllerEngagingProjectile() const
{
    return static_cast<const BotMain*>(this)->m_acThreatId != 0u;
}

void BotMain::releaseAutoControllerProjectileDefense()
{
    if (m_acThreatId == 0u)
        return;
    if (m_acThreatFireInput > 0)
        m_playerInput->setInput(static_cast<io::PlayerInputMap>(m_acThreatFireInput), 0.0f);
    autoControllerAiLog("bot %u projectile defence: released threat %08x", m_botId, m_acThreatId);
    m_acThreatId = 0u;
    publishFireTarget(m_firingTarget);   // [CHOSEN] bot fire log: the plan's target again
    m_acThreatFireInput = -1;
    m_acThreatHasLastDir = false;
}

bool BotMain::updateAutoControllerProjectileDefense(Information* equipment, IPIControlInfo* controls, double now)
{
    const world::AutoControllerTemplate* const ac = m_autoControllerTemplate;
    IPIArmament* const armament = equipment ? equipment->getArmament() : 0;
    IAIObjectEnvironment* const environment =
        static_cast<IAIObjectEnvironment*>(CommonSingletonServer::m_iaiObjectEnvironment);
    IAIPhysics* const physics = static_cast<IAIPhysics*>(CommonSingletonServer::m_iaiPhysics);
    if (!ac || !armament || !controls || !environment || !physics || !m_player || !m_player->getPlayer()
        || !WeaponInfoManager::m_instance)
    {
        releaseAutoControllerProjectileDefense();
        return false;
    }

    const Mat4& camera = *static_cast<const Mat4*>(m_player->getCameraTransformation());
    const pd::V3 post = translation(camera);
    std::vector<ProjectileThreatData> found;
    const Vec3 centre = {post.x, post.y, post.z};
    environment->getProjectileThreats(found, centre, ac->projectileThreatRadius);
    if (found.empty())
    {
        releaseAutoControllerProjectileDefense();
        return false;
    }
    std::vector<pd::Threat> threats(found.size());
    for (size_t i = 0; i < found.size(); ++i)
    {
        threats[i].position = v3(found[i].position);
        threats[i].velocity = v3(found[i].velocity);
        threats[i].acceleration = v3(found[i].acceleration);
        threats[i].team = found[i].team;
        threats[i].guided = found[i].guided;
        threats[i].craft = found[i].craft;
        threats[i].id = found[i].id;
    }

    // The seat's own velocity, inherited by its shots (as EntryMouseTurretAimAt).
    pd::V3 shooterVel = {0.0f, 0.0f, 0.0f};
    IPIMobile* mobile = equipment->getMobile();
    if (!mobile && !equipment->isPrimary())
    {
        Information* const primary = informationManager->getInformation(equipment->getPrimaryObject(getSide()));
        if (primary)
            mobile = primary->getMobile();
    }
    if (mobile)
        shooterVel = v3(mobile->getSpeed());

    pd::Settings settings;
    settings.threatRadius = ac->projectileThreatRadius;
    settings.engageRadius = ac->projectileEngageRadius;
    settings.minTime = ac->projectileMinTime;
    settings.protectRadius = ac->protectAlliesRadius;
    const int team = m_player->getPlayer()->getTeam();
    const float gravity = physics->getGravity();

    // The first weapon of the seat that takes a threat, in the armament's order.
    std::vector<unsigned int>& weapons = armament->getWeapons();
    WeaponInfo* weapon = 0;
    int weaponIndex = -1;
    int chosen = -1;
    pd::Shot shot = {{0.0f, 0.0f, 0.0f}, 0.0f, {0.0f, 0.0f, 0.0f}};
    for (unsigned int i = 0; i < weapons.size() && chosen < 0; ++i)
    {
        WeaponInfo* const candidate = WeaponInfoManager::m_instance->getInformation(weapons[i]);
        IWeapon* const face = candidate ? candidate->getWeapon() : 0;
        const int targets = face ? face->getProjectileTargets() : 0;
        if (!targets || candidate->getCurrentAmmo() <= 0)
            continue;
        pd::Weapon ballistics = {candidate->getExitVelocity(), candidate->getDrag(),
                                 gravity * candidate->getGravityModifier(), targets, candidate->getMaxRange()};
        const pd::V3 muzzle = translation(candidate->getProjectileOrigin());
        chosen = pd::chooseThreat(&threats[0], static_cast<int>(threats.size()), team, post, muzzle,
                                  shooterVel, settings, ballistics, m_acThreatId, shot);
        if (chosen >= 0)
        {
            weapon = candidate;
            weaponIndex = static_cast<int>(i);
        }
    }
    if (chosen < 0)
    {
        releaseAutoControllerProjectileDefense();
        return false;
    }

    const pd::Threat& threat = threats[chosen];
    if (threat.id != m_acThreatId)
    {
        if (m_acThreatFireInput > 0)
            m_playerInput->setInput(static_cast<io::PlayerInputMap>(m_acThreatFireInput), 0.0f);
        if (m_acThreatId == 0u)
            publishFireTarget(static_cast<unsigned int>(-1));   // [CHOSEN] bot fire log: projectiles not followed
        m_acThreatId = threat.id;
        m_acThreatSince = now;
        m_acThreatHasLastDir = false;
        m_acThreatLastPitchError = 0.0f;
        m_acThreatLastYawError = 0.0f;
        m_acThreatHeatHold = false;
        autoControllerAiLog("bot %u projectile defence: threat %08x (%s, team %d) at %.0f m, weapon %s, "
            "meeting in %.2f s at %.0f m", m_botId, threat.id, threat.craft ? "drone" : threat.guided ? "guided" : "ballistic", threat.team,
            pd::length(pd::sub(threat.position, post)), weapon->getName().c_str(), shot.time,
            pd::length(pd::sub(shot.point, translation(weapon->getProjectileOrigin()))));
    }

    // Only the defence fires this tick: the plan's fire on its own target is released.
    m_playerInput->setInput(io::PIFire, 0.0f);
    m_playerInput->setInput(io::PIAltFire, 0.0f);
    const int activate = weapon->getWeaponActivate();
    if (activate > 0)
        m_playerInput->setInput(static_cast<io::PlayerInputMap>(activate),
                                armament->getActiveWeapon() != weaponIndex ? 1.0f : 0.0f);

    // Turn the barrel to the meeting point (turret aim of the bots, EntryMouseTurretAimAt).
    const Mat4& origin = weapon->getProjectileOrigin();
    Vec3 dir = {shot.dir.x, shot.dir.y, shot.dir.z};
    float yawSpeed = 0.0f;
    float pitchSpeed = 0.0f;
    const float dt = static_cast<float>(static_cast<IBFTimer*>(CommonSingletonServer::m_iBFTimer)->getTimeIncrease());
    if (m_acThreatHasLastDir && dt > 0.0f)
    {
        const Vec3 last = {m_acThreatLastDir[0], m_acThreatLastDir[1], m_acThreatLastDir[2]};
        yawSpeed = getSignedDiffAngleToDirXZ(last, dir) / dt;
        pitchSpeed = getSignedDiffAngleToDirYZ(last, dir) / dt;
    }
    float pitchError = 0.0f;
    float yawError = 0.0f;
    mouseControlLookAtDirection(this, dir, origin, pitchError, m_acThreatLastPitchError, yawError,
                                m_acThreatLastYawError, 0.0f, controls, m_playerInput, 0.0f, yawSpeed, pitchSpeed);
    m_acThreatLastPitchError = pitchError;
    m_acThreatLastYawError = yawError;
    m_acThreatLastDir[0] = dir.x;
    m_acThreatLastDir[1] = dir.y;
    m_acThreatLastDir[2] = dir.z;
    m_acThreatHasLastDir = true;

    // Fire once aimed, after reactionTime, outside the heat lock-out (BAPConWeaponHeat 0.8 / 0.5).
    if (weapon->usesHeat())
    {
        const float heat = weapon->getHeat();
        if (heat >= 0.8f)
            m_acThreatHeatHold = true;
        else if (heat <= 0.5f)
            m_acThreatHeatHold = false;
    }
    const float range = pd::length(pd::sub(shot.point, translation(origin)));
    const float miss = pd::predictedMiss(forward(origin), shot.dir, range);
    const bool fire = now - m_acThreatSince >= ac->reactionTime && !m_acThreatHeatHold && miss <= kFireMiss;
    const int fireInput = weapon->getWeaponFire();
    if (fireInput > 0)
        m_playerInput->setInput(static_cast<io::PlayerInputMap>(fireInput), fire ? 1.0f : 0.0f);
    m_acThreatFireInput = fireInput;
    if (autoControllerLogDue(0x50000u + m_botId, 0.5))
        autoControllerAiLog("bot %u projectile defence: threat %08x range %.0f m meeting %.2f s miss %.1f m "
            "heat hold %d fire %d", m_botId, threat.id, range, shot.time, miss, m_acThreatHeatHold ? 1 : 0, fire ? 1 : 0);
    return true;
}

} // namespace ai
} // namespace hfe
} // namespace dice
