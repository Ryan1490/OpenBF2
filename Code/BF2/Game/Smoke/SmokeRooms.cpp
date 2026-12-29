// [CHOSEN, not recovered] docs/effects.md, fx.walls
#include "SmokeRooms.h"

#if !DEDICATED

#include "SmokeVolume.h"
#include "SmokeWalls.h"
#include "../../RendMisc/EffectLines.h"

#include <algorithm>
#include <chrono>
#include <future>
#include <memory>
#include <vector>

namespace dice {
namespace hfe {
namespace world {
namespace smoke {

namespace {

typedef std::chrono::steady_clock Clock;

const std::size_t kMost = 8;            // rooms that are kept, of three megabytes
const int         kAtOnce = 2;          // that are worked out at the same time
const float       kSame = 1.0f;         // metres: what begins so near has the same room

struct Kept
{
    Vec3              at;
    float             metres;
    bool              open;             // nothing but the ground
    Clock::time_point used;
    Volume            volume;
    std::vector<Vec3> corners;
    std::future<void> work;             // waited for before the others go

    bool ready() const { return !work.valid() || work.wait_for(std::chrono::seconds(0)) == std::future_status::ready; }
};
std::vector<std::unique_ptr<Kept> > s_kept;
Clock::time_point                   s_begun;

} // namespace

void roomFor(EffectRoomAsk& ask)
{
    ask.texels = 0;
    ask.making = false;
    const Vec3              at = { ask.at[0], ask.at[1], ask.at[2] };
    const Clock::time_point now = Clock::now();
    int working = 0;
    for (const std::unique_ptr<Kept>& one : s_kept)
    {
        const float x = one->at.x - at.x, y = one->at.y - at.y, z = one->at.z - at.z;
        const bool  ready = one->ready();
        if (!ready) ++working;
        if (x * x + y * y + z * z > kSame * kSame || one->metres < 0.95f * ask.metres)
            continue;
        one->used = now;
        ask.making = !one->open && !ready;
        if (one->open || !ready)
            return;
        const Cells cells = one->volume.cells();
        ask.texels = cells.texels;
        ask.low[0] = cells.low.x; ask.low[1] = cells.low.y; ask.low[2] = cells.low.z;
        const Vec3& start = one->volume.start();
        ask.inside[0] = start.x; ask.inside[1] = start.y; ask.inside[2] = start.z;
        return;
    }
    // One new one in each fiftieth of a second.
    if (working >= kAtOnce || now - s_begun < std::chrono::milliseconds(20))
    {
        ask.making = true;                              // nobody has looked yet
        return;
    }
    s_begun = now;
    if (s_kept.size() >= kMost)
    {
        std::vector<std::unique_ptr<Kept> >::iterator oldest = s_kept.end();
        for (std::vector<std::unique_ptr<Kept> >::iterator it = s_kept.begin(); it != s_kept.end(); ++it)
            if ((*it)->ready() && (oldest == s_kept.end() || (*it)->used < (*oldest)->used)) oldest = it;
        if (oldest == s_kept.end())
            return;
        s_kept.erase(oldest);
    }
    std::unique_ptr<Kept> made(new Kept);
    made->at = at;
    made->metres = ask.metres;
    made->used = now;
    made->open = !wallsAbout(at, made->corners, ask.metres + kBeyond);
    ask.making = !made->open;
    if (made->open)
        std::vector<Vec3>().swap(made->corners);
    else
    {
        Kept* const its = made.get();
        its->work = std::async(std::launch::async, [its] {
            Making making;
            making.from = its->at;
            making.cubic = 4.1887902f * its->metres * its->metres * its->metres;
            making.room = true;
            its->volume.make(making, its->corners);
            std::vector<Vec3>().swap(its->corners);
        });
    }
    s_kept.push_back(std::move(made));
}

void roomsGone() { s_kept.clear(); }

} // namespace smoke
} // namespace world
} // namespace hfe
} // namespace dice

#endif // !DEDICATED
