#pragma once
// [CHOSEN, not recovered] docs/bot-brain.md, "Inside a house": the doors and windows of the room he is in, found with a look all round, and who watches which.

#include <cmath>
#include <vector>

namespace dice {
namespace hfe {
namespace ai {
namespace brain {

const int kRoomRays = 72;                   // five degrees
const float kRoomReach = 14.0f;             // metres they go

// Between two edges of wall it goes on, further than the wall does. All of it from where he stands.
struct Gap
{
    float middleX = 0.0f, middleZ = 0.0f;   // between the two edges
    float outX = 0.0f, outZ = 0.0f;         // straight out of the room
    float width = 0.0f;
    int first = 0, last = 0;                // the rays that met those edges
};

// From its two edges.
inline void setGap(Gap& gap, float ax, float az, float bx, float bz)
{
    gap.width = std::sqrt((bx - ax) * (bx - ax) + (bz - az) * (bz - az));
    gap.middleX = 0.5f * (ax + bx);
    gap.middleZ = 0.5f * (az + bz);
    // Square to the line between the edges, away from him.
    const float along = gap.width > 0.01f ? gap.width : 0.01f;
    gap.outX = -(bz - az) / along;
    gap.outZ = (bx - ax) / along;
    if (gap.outX * gap.middleX + gap.outZ * gap.middleZ < 0.0f)
    {
        gap.outX = -gap.outX;
        gap.outZ = -gap.outZ;
    }
}

inline float gapAngle(int ray) { return 2.0f * 3.14159265f * static_cast<float>(ray) / kRoomRays; }

inline void findGaps(const std::vector<float>& metres, std::vector<Gap>& out)
{
    out.clear();
    const int n = static_cast<int>(metres.size());
    const auto at = [&](int i) { const float m = metres[((i % n) + n) % n]; return m < kRoomReach ? m : kRoomReach; };
    // The wall ends where the next look goes further than the wall would, if it went on straight. Along a wall close by each look goes a good deal further than
    // the one before; that is no door.
    const auto opens = [&](int i, int next) {
        if (at(next) - at(i) < 0.6f + 0.06f * at(i))
            return false;
        const int before = i - (next - i);
        const float ax = at(before) * std::cos(gapAngle(before)), az = at(before) * std::sin(gapAngle(before));
        const float bx = at(i) * std::cos(gapAngle(i)), bz = at(i) * std::sin(gapAngle(i));
        const float cx = std::cos(gapAngle(next)), cz = std::sin(gapAngle(next)), wx = bx - ax, wz = bz - az;
        const float across = cx * wz - cz * wx;
        const float goesOn = std::fabs(across) > 0.0001f ? (ax * wz - az * wx) / across : -1.0f;       // metres to that wall, that way
        return goesOn < at(i) || goesOn > 3.0f * at(i) || at(next) - goesOn > 0.5f;
    };
    for (int i = 0; i < n; ++i)
    {
        if (!opens(i, i + 1))
            continue;
        for (int k = i + 2; k < i + n / 3; ++k)
        {
            if (opens(k - 1, k) && k > i + 1 && at(k - 1) < at(i) + 1.0f)
                break;                      // another one begins
            if (!opens(k, k - 1))
                continue;
            const float ax = at(i) * std::cos(gapAngle(i)), az = at(i) * std::sin(gapAngle(i));
            const float bx = at(k) * std::cos(gapAngle(k)), bz = at(k) * std::sin(gapAngle(k));
            Gap gap;
            setGap(gap, ax, az, bx, bz);
            gap.first = i;
            gap.last = k;
            if (gap.width > 6.0f)
                break;
            if (gap.width > 0.45f)
                out.push_back(gap);
            i = k - 1;
            break;
        }
    }
}

inline bool isRoom(bool roof, const std::vector<float>& metres)
{
    int walls = 0;
    for (std::size_t i = 0; i < metres.size(); ++i)
        walls += metres[i] < 11.0f ? 1 : 0;
    return roof && !metres.empty() && walls * 2 >= static_cast<int>(metres.size());
}

// Where he stands beside it: `side` 1 or -1, inside, an arm's length from the edge and from the wall.
inline void besideGap(const Gap& gap, float side, float& x, float& z)
{
    const float along = side * (0.5f * gap.width + 0.45f);
    x = gap.middleX - gap.outX * 0.45f - gap.outZ * along;
    z = gap.middleZ - gap.outZ * 0.45f + gap.outX * along;
}

// What it is worth to him to watch this one. `others`: of his side who do; `heard` 1: steps out there, -1: on the other side; `away`: metres to it.
inline float gapWorth(bool door, int others, float heard, float away)
{
    return (door ? 1.0f : 0.75f) * (others == 0 ? 1.0f : 0.35f / others) * (1.0f + 0.5f * heard) * (away < 12.0f ? 1.0f - 0.05f * away : 0.4f);
}

// Seconds behind the wall between two looks out of it, and how long he looks. `steps`: he hears some out there; `often`: Room.looks.
inline float glanceIn(bool steps, float pressure, float chance, float often)
{
    return often > 0.01f ? (steps ? 0.7f : 1.2f) * (0.7f + 0.8f * chance) * (1.0f + 1.8f * pressure) / often : 1000.0f;
}
inline float glanceOut(bool steps, float pressure, float chance) { return (steps ? 1.9f : 1.4f) * (0.8f + 0.7f * chance) * (1.0f - 0.55f * pressure); }

} // namespace brain
} // namespace ai
} // namespace hfe
} // namespace dice
