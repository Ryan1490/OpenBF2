// [TEMP] [CHOSEN, not recovered] Engine-side ABI providers, without engine services.
// Unused interface slots abort; only the three live-return queries model fixture values.
#include "../../BF2/AI/AIInterface/BFKnowledge/BFTimer.h"
#include "../../BF2/AI/AIInterface/BFKnowledge/BFTerrain.h"
#include <cmath>
#include <cstdlib>

using namespace dice::hfe;
using namespace dice::hfe::ai;

namespace dice { namespace hfe { namespace ai {
IBFTimer::IBFTimer() {}
IBFTimer::~IBFTimer() {}
IAITerrain::IAITerrain() {}
IAITerrain::~IAITerrain() {}
}}}

namespace {
double answer;
bool precise;
struct Timer : IBFTimer {
    double getGameTime() const override { std::abort(); }
    double getTimeIncrease() const override { std::abort(); }
    UpdateTimeScalar getUpdateTime() const override
    {
        // A representable x87 value that a binary64 return would discard.
        if (precise) return UpdateTimeScalar(1.0L + std::ldexp(1.0L, -60));
        return UpdateTimeScalar(answer);
    }
    double getWallClockTime() const override { std::abort(); }
    void setPause(bool) override { std::abort(); }
    bool getPause() override { std::abort(); }
    void reset() override { std::abort(); }
};
struct Terrain : IAITerrain {
    float getHeight(float, float) const override { std::abort(); }
    TerrainAltitudeScalar getAltitude(const Vec3& p) const override
    {
        if (precise) return TerrainAltitudeScalar(1.0L + std::ldexp(1.0L, -30));
        return TerrainAltitudeScalar(p.y);
    }
    float getTerrainAltitude(const Vec3&) const override { std::abort(); }
    float getTerrainAltitude(float, float) const override { std::abort(); }
    unsigned char getMaterial(float, float) const override { std::abort(); }
    int getMaterialToGiveDamage() const override { std::abort(); }
    bool isInsideCombatArea(IAIPlayer*) const override { std::abort(); }
    void getNormal(float, float, Vec3&) const override { std::abort(); }
    float getHeightAndNormal(float, float, Vec3&, unsigned char&) const override { std::abort(); }
    bf2x87::AIExtendedReturn getSlope(float x, float) const override
    { return bf2x87::AIExtendedReturn(x); }
    float getWaterLevel(float, float) const override { std::abort(); }
    float getSeaWaterLevel() const override { std::abort(); }
    bool findTerrainPoint(const Vec3&, const Vec3&, float, Vec3&) const override { std::abort(); }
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
    bool intersectTerrain(const Vec3&, const Vec3&, Vec3&, float&, Vec3&) const override
    { std::abort(); }
    bool getTriangle(const Vec3&, Vec3&, Vec3&, Vec3&, Vec3&, unsigned char&) const override
    { std::abort(); }
    bool getTriangleNeighbour(const Vec3&, const Vec3&, const Vec3&, unsigned int,
        Vec3&, Vec3&, Vec3&, Vec3&, unsigned char&) const override { std::abort(); }
    void getAllTerrainPolygons(std::pair<Vec2, Vec2>, std::vector<Vec3>&,
        std::vector<std::pair<int, int>>&, std::list<triple<int, int, int>>&) const override
    { std::abort(); }
    void getAllTerrainPolygonsWithinBoundary(std::pair<Vec2, Vec2>, const Vec2&, const Vec2&,
        std::vector<Vec3>&, std::vector<std::pair<int, int>>&,
        std::list<triple<int, int, int>>&) const override { std::abort(); }
    bool isInsideCombatAreaAt(IAIPlayer*, const Vec3&) const override { std::abort(); }
};
}

IBFTimer* engineTimer(double value, bool usePrecise)
{
    answer = value;
    precise = usePrecise;
    static Timer timer;
    return &timer;
}
IAITerrain* engineTerrain()
{
    static Terrain terrain;
    return &terrain;
}
