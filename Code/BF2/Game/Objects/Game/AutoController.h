#ifndef BF2_GAME_OBJECTS_GAME_AUTOCONTROLLER_H
#define BF2_GAME_OBJECTS_GAME_AUTOCONTROLLER_H

// [CHOSEN, not recovered] AIX build: BF2142's autoControllers. BF2 1.50 has neither the
// autoControllerTemplate console object nor ObjectTemplate.setAutoControllerTemplateName; the
// property names and their meaning follow BF2142's AI/AutoControllers.ai, the behaviour is written
// for this fork. A PlayerControlObject whose template names an autoController is driven by the
// server when no player sits in it: it scans, picks the nearest visible enemy, steers its own
// rotational bundles through their mapped inputs and fires its active weapon. See AIX.md.

#include <string>

namespace dice {
namespace hfe {
namespace world {

struct AutoControllerTemplate
{
    std::string name;
    bool  operatesAlone = true;        // false: only while a player occupies another seat
    float scanningSpeed = 0.1f;        // yaw input while scanning
    float fov = 60.0f;                 // acquisition cone, degrees
    float accuracy = 1.0f;             // larger tightens the fire cone
    float viewDistance = 100.0f;       // metres
    float reactionTime = 0.5f;         // seconds from acquisition to the first shot
    float targetLostTimeout = 1.0f;    // seconds spent aiming at the last seen position
    float maxTrackingInput = 1.0f;     // input clamp while tracking
    float scanningInputScale = 1.0f;   // input scale while not firing
    bool  checkLineOfFire = true;      // the line-of-sight ray already refuses blocked shots
    bool  allowTakeOver = true;        // stored; players may always enter in this version
    bool  simpleFirePlan = false;      // fire continuously, no targeting
    // Read and stored for BF2142 file compatibility; not acted on in this version.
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

// Case-insensitive lookup; null when no template has that name.
const AutoControllerTemplate* findAutoControllerTemplate(const std::string& name);

struct AutoControllerState;
void destroyAutoControllerState(AutoControllerState* state);

// AIX diagnostics, written to AutoController.log.
void autoControllerLog(const char* format, ...);

} // namespace world
} // namespace hfe
} // namespace dice

#endif
