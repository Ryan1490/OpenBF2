// [CHOSEN, not recovered] AIX build: BF2142's autoControllerTemplate, shared by the engine (which
// owns and fills it from the console) and the AI image (which reads it). Field meanings and
// BF2142 AIDLL offsets (template object, read by the bot's autoController branches):
//   operatesAlone +0x01, scanningSpeed +0x04, accuracy +0x08, fov +0x0C, viewDistance +0x10,
//   useSiren +0x14, reactionTime +0x18, targetLostTimeout +0x1C, neverAttackDeployer +0x20,
//   reportEnemiesToTeam +0x21, allowTakeOver +0x22, maxTrackingInput +0x24, checkLineOfFire +0x28,
//   discoverCloakedEnemiesDistance +0x2C, flipOutAtHealth +0x30, scanningInputScale +0x34,
//   reloadOnTeamChange +0x38, onlyAttackNetworkBattlefieldObjects +0x39, simpleFirePlan +0x3A.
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
    bool  operatesAlone = true;
    float scanningSpeed = 0.1f;        // radians per second of the scan angle
    float fov = 60.0f;                 // degrees
    float accuracy = 1.0f;
    float viewDistance = 100.0f;       // metres
    float reactionTime = 0.5f;         // seconds
    float targetLostTimeout = 1.0f;    // seconds
    float maxTrackingInput = 1.0f;
    float scanningInputScale = 1.0f;
    bool  checkLineOfFire = true;
    bool  allowTakeOver = true;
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
};

} // namespace world
} // namespace hfe
} // namespace dice

#endif
