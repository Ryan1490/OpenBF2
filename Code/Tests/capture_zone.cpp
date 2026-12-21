// Where somebody counts as being at a flag (docs/capture-zones.md). Needs nothing from the engine:
//   cl /nologo /EHsc /std:c++14 Code/Tests/capture_zone.cpp && capture_zone.exe

#include "../BF2/Game/Objects/Game/CaptureZone.h"

#include <cstdio>
#include <limits>

using namespace dice::hfe;
using namespace dice::hfe::world;

namespace {

int checks = 0, failed = 0;

void check(bool holds, const char* what, int line)
{
    ++checks;
    if (!holds)
    {
        ++failed;
        std::printf("line %d: %s\n", line, what);
    }
}
#define CHECK(x) check((x), #x, __LINE__)

const Vec3 kFlag = {100.0f, 50.0f, -20.0f}, kNone = {0.0f, 0.0f, 0.0f};
const Vec3 kX = {1.0f, 0.0f, 0.0f}, kY = {0.0f, 1.0f, 0.0f}, kZ = {0.0f, 0.0f, 1.0f};

bool holds(const CaptureZones& zones, CaptureKind kind, float x, float y, float z, bool half = false, const Vec3& offset = kNone)
{
    const CaptureZone zone = captureZoneOf(zones, kind, kFlag, 10.0f, offset, half);
    const Vec3 at = {kFlag.x + x, kFlag.y + y, kFlag.z + z};
    return isInCaptureBall(zone, at) && isInCaptureZone(zone, at, kX, kY, kZ);
}

void asShipped()
{
    const CaptureZones none;
    CHECK(!none.areOwn());
    CHECK(captureRadiusForBots(none, 10.0f) == 10.0f);
    for (int kind = 0; kind < kCaptureKinds; ++kind)
    {
        const CaptureKind who = static_cast<CaptureKind>(kind);
        CHECK(holds(none, who, 9.0f, 0.0f, 0.0f) && !holds(none, who, 11.0f, 0.0f, 0.0f));
        CHECK(holds(none, who, 0.0f, -9.0f, 0.0f) && !holds(none, who, 0.0f, -9.0f, 0.0f, true));
        const Vec3 by = {20.0f, 0.0f, 0.0f};
        CHECK(holds(none, who, 25.0f, 0.0f, 0.0f, false, by) && !holds(none, who, 9.0f, 0.0f, 0.0f, false, by));
    }
}

void radii()
{
    CaptureZones zones;
    zones.radiusVehicle = 25.0f;
    CHECK(zones.areOwn());
    CHECK(holds(zones, CaptureVehicle, 20.0f, 0.0f, 0.0f) && !holds(zones, CaptureSoldier, 20.0f, 0.0f, 0.0f)
          && !holds(zones, CaptureBot, 20.0f, 0.0f, 0.0f));
    zones.radiusVehicle = 0.0f;                                         // no vehicle takes it
    CHECK(!holds(zones, CaptureVehicle, 0.5f, 0.0f, 0.0f) && holds(zones, CaptureSoldier, 0.5f, 0.0f, 0.0f));
    zones.radiusBot = 15.0f;
    CHECK(holds(zones, CaptureBot, 14.0f, 0.0f, 0.0f) && !holds(zones, CaptureSoldier, 14.0f, 0.0f, 0.0f));
    CHECK(captureRadiusForBots(zones, 10.0f) == 15.0f);
}

// A flag on a wall, and the road nine metres below it.
void below()
{
    CaptureZones zones;
    CHECK(!holds(zones, CaptureVehicle, 4.0f, -9.0f, 0.0f, true));
    const Vec3 down = {0.0f, -10.0f, 0.0f};
    zones.offsetVehicle = down;
    zones.moves = true;
    CHECK(zones.areOwn() && holds(zones, CaptureVehicle, 4.0f, -9.0f, 0.0f, true) && !holds(zones, CaptureSoldier, 4.0f, -9.0f, 0.0f, true));
    zones.radiusVehicle = 20.0f;
    CHECK(holds(zones, CaptureVehicle, 16.0f, -9.0f, 0.0f, true) && !holds(zones, CaptureVehicle, 16.0f, -11.0f, 0.0f, true));
}

void boxes()
{
    CaptureZones zones;
    const Vec3 size = {40.0f, 10.0f, 12.0f}, wide = {60.0f, 30.0f, 60.0f}, flat = {40.0f, 0.0f, 12.0f};
    zones.box = flat;
    CHECK(!zones.areOwn());                                             // a box needs three sides
    zones.box = size;
    CHECK(zones.areOwn());
    for (int kind = 0; kind < kCaptureKinds; ++kind)
    {
        const CaptureKind who = static_cast<CaptureKind>(kind);
        CHECK(holds(zones, who, 19.0f, 4.0f, 5.0f) && holds(zones, who, -19.0f, -4.0f, -5.0f, true));
        CHECK(!holds(zones, who, 21.0f, 0.0f, 0.0f) && !holds(zones, who, 0.0f, 6.0f, 0.0f) && !holds(zones, who, 0.0f, 0.0f, 7.0f));
    }
    CHECK(captureRadiusForBots(zones, 10.0f) == 6.0f);
    zones.boxVehicle = wide;
    CHECK(holds(zones, CaptureVehicle, 25.0f, 0.0f, 25.0f) && !holds(zones, CaptureSoldier, 25.0f, 0.0f, 25.0f));
    zones.radiusBot = 30.0f;                                            // a radius of their own goes before the box of all
    CHECK(holds(zones, CaptureBot, 0.0f, 0.0f, 25.0f) && !holds(zones, CaptureSoldier, 0.0f, 0.0f, 25.0f));

    // It turns with the flag.
    const CaptureZone zone = captureZoneOf(zones, CaptureSoldier, kFlag, 10.0f, kNone, false);
    const Vec3 at = {kFlag.x, kFlag.y, kFlag.z + 18.0f};
    CHECK(!isInCaptureZone(zone, at, kX, kY, kZ) && isInCaptureZone(zone, at, kZ, kY, kX));
}

void nonsense()
{
    const float nan = std::numeric_limits<float>::quiet_NaN(), inf = std::numeric_limits<float>::infinity();
    CHECK(CaptureZones::metres(nan, -1.0f) == -1.0f && CaptureZones::metres(inf, -1.0f) == 1000.0f && CaptureZones::metres(-inf, 0.0f) == 0.0f);
    CHECK(CaptureZones::metres(25.0f, -1.0f) == 25.0f && CaptureZones::metres(0.0f, -1.0f) == 0.0f && CaptureZones::metres(-7.0f, -1.0f) == -1.0f);
}

} // namespace

int main()
{
    nonsense();
    asShipped();
    radii();
    below();
    boxes();
    std::printf("capture_zone: %d checks, %d failed\n", checks, failed);
    return failed ? 1 : 0;
}
