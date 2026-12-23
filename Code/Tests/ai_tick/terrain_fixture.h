// [TEMP] [CHOSEN, not recovered] Typed terrain boundary; unused methods stop immediately.
#pragma once
#include "../../BF2/AI/AIInterface/BFKnowledge/BFTerrain.h"
namespace dice { namespace hfe { namespace ai {
IAITerrain::IAITerrain() {} IAITerrain::~IAITerrain() {}
}}}
struct TickTerrain : dice::hfe::ai::IAITerrain {
    using Vec2=dice::hfe::Vec2;using Vec3=dice::hfe::Vec3;
    using IAIPlayer=dice::hfe::ai::IAIPlayer;
    using TerrainAltitudeScalar=dice::hfe::ai::TerrainAltitudeScalar;
    template<class A,class B,class C> using triple=dice::hfe::ai::triple<A,B,C>;
    float getHeight(float x, float z) const override { std::abort(); }
    TerrainAltitudeScalar getAltitude(const Vec3& position) const override { std::abort(); }
    float getTerrainAltitude(const Vec3& position) const override { std::abort(); }
    float getTerrainAltitude(float x, float z) const override { std::abort(); }
    unsigned char getMaterial(float x, float z) const override { std::abort(); }
    int getMaterialToGiveDamage() const override { std::abort(); }
    bool isInsideCombatArea(IAIPlayer* player) const override { std::abort(); }
    void getNormal(float x, float z, Vec3& normal) const override { std::abort(); }
    float getHeightAndNormal(float x, float z, Vec3& normal, unsigned char& material) const override { std::abort(); }
    bf2x87::AIExtendedReturn getSlope(float x, float z) const override { std::abort(); }
    float getWaterLevel(float x, float z) const override { std::abort(); }
    float getSeaWaterLevel() const override { std::abort(); }
    bool findTerrainPoint(const Vec3& from, const Vec3& to, float step, Vec3& hit) const override { std::abort(); }
    int getWorldSizeX() const override { std::abort(); }
    int getWorldSizeZ() const override { std::abort(); }
    int getWorldMinX() const override { std::abort(); }
    int getWorldMinZ() const override { std::abort(); }
    int getWorldMaxX() const override { std::abort(); }
    int getWorldMaxZ() const override { std::abort(); }
    int getPrimaryWorldMinX() const override { std::abort(); }
    int getPrimaryWorldMinZ() const override { std::abort(); }
    int getPrimaryWorldMaxX() const override { std::abort(); }
    int getPrimaryWorldMaxZ() const override { std::abort(); }
    bool intersectTerrain(const Vec3& from, const Vec3& to, Vec3& hit, float& distance, Vec3& normal) const override { std::abort(); }
    bool getTriangle(const Vec3& position, Vec3& a, Vec3& b, Vec3& c, Vec3& normal, unsigned char& material) const override { std::abort(); }
    bool getTriangleNeighbour(const Vec3& a, const Vec3& b, const Vec3& c, unsigned int edge, Vec3& na, Vec3& nb, Vec3& nc, Vec3& normal, unsigned char& material) const override { std::abort(); }
    void getAllTerrainPolygons(std::pair<Vec2, Vec2> bounds, std::vector<Vec3>& vertices, std::vector<std::pair<int, int> >& edges, std::list<triple<int, int, int> >& triangles) const override { std::abort(); }
    void getAllTerrainPolygonsWithinBoundary(std::pair<Vec2, Vec2> bounds, const Vec2& min, const Vec2& max, std::vector<Vec3>& vertices, std::vector<std::pair<int, int> >& edges, std::list<triple<int, int, int> >& triangles) const override { std::abort(); }
    bool isInsideCombatAreaAt(IAIPlayer*, const Vec3&) const override { std::abort(); }
};
