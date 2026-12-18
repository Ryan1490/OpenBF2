#pragma once
// [CHOSEN, not recovered] AIX build: the commander map picks the vehicle or object under the
// pointer (Bf2MenuMapNode, Advanced commander only). Pure arithmetic, tested in Code/Tests/commander.cpp.
#include <vector>

namespace dice { namespace hfe { namespace aixpick {

// One object drawn on the map: its network id, its map position (world x * scale, -world z * scale,
// the frame pickEnemyVehicle uses) and its icon size in pixels.
struct PickPoint
{
    unsigned short id;
    float x;
    float y;
    float sizeX;
    float sizeY;
};

// The nearest object whose icon, grown by `slack` pixels, holds the pointer; 0 when none does.
// Map units become pixels through the viewport size (width, height), as paintMapIcon draws them.
inline unsigned short nearest(const std::vector<PickPoint>& points, float pointerX, float pointerY, float width,
                              float height, float slack)
{
    unsigned short best = 0;
    float bestDistance = 0.0f;
    for (std::size_t i = 0; i < points.size(); ++i)
    {
        const PickPoint& point = points[i];
        const float dx = (point.x - pointerX) * width;
        const float dy = (point.y - pointerY) * height;
        const float distance = dx * dx + dy * dy;
        const float radius = 0.5f * (point.sizeX > point.sizeY ? point.sizeX : point.sizeY) + slack;
        if (distance <= radius * radius && (!best || distance < bestDistance))
        {
            best = point.id;
            bestDistance = distance;
        }
    }
    return best;
}

// Orders that may carry a target: move 4 (follow), attack 5, defend 6 (escort), repair 7,
// destroy 8. Mines (9) and the support orders keep a place on the ground.
inline bool orderTakesTarget(int type)
{
    return type >= 4 && type <= 8;
}

// ---- The outline drawn round the object under the pointer: every object with an armour component.
// What the commander may see: the own team's and team 0's objects always, an enemy's only while a
// spot, UAV or satellite marker shows it (no tracking through walls).
inline bool outlineVisible(int objectTeam, int localTeam, bool marked)
{
    return objectTeam == 0 || objectTeam == localTeam || marked;
}

// A destroyed object is outlined only when it can be repaired (canBeRepairedWhenWreck).
inline bool outlineCandidate(bool destroyed, bool repairableWreck)
{
    return !destroyed || repairableWreck;
}

const float kOutlineMinHalf = 2.5f;   // metres: a small object still gets a box the pointer can find

// The four ground corners (x, z) of a local box [minX, maxX] x [minZ, maxZ], placed by the object's
// position (px, pz) and its right (rx, rz) and forward (fx, fz) axes, in drawing order.
inline void outlineCorners(float px, float pz, float rx, float rz, float fx, float fz, float minX, float maxX,
                           float minZ, float maxZ, float corners[4][2])
{
    if (maxX - minX < 2.0f * kOutlineMinHalf)
    {
        const float mid = 0.5f * (minX + maxX);
        minX = mid - kOutlineMinHalf;
        maxX = mid + kOutlineMinHalf;
    }
    if (maxZ - minZ < 2.0f * kOutlineMinHalf)
    {
        const float mid = 0.5f * (minZ + maxZ);
        minZ = mid - kOutlineMinHalf;
        maxZ = mid + kOutlineMinHalf;
    }
    const float xs[4] = {minX, maxX, maxX, minX};
    const float zs[4] = {minZ, minZ, maxZ, maxZ};
    for (int i = 0; i < 4; ++i)
    {
        corners[i][0] = px + rx * xs[i] + fx * zs[i];
        corners[i][1] = pz + rz * xs[i] + fz * zs[i];
    }
}

// The commander map's state, kept in Bf2MenuMapNode.cpp. On only when the local AI runs the Advanced
// commander (aiSettings.setCommanderSystem writes the setting): a retail server, or a Legacy one,
// never receives an order with a target from this client.
bool targetingEnabled();
// True once after prepareOrder put the picked object in the order about to be sent.
bool takeOrderTargeted();

} } }
