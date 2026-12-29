// Build and run: see docs/bot-brain.md, "Inside a house". RoomRules.h alone, no engine.
#include "../BF2/AI/AIDLL/AI/Brain/RoomRules.h"

#include <cmath>
#include <cstdio>

using namespace dice::hfe::ai::brain;

static int checks = 0, failed = 0;
#define CHECK(what) do { ++checks; if (!(what)) { ++failed; std::printf("line %d: %s\n", __LINE__, #what); } } while (0)

// A room of 8 by 6 metres with walls between (0,0) and (8,6), a door 1 m wide in the wall x = 8 about z = 2 and a window 1.2 m wide in z = 6 about x = 3.
static float wallAt(float x, float z, float angle)
{
    const float dx = std::cos(angle), dz = std::sin(angle);
    float best = 30.0f;
    const auto hit = [&](float metres) { if (metres > 0.001f && metres < best) best = metres; };
    const auto within = [](float at, float most) { return at > -0.01f && at < most + 0.01f; };           // the walls end at the corners
    if (dx > 0.0001f) { const float m = (8.0f - x) / dx, at = z + dz * m; if (within(at, 6.0f) && (at < 1.5f || at > 2.5f)) hit(m); }
    if (dx < -0.0001f && within(z - dz * x / dx, 6.0f)) hit(-x / dx);
    if (dz > 0.0001f) { const float m = (6.0f - z) / dz, at = x + dx * m; if (within(at, 8.0f) && (at < 2.4f || at > 3.6f)) hit(m); }
    if (dz < -0.0001f && within(x - dx * z / dz, 8.0f)) hit(-z / dz);
    return best;
}

// The same room, but its door goes to a passage: the wall across it is 1.2 m behind the door.
static float passageAt(float x, float z, float angle)
{
    const float dx = std::cos(angle), free = wallAt(x, z, angle);
    return dx > 0.0001f && free >= 29.0f ? (9.2f - x) / dx : free;
}

static std::vector<float> roundOf(float x, float z)
{
    std::vector<float> metres;
    for (int i = 0; i < kRoomRays; ++i)
        metres.push_back(wallAt(x, z, 2.0f * 3.14159265f * i / kRoomRays));
    return metres;
}

int main()
{
    std::vector<Gap> gaps;
    findGaps(roundOf(3.0f, 3.0f), gaps);
    CHECK(gaps.size() == 2);                                                    // the door and the window, nothing else
    for (std::size_t i = 0; i < gaps.size(); ++i)
    {
        const float x = 3.0f + gaps[i].middleX, z = 3.0f + gaps[i].middleZ;
        const bool door = std::fabs(x - 8.0f) < 0.5f && std::fabs(z - 2.0f) < 0.4f, window = std::fabs(x - 3.0f) < 0.4f && std::fabs(z - 6.0f) < 0.5f;
        CHECK(door || window);
        CHECK(gaps[i].width > 0.6f && gaps[i].width < 1.9f);
        // It looks out of the room.
        CHECK(door ? gaps[i].outX > 0.8f : gaps[i].outZ > 0.8f);
    }
    findGaps(roundOf(6.5f, 4.5f), gaps);                                        // from a corner, aslant
    CHECK(gaps.size() == 2);
    std::vector<float> passage;
    for (int i = 0; i < kRoomRays; ++i)
        passage.push_back(passageAt(4.0f, 3.0f, 2.0f * 3.14159265f * i / kRoomRays));
    findGaps(passage, gaps);
    CHECK(gaps.size() == 2);
    for (int spot = 0; spot < 6; ++spot)                                        // wherever he stands, and no corner of the room is taken for a door
    {
        static const float at[][2] = {{1.0f, 1.0f}, {7.0f, 5.2f}, {0.6f, 5.3f}, {4.0f, 0.5f}, {5.5f, 3.0f}, {2.0f, 4.0f}};
        findGaps(roundOf(at[spot][0], at[spot][1]), gaps);
        CHECK(gaps.size() >= 1 && gaps.size() <= 2);
        for (std::size_t i = 0; i < gaps.size(); ++i)
        {
            const float x = at[spot][0] + gaps[i].middleX, z = at[spot][1] + gaps[i].middleZ;
            CHECK((std::fabs(x - 8.0f) < 0.7f && std::fabs(z - 2.0f) < 0.9f) || (std::fabs(x - 3.0f) < 1.1f && std::fabs(z - 6.0f) < 0.7f));     // aslant and 5 m off it is a metre wrong
        }
    }
    std::vector<float> field(kRoomRays, 30.0f);
    findGaps(field, gaps);
    CHECK(gaps.empty());                                                        // no walls, no door

    // A room: a roof, and walls on most sides.
    CHECK(isRoom(true, roundOf(3.0f, 3.0f)) && !isRoom(false, roundOf(3.0f, 3.0f)) && !isRoom(true, field));

    // Beside it, on the inside, an arm's length from the wall; one on either side.
    Gap door;
    door.middleX = 5.0f; door.middleZ = -1.0f; door.width = 1.0f; door.outX = 1.0f; door.outZ = 0.0f;
    float x = 0.0f, z = 0.0f;
    besideGap(door, 1.0f, x, z);
    CHECK(x < 4.7f && x > 4.2f && std::fabs(std::fabs(z + 1.0f) - 0.95f) < 0.1f);
    float x2 = 0.0f, z2 = 0.0f;
    besideGap(door, -1.0f, x2, z2);
    CHECK(std::fabs(x2 - x) < 0.01f && (z2 + 1.0f) * (z + 1.0f) < 0.0f);

    // Whose turn it is: nobody watches the door that another one watches, as long as there is one that nobody does.
    CHECK(gapWorth(true, 0, 0.0f, 3.0f) > gapWorth(true, 1, 0.0f, 3.0f) && gapWorth(false, 0, 0.0f, 3.0f) > gapWorth(true, 1, 0.0f, 3.0f));
    CHECK(gapWorth(true, 0, 0.0f, 3.0f) > gapWorth(false, 0, 0.0f, 3.0f));      // through a door they come in
    CHECK(gapWorth(false, 0, 1.0f, 3.0f) > gapWorth(true, 0, -1.0f, 3.0f));     // steps out there
    CHECK(gapWorth(true, 0, 0.0f, 2.0f) > gapWorth(true, 0, 0.0f, 9.0f));

    // At his post he looks out again and again: a second or two each time, and back behind the wall for as long.
    CHECK(glanceIn(false, 0.0f, 0.5f, 1.0f) > 0.8f && glanceIn(false, 0.0f, 0.5f, 1.0f) < 2.5f && glanceOut(false, 0.0f, 0.5f) > 1.0f && glanceOut(false, 0.0f, 0.5f) < 2.6f);
    CHECK(glanceIn(true, 0.0f, 0.5f, 1.0f) < glanceIn(false, 0.0f, 0.5f, 1.0f));                       // steps out there: sooner
    CHECK(glanceIn(false, 0.9f, 0.5f, 1.0f) > 1.8f * glanceIn(false, 0.0f, 0.5f, 1.0f) && glanceOut(false, 0.9f, 0.5f) < glanceOut(false, 0.0f, 0.5f));    // under fire: seldom, and short
    CHECK(glanceIn(false, 0.0f, 0.5f, 2.0f) < glanceIn(false, 0.0f, 0.5f, 1.0f) && glanceIn(false, 0.0f, 0.5f, 0.0f) > 100.0f);                            // Room.looks
    std::printf("bot_rooms: %d checks, %d failed\n", checks, failed);
    return failed != 0;
}
