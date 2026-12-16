// [CHOSEN, not recovered] AIX build: BF2142's autoControllerTemplate, shared by the engine (which
// owns and fills it from the console) and the AI image (which reads it). Field meanings and
// BF2142 AIDLL offsets (template object, read by the bot's autoController branches):
//   operatesAlone +0x01, scanningSpeed +0x04, accuracy +0x08, fov +0x0C, viewDistance +0x10,
//   useSiren +0x14, reactionTime +0x18, targetLostTimeout +0x1C, neverAttackDeployer +0x20,
//   reportEnemiesToTeam +0x21, allowTakeOver +0x22, maxTrackingInput +0x24, checkLineOfFire +0x28,
//   discoverCloakedEnemiesDistance +0x2C, flipOutAtHealth +0x30, scanningInputScale +0x34,
//   reloadOnTeamChange +0x38, onlyAttackNetworkBattlefieldObjects +0x39, simpleFirePlan +0x3A.
// [2026-12-14 correction] Only accuracy is read by nothing; allowTakeOver (BF2142.exe 0x5A98E0),
// neverAttackDeployer (0x1004D3A0) and reloadOnTeamChange (0x1004C2A0) are read. Former note:
// accuracy, allowTakeOver, neverAttackDeployer and reloadOnTeamChange are read by nothing in
// BF2142 1.51 either; they are kept for file compatibility.

#ifndef AI_AIINTERFACE_AUTOCONTROLLERTEMPLATE_H
#define AI_AIINTERFACE_AUTOCONTROLLERTEMPLATE_H

#include <string>

namespace dice {
namespace hfe {
namespace world {

struct AutoControllerTemplate
{
    std::string name;
    // Defaults = BF2142 AIDLL template constructor 0x100A8ED0.
    bool  operatesAlone = false;
    float scanningSpeed = 0.03f;       // radians per second of the scan angle
    float fov = 20.0f;                 // degrees
    float accuracy = 0.5f;
    float viewDistance = 30.0f;        // metres
    float reactionTime = 0.0f;         // seconds: the fire trigger's delay (BF2142 0x100777A0)
    float targetLostTimeout = 0.0f;    // seconds
    float maxTrackingInput = 4.0f;
    float scanningInputScale = 1.0f;
    bool  checkLineOfFire = false;
    bool  allowTakeOver = false;
    bool  simpleFirePlan = false;
    bool  useSiren = false;
    bool  sendFireWarning = false;
    bool  reportEnemiesToTeam = false;
    bool  neverAttackDeployer = false;
    bool  onlyAttackNetworkBattlefieldObjects = false;
    bool  reloadOnTeamChange = false;
    float discoverCloakedEnemiesDistance = 0.0f;
    float flipOutAtHealth = 0.0f;
    float scanningSpeedWhenFlippingOut = 0.0f;
    // [CHOSEN, not recovered] AIX addition (not a BF2142 field): BF2142 halves, in every enemy
    // bot's target choice, the score of a target an autoController occupies (AIDLL 0x10074ef0,
    // constant 0.5). Here the factor is per template, 0.5 by default as in BF2142.
    float targetInterestScale = 0.5f;
    // [CHOSEN, not recovered] AIX addition (not a BF2142 field): the input useSiren holds. BF2142
    // always holds PIAltFire (0x100D8090), the siren's input on its drones; a seat whose PIAltFire
    // is a weapon (the WASP's Sea Sparrow) can put its siren on another input. io::PlayerInputMap
    // value, PIAltFire (31) by default. Command: autoControllerTemplate.sirenInput <PIName>.
    int sirenInput = 31;
    // [CHOSEN, not recovered] AIX addition: the siren fire arm of the seat, by template name. A seat
    // fires only the active weapon of each input; when every input already carries a weapon (the
    // WASP: Phalanx, Sea Sparrow, zoomgun) the siren becomes the active weapon of its input while it
    // sounds, then the previous one comes back. Empty: sirenInput is held, as BF2142 holds PIAltFire.
    std::string sirenTemplate;
    // [CHOSEN, not recovered] AIX additions: defence against enemy projectiles (bombs, missiles) that
    // can be destroyed in flight (AI/AIInterface/ProjectileDefense.h). Off unless targetProjectiles.
    bool  targetProjectiles = false;
    float projectileThreatRadius = 800.0f;   // metres around the seat where threats are looked at
    float projectileEngageRadius = 0.0f;     // metres to the meeting point at most; 0 = weapon maxRange
    float projectileMinTime = 0.3f;          // seconds: a danger closer than this is not engaged
    float protectAlliesRadius = 60.0f;       // metres: the threat's path must pass this close to the seat
};

} // namespace world
} // namespace hfe
} // namespace dice

#endif
