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

// The commander map's state, kept in Bf2MenuMapNode.cpp. On only when the local AI runs the Advanced
// commander (aiSettings.setCommanderSystem writes the setting): a retail server, or a Legacy one,
// never receives an order with a target from this client.
bool targetingEnabled();
// True once after prepareOrder put the picked object in the order about to be sent.
bool takeOrderTargeted();

} } }
