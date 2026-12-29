// Applies AI actions to engine players and objects.
// Preserve virtual declaration order. [INFERRED] Return types require validation where implementations remain incomplete.
// [INFERRED] Source placement.

#ifndef AI_AIINTERFACE_BFKNOWLEDGE_BFGAMEEFFECTOR_H
#define AI_AIINTERFACE_BFKNOWLEDGE_BFGAMEEFFECTOR_H

#include <list>
#include <map>
#include <string>
#include <utility>
#include <vector>

#include "AIAdapterTypes.h"
#include "InformationType.h"              // [CHOSEN] hasRole
#include "../AutoControllerTemplate.h"     // [CHOSEN] AIX autoControllers

namespace dice {
namespace hfe {

class IBase;
namespace world { class IObject; class IPlayer; struct HangingRope; struct RopeThrow; }

namespace ai {

// [CHOSEN, not recovered]
struct ThingToShoot
{
    unsigned int id;
    Vec3 at;
    float radius, health;
    std::string name;
};

class IAIGameEffector
{
public:
    IAIGameEffector();
    virtual ~IAIGameEffector();

    virtual int enterVehicle(IAIPlayer* player, IAIObject* vehicle) = 0;
    virtual int exitVehicle(IAIPlayer* player) = 0;
    virtual int terminatePlayer(int playerId) = 0;
    virtual int terminatePlayer(IAIPlayer* player) = 0;
    virtual int addBot(int& a, int& b, std::string& name) = 0;
    virtual int respawnBot(IAIPlayer* player) = 0;
    virtual void forceSpawnBot(IAIPlayer* player, const Vec3& position, const Vec3& rotation) = 0;
    virtual int giveDamage(IAIObject* target, world::IPlayer* from, int type, float amount) = 0;
    virtual void playEffect(const Vec3& position, int a, int b) = 0;
    virtual void playSoundEffects(double dt) = 0;
    virtual int suicide(IAIPlayer* player) = 0;

    // [CHOSEN, not recovered] AIX build: BF2142's autoController calls, appended (BF2142's
    // IAIGameEffector has the creation at +0x20, 0x89E8D0, and enterVehicle grows a fourth
    // argument; appending keeps BF2's order). Both images compile this header.
    // Creates the seat-only player (BF2142 IGameServer +0xD8) and its AI wrapper; -1 on failure.
    virtual int  createAutoControllerPlayer() = 0;
    // IGame::enterVehicle with BF2142's isAutoController argument.
    virtual bool enterAutoControllerSeat(IAIPlayer* player, unsigned int seatId, int team) = 0;
    // The seat's state; false once the seat was destroyed. crewPresent: a player sits in another
    // seat of the same vehicle (operatesAlone 0). health: the seat's root armour, 0..1.
    virtual bool getAutoControllerSeat(unsigned int seatId, int& team, bool& occupied,
                                       bool& crewPresent, float& health) = 0;
    // The named template (BF2142 AIDLL 0x10033A80), null when none.
    virtual const world::AutoControllerTemplate* getAutoControllerTemplate(const std::string& name) = 0;
    // AutoController.log, for the AI image's diagnostics.
    virtual void autoControllerLog(const std::string& line) = 0;
    // [CHOSEN] AIX sirenTemplate: on, the named fire arm of the player's seat becomes the active
    // weapon of its input and that input is returned (-1: no such weapon); off, the previous one back.
    virtual int  setAutoControllerSiren(IAIPlayer* player, const std::string& sirenTemplate, bool on) = 0;
    // [CHOSEN, not recovered] docs/retail-fixes.md: Smoke hides from bots.
    virtual bool smokeHides(const Vec3& from, const Vec3& to) = 0;
    // [CHOSEN, not recovered] docs/bot-soldiers.md: the tear gas around a place, and for this player: null = whoever, else false
    // behind a mask or in a closed vehicle.
    virtual bool gasAt(const Vec3& at, world::IPlayer* player, Vec3& middle, float& radius) = 0;
    // [CHOSEN, not recovered] docs/bot-soldiers.md: the ropes and lines somebody can use (Game/Objects/Game/HangingRopes.h), and how
    // the weapon of that name throws one.
    virtual void hangingRopes(std::vector<world::HangingRope>& out) = 0;
    virtual bool ropeThrowOf(const std::string& weapon, world::RopeThrow& how) = 0;
    // [CHOSEN, not recovered] bot fire log (BF2_FIRE_LOG): the object the bot now fires at, null for
    // none. Appended last.
    virtual void setBotFireTarget(IAIPlayer* player, world::IObject* target) = 0;
    // [CHOSEN, not recovered] docs/bot-brain.md: runs the ai/Brain files that exist; how many.
    virtual int runBrainFiles() = 0;
    // [CHOSEN, not recovered] docs/bot-brain.md: in coop too, this side shoots as well as its level says.
    virtual void setBotsAimByLevel(int side, bool on) = 0;
    // [CHOSEN, not recovered] docs/visions.md: what he holds, or the seat that he has, shows warmth, and smoke does not hide it.
    virtual bool seesThroughSmoke(IAIPlayer* player, const Vec3& from, const Vec3& to) = 0;
    // [CHOSEN, not recovered] docs/bot-brain.md, What they hear: how much of what there is to hear the weather covers there, 0 to 1.
    virtual float noiseCover(const Vec3& at) = 0;
    // And what the radars of the mod tell this player just now (docs/ability-radar.md): a place that was measured, never who is there.
    struct Echo { unsigned int key; Vec3 place; };
    virtual void echoesFor(IAIPlayer* player, std::vector<Echo>& out) = 0;
    // [CHOSEN, not recovered] docs/bot-snipers.md: whether any AI template of the mod has this role (ITSniper).
    virtual bool hasRole(InformationType role) = 0;
    // The middle of the head or of the chest of a soldier, as a bullet finds them. False: no soldier.
    virtual bool bodyPoint(IAIObject* soldier, bool head, Vec3& at) = 0;
    // Metres at which the fog of the level hides a man from a player, whatever he looks through.
    virtual float furthestSight() = 0;
    // Things that a mod gives to the bots to shoot at (armor.aiTarget 1, radarAITarget 1), not of his side, that near to him: seen or not.
    virtual void thingsNear(int playerId, float metres, std::vector<ThingToShoot>& out) = 0;
    // The squad on whose leader one comes back at that spawn group; 0: anybody may.
    virtual int squadOfSpawnGroup(int group) = 0;
};

class BFGameEffector : public IAIGameEffector
{
public:
    BFGameEffector();
    virtual ~BFGameEffector();

    virtual int enterVehicle(IAIPlayer* player, IAIObject* vehicle);
    virtual int exitVehicle(IAIPlayer* player);
    virtual int terminatePlayer(int playerId);
    virtual int terminatePlayer(IAIPlayer* player);
    virtual int addBot(int& a, int& b, std::string& name);
    virtual int respawnBot(IAIPlayer* player);
    virtual void forceSpawnBot(IAIPlayer* player, const Vec3& position, const Vec3& rotation);
    virtual int giveDamage(IAIObject* target, world::IPlayer* from, int type, float amount);
    virtual void playEffect(const Vec3& position, int a, int b);
    virtual void playSoundEffects(double dt);
    virtual int suicide(IAIPlayer* player);

    virtual int  createAutoControllerPlayer();
    virtual bool enterAutoControllerSeat(IAIPlayer* player, unsigned int seatId, int team);
    virtual bool getAutoControllerSeat(unsigned int seatId, int& team, bool& occupied,
                                       bool& crewPresent, float& health);
    virtual const world::AutoControllerTemplate* getAutoControllerTemplate(const std::string& name);
    virtual void autoControllerLog(const std::string& line);
    virtual int  setAutoControllerSiren(IAIPlayer* player, const std::string& sirenTemplate, bool on);
    virtual bool smokeHides(const Vec3& from, const Vec3& to);
    virtual bool gasAt(const Vec3& at, world::IPlayer* player, Vec3& middle, float& radius);
    virtual void hangingRopes(std::vector<world::HangingRope>& out);
    virtual bool ropeThrowOf(const std::string& weapon, world::RopeThrow& how);
    virtual void setBotFireTarget(IAIPlayer* player, world::IObject* target);
    virtual int runBrainFiles();
    virtual void setBotsAimByLevel(int side, bool on);
    virtual bool seesThroughSmoke(IAIPlayer* player, const Vec3& from, const Vec3& to);
    virtual float noiseCover(const Vec3& at);
    virtual void echoesFor(IAIPlayer* player, std::vector<Echo>& out);
    virtual bool hasRole(InformationType role);
    virtual bool bodyPoint(IAIObject* soldier, bool head, Vec3& at);
    virtual float furthestSight();
    virtual void thingsNear(int playerId, float metres, std::vector<ThingToShoot>& out);
    virtual int squadOfSpawnGroup(int group);

private:
    // [TEMP] [CHOSEN, not recovered] Only the queue fixture defines this friend;
    // it seeds the recovered consumer without enabling production queue growth.
    friend struct BFGameEffectorQueueFixture;

    void queueSoundEffect(const Vec3& position, int a, int b);

    // [INFERRED] Record and field names. BF2.exe 0x81FCF0 writes position then two IDs;
    // 0x81FC40 reads the same record. Both ELF destructors iterate in 20-byte steps.
    struct SoundEffect
    {
        Vec3 position;
        int materialA;
        int materialB;
    };
    static_assert(sizeof(SoundEffect) == 20, "AI material-effect record");

    /* +0x00 */ // vptr
    /* +0x04 */ std::vector<SoundEffect> m_soundEffects; // [INFERRED] name; native STL layout
};

} // namespace ai
} // namespace hfe
} // namespace dice

#endif // AI_AIINTERFACE_BFKNOWLEDGE_BFGAMEEFFECTOR_H
