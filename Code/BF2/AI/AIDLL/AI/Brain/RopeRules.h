#pragma once
// [CHOSEN, not recovered] docs/bot-soldiers.md: how a soldier chooses to throw his grappling hook, and where a line may take him.
// Nothing here needs the engine. Tested by Code/Tests/rope_flight_rules.cpp.

#include <algorithm>
#include <cmath>
#include <vector>

#include "../../../../Game/Objects/Game/RopeFlight.h"

namespace dice {
namespace hfe {
namespace ai {
namespace brain {

struct RopeWall
{
    float edge = 5.0f;                      // metres from his hand to the edge, level
    float height = 5.0f;                    // how high the roof is above his hand
    float deep = 4.0f;                      // metres of roof behind the edge
};

// How far off it is when it comes down to that height; -1 = it does not.
inline float comesDownAt(const std::vector<world::RopePoint>& path, float height)
{
    for (std::size_t i = path.size(); i-- > 1;)
        if (path[i].height <= height && path[i - 1].height > height)
        {
            const float part = (path[i - 1].height - height) / (path[i - 1].height - path[i].height);
            return path[i - 1].away + (path[i].away - path[i - 1].away) * part;
        }
    return -1.0f;
}

// How high it is when it first gets that far; -1000 = it does not.
inline float heightAt(const std::vector<world::RopePoint>& path, float away)
{
    for (std::size_t i = 1; i < path.size(); ++i)
        if (path[i].away >= away && path[i - 1].away < away)
            return path[i - 1].height + (path[i].height - path[i - 1].height) * (away - path[i - 1].away) / (path[i].away - path[i - 1].away);
    return away <= 0.0f ? 0.0f : -1000.0f;
}

// 0..1: whether that throw puts the hook on the roof, with room for a hand that is not steady.
inline float throwScore(const std::vector<world::RopePoint>& path, const RopeWall& wall, float length)
{
    const float down = comesDownAt(path, wall.height), beyond = down - wall.edge;
    if (down < 0.0f || beyond < 0.8f || beyond > wall.deep - 0.4f || heightAt(path, wall.edge) < wall.height + 1.0f)
        return 0.0f;
    // What hangs down has to reach the ground, and a hand more.
    if (beyond + wall.height + 2.5f > length)
        return 0.0f;
    const float wanted = std::min(2.2f, wall.deep * 0.5f), off = std::fabs(beyond - wanted);
    return std::max(0.1f, 1.0f - off / 4.0f);
}

// Which throws have missed, for everybody: a cable, a ledge or a gutter that no line of sight shows stops the hook at the same place
// each time (of 670 throws, one roof 0 of 12, others 28 of 29). `away`: from where he throws to the edge, level.
class ThrowMemory
{
public:
    void missed(float x, float z, float up, float away)
    {
        if (all.size() >= 200)
            all.erase(all.begin());
        const One one = {x, z, up, away};
        all.push_back(one);
    }
    void held(float x, float z, float up, float away)
    {
        for (std::size_t i = all.size(); i-- > 0;)
            if (alike(all[i], up, away) && gap(all[i], x, z) < 3.0f)
                all.erase(all.begin() + i);
    }
    // 0..1
    float worth(float x, float z, float up, float away) const
    {
        float worth = 1.0f;
        for (std::size_t i = 0; i < all.size(); ++i)
            if (alike(all[i], up, away) && gap(all[i], x, z) < 16.0f)
                worth *= gap(all[i], x, z) < 3.0f ? 0.0f : 0.4f;
        return worth;
    }
    std::size_t size() const { return all.size(); }
    void clear() { all.clear(); }

private:
    struct One { float x, z, up, away; };
    static bool alike(const One& one, float up, float away) { return std::fabs(one.up - up) < 1.0f && std::fabs(one.away - away) < 1.2f; }
    static float gap(const One& one, float x, float z) { return std::sqrt((one.x - x) * (one.x - x) + (one.z - z) * (one.z - z)); }
    std::vector<One> all;
};

// ---- a line to slide along

struct LineWay
{
    float metres = 0.0f;                    // level, to where it ends
    float down = 0.0f;                      // how much lower that is
    float onFoot = 0.0f;                    // metres he would walk to it; below 0 = nobody can
    float left = 0.0f;                      // metres from there to where he wants to be
};

// 0..1; 0 = not worth it, or he would not slide.
inline float lineScore(const LineWay& way, float reach)
{
    if (way.metres < 12.0f || way.metres > reach - 4.0f || way.down < 3.5f)
        return 0.0f;
    const float slope = way.down / way.metres;
    if (slope < 0.12f || slope > 1.1f)
        return 0.0f;
    const float saves = way.onFoot < 0.0f ? 1.0f : std::min(1.0f, std::max(0.0f, (way.onFoot - way.metres * 1.5f) / 60.0f));
    const float near = std::max(0.0f, 1.0f - way.left / 120.0f);
    return saves * (0.4f + 0.6f * near) * (slope < 0.25f ? 0.7f : 1.0f);
}

} // namespace brain
} // namespace ai
} // namespace hfe
} // namespace dice
