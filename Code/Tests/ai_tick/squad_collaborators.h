// [TEMP] [CHOSEN, not recovered] Typed squad collaborators; unused callbacks abort.
#pragma once
#include "../../BF2/AI/AIInterface/BFKnowledge/AIPlayerFactory.h"
#include "../../BF2/AI/AIInterface/BFKnowledge/AIPlayer.h"
#include "../../BF2/AI/AIDLL/AI/Main/AIMain.h"
#include "../../BF2/AI/AIDLL/AI/AIKnowledge/IPIUnit.h"
#include <map>
// Interface lifetime only; the concrete engine player/factory are outside this fixture.
namespace dice { namespace hfe { namespace ai {
IAIPlayer::~IAIPlayer() {}
IAIPlayerFactory::IAIPlayerFactory() {}
IAIPlayerFactory::~IAIPlayerFactory() {}
}}}
namespace squad_fixture_checks {
using namespace dice::hfe;
using namespace dice::hfe::ai;
struct Player : IAIPlayer {
    int id=0,side=1;bool alive=true,down=false;IAIObject* vehicle=nullptr;
    void reset() override { std::abort(); }
    world::IPlayer* getPlayer() const override { std::abort(); }
    void setPlayer(int playerId) override { std::abort(); }
    void setPlayer(world::IPlayer* player) override { std::abort(); }
    const std::string& getName() const override { std::abort(); }
    int getId() const override { return id; }
    int getInputId() const override { std::abort(); }
    bool getIsAlive() const override { return alive; }
    void setIsAlive(bool alive) override { std::abort(); }
    bool isManDown() const override { return down; }
    bool isClimbingLadder() const override { std::abort(); }
    bool isParachuting() const override { std::abort(); }
    void setSpawnGroup(int group) override { std::abort(); }
    void setSpawnKit(int kit) override { std::abort(); }
    int getSpawnGroup() const override { std::abort(); }
    int getSpawnKit() const override { std::abort(); }
    unsigned int getPlayerControlObjectId() override { std::abort(); }
    IAIObject* getSoldier() override { std::abort(); }
    IAIObject* getDefaultVehicle() override { std::abort(); }
    IAIObject* getCurrentVehicle() override { return vehicle; }
    float getFieldOfView() override { std::abort(); }
    bf2x87::AIExtendedReturn getFieldOfViewModifier() override { std::abort(); }
    float getStandardFieldOfView() override { std::abort(); }
    float getViewDistance() override { std::abort(); }
    void setViewDistance(float distance) override { std::abort(); }
    int getSide() override { return side; }
    void setSide(int side) override { std::abort(); }
    int getNumShotsFired(IWeapon* weapon) override { std::abort(); }
    void removePlayerFromGame() override { std::abort(); }
    void setName(const std::string& name) override { std::abort(); }
    int getScore() override { std::abort(); }
    void setIsAIPlayer(bool isAI) override { std::abort(); }
    bool getIsAIPlayer() override { return false; }
    const void* getCameraTransformation() const override { std::abort(); }
    const void* getPlayerInput() const override { std::abort(); }
    bool sees(const Vec3&) override { std::abort(); }
};
struct Players : IAIPlayerFactory {
    std::map<int,IAIPlayer*> entries;
    IAIPlayer* create() override { std::abort(); }
    IAIPlayer* create(int id) override { std::abort(); }
    IAIPlayer* create(const std::string& name) override { std::abort(); }
    IAIPlayer* create(world::IPlayer* player) override { std::abort(); }
    void destroy(IAIPlayer* player) override { std::abort(); }
    int getPlayerIdFromName(const std::string& name) override { std::abort(); }
    IAIPlayer* getPlayerFromId(int id) override { auto it=entries.find(id);return it==entries.end()?nullptr:it->second; }
    void setIdToPlayerMapping(IAIPlayer* player) override { std::abort(); }
    void removeIdToPlayerMapping(IAIPlayer* player) override { std::abort(); }
    const std::vector<IAIPlayer*>& getAllPlayers() override { std::abort(); }
    IAIPlayer* getPlayerFromLocalHumanPlayer() override { std::abort(); }
};
struct Main : IAIMain {
    SAI* state=nullptr;unsigned reads=0;
    void addNewPlayer(world::IPlayer* player) override { std::abort(); }
    world::IPlayer* popPlayer() override { std::abort(); }
    void registerFreeBot(Bot* bot) override { std::abort(); }
    bool activateBot(int playerId, int side, const std::string& name) override { std::abort(); }
    bool deactivateBot(int& playerId, int side) override { std::abort(); }
    bool deactivateBot(int playerId) override { std::abort(); }
    void newPlayerCreated(bool b) override { std::abort(); }
    void reactivateBot(int a) override { std::abort(); }
    void switchSides(int a) override { std::abort(); }
    void switchSides(int side, int playerId) override { std::abort(); }
    bool isInitialised() override { std::abort(); }
    bool action() override { std::abort(); }
    bool getSAIEnable() override { std::abort(); }
    SAI* getSAI(int side) override { ++reads;return state; }
    void draw() override { std::abort(); }
    void updateAIObject(IAIObject* o) override { std::abort(); }
    bool reset() override { std::abort(); }
    bool resetLevel() override { std::abort(); }
    void queueSoundEffect(const Vec3& pos, int a, int b) override { std::abort(); }
    void spawnBots() override { std::abort(); }
    void setAISystemQuotient(const double& q) override { std::abort(); }
    double getAISystemQuotient() const override { std::abort(); }
    void setPlayerExitedVehicle(IAIObject* o, int a) override { std::abort(); }
    void setPlayerEnteredVehicle(IAIObject* o, IAIObject* v, int a) override { std::abort(); }
    void commanderOrderAccepted(int a) override { std::abort(); }
    void commanderOrderRejected(int a) override { std::abort(); }
    void appliedForCommander(int a) override { std::abort(); }
    void acceptedAsCommander(int a) override { std::abort(); }
    void resignedAsCommander(int a) override { std::abort(); }
};
struct Unit : IAIObjectUnit {
    Unit():IAIObjectUnit(nullptr) { for (int& value:strengths) value=1; }
    double possessionTime=0;
    bool hasPossessionTime=false;
    int equipmentType=-1;
    bool hasOccupation=false,occupied=false;
    int strengths[64];
    int getId() const override { std::abort(); }
    void createInformationPlugIn(unsigned int,bool) override { std::abort(); }
    void init() override { std::abort(); }
    void update() override { std::abort(); }
    int getAmmo() const override { std::abort(); }
    int getMaxAmmo() const override { return 100; }
    const int* getBattleStrengths() const override { return strengths; }
    const int* getStrategicStrengths() const override { return strengths; }
    int getBattleStrength(int index) const override { std::abort(); }
    int getStrategicStrength(int index) const override { std::abort(); }
    void setBattleStrength(int index, int value) override { std::abort(); }
    void setStrategicStrength(int index, int value) override { std::abort(); }
    int getEquipmentType() const override { if(equipmentType<0)std::abort();return equipmentType; }
    bool useNoPathfindingToGetToObject() const override { std::abort(); }
    bool hasExposedSoldier() const override { std::abort(); }
    bool getAlwaysTargetSoldier() const override { std::abort(); }
    bool isOccupied() const override { if(!hasOccupation)std::abort();return occupied; }
    float getCullDistance() const override { std::abort(); }
    float getCullDistanceSqr() const override { std::abort(); }
    float getEntryRadius() const override { std::abort(); }
    IAIObject* getOccupier() const override { std::abort(); }
    IAIObject* getOccupiedObject() const override { std::abort(); }
    double getLastPlayerPossesionTime() const override { if(!hasPossessionTime)std::abort();return possessionTime; }
    void setLastPlayerPossesionTime(double time) override { std::abort(); }
    int getTeamLock() const override { std::abort(); }
    bool mustBorrowArmament(IAIObject* vehicle) const override { return false; }
    int getOccupyingPlayerId() const override { std::abort(); }
    io::PlayerInputMap getSelectKey() const override { std::abort(); }
    void setMissileLockStatus(int status) override { std::abort(); }
    int getMissileLockStatus() const override { std::abort(); }
    const Vec3& getEntryPositionOfNonMobile() const override { std::abort(); }
};
}
