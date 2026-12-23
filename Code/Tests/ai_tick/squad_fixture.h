// [TEMP] [CHOSEN, not recovered] Only the configured formation size is queried.
#pragma once
#include "../../BF2/AI/AIInterface/BFKnowledge/BFGame.h"
struct FormationGame : dice::hfe::ai::IAIGame {
    using Vec2=dice::hfe::Vec2;using Vec3=dice::hfe::Vec3;
    using Player=dice::hfe::ai::IAIPlayer;
    int getMaxNumberOfPlayers() const override { std::abort(); }
    int getAISettingsFromGame(int&,bool&,float&) const override { std::abort(); }
    bool isServer() const override { std::abort(); }
    int getTickets(int) const override { std::abort(); }
    int getClosestHostileMine(Player*,Vec3,bool&,Vec3&,Vec3&,unsigned int&,std::vector<unsigned int>&) const override { std::abort(); }
    int getNumberOfControlPoints(int) const override { std::abort(); }
    int getOwnerOfControlPoint(unsigned int) const override { std::abort(); }
    float getControlPointTakeOverCounter(unsigned int) const override { std::abort(); }
    bool getControlPointInfo(unsigned int,Vec3&,float&,bool&) const override { std::abort(); }
    int findControlPoint(const Vec2&,const Vec2&) const override { std::abort(); }
    const std::list<int>& getSpawnPointList(int) const override { std::abort(); }
    const Vec3& getSpawnPointPosition(int) const override { std::abort(); }
    int getControlPointId(int) const override { std::abort(); }
    int getSpawnPointPositions(std::vector<Vec3>&,unsigned char) const override { std::abort(); }
    void getControlPointPositions(std::vector<Vec3>&,unsigned char) const override { std::abort(); }
    bool isEligibleSpawnpoint(int,int) const override { std::abort(); }
    bool isEnterOnSpawnSpawnpoint(int) const override { std::abort(); }
    int getEnterOnSpawnSpawnpointObject(int,int) const override { std::abort(); }
    std::string getLevelPath() const override { std::abort(); }
    int getMaxNumberOfSquads() const override { std::abort(); }
    int getMaxNumberOfSquadMembers() const override { return 0; }
    float getRecomendedViewDistance() const override { std::abort(); }
    bool isPlaying() const override { std::abort(); }
    void setIsPrecaching(bool) override { std::abort(); }
    bool getIsPrecaching() const override { std::abort(); }
    void enemySpottedByAI(dice::hfe::world::IPlayer*,dice::hfe::world::IObject*) const override { std::abort(); }
    bool isVehicleSpawnGroup(int) const override { std::abort(); }
    int isInsideGroundCombatArea(const Vec3&) const override { std::abort(); }
};
