// [CHOSEN, not recovered] See MapContacts.h.
#include "MapContacts.h"

#include "BF2HudManager.h"
#include "RadarArt.h"
#include "../Game/Command/CommandEngine.h"
#include "../Game/Command/CommandLink.h"

namespace dice {
namespace hfe {

extern hud::BF2HudManager* hudManager;

namespace contacts {
namespace {

struct State
{
    Show               show;
    std::vector<Shown> now;
    std::vector<Beam>  beams;
    double             at = -1.0, time = 0.0;
};
State s;

// Every beam of his side that goes round, by the clock of `now`.
void readBeams(double now)
{
    s.beams.clear();
    const command::State& told = command::state();
    const double ticks = world::radar::serverTicks(), step = WorldPref::getTickTime();
    if (ticks < 0.0 || !(step > 0.0))
        return;
    for (const command::BeamState& it : told.beams)
    {
        Beam one;
        one.id = it.id;
        one.since = now - (ticks - it.tick) * step;
        one.period = it.period / 1000.0;
        bool placed = false;
        for (const command::ZoneState& zone : told.zones)
            if (!zone.other && zone.id == it.id)
            {
                one.x = zone.x;
                one.z = zone.z;
                one.way = zone.mode == "cone" ? Beam::Sector : zone.mode == "pulse" ? Beam::Pulse : zone.mode == "steady" ? Beam::Steady : Beam::Round;
                one.metres = zone.radius;
                one.heading = zone.heading;
                one.half = command::kConeHalf;
                placed = true;
            }
        Vec3 at = { 0.0f, 0.0f, 0.0f };         // that of the game over one place is told by the game itself
        float metres = 0.0f, left = 0.0f;
        if (!placed && it.id == command::kDroneZone && hudManager && hudManager->droneNow(at, metres, left))
        {
            one.x = at.x;
            one.z = at.z;
            one.metres = metres;
            placed = true;
        }
        if (placed)
            s.beams.push_back(one);
    }
}

void frame()
{
    const double exact = g_system ? g_system->getExactTime() : 0.0;
    if (exact == s.at)
        return;
    s.at = exact;
    const world::radar::Display& frame = world::radar::display();
    s.time = WorldPref::getWorldTime() + meme::radarArt::sweepOffset(WorldPref::getWorldTime());
    readBeams(s.time);
    std::vector<Told> all;
    for (const world::radar::Mark& mark : frame.merged)
    {
        Told one;
        one.key = mark.key;
        one.x = mark.pos.x;
        one.z = mark.pos.z;
        one.looks = mark.heading != world::radar::noHeading;
        one.turn = one.looks ? 57.29577951308232 * mark.heading : 0.0;
        one.kind = mark.kind;
        one.measured = mark.measured;
        all.push_back(one);
    }
    // The server measures ten times a second, and tells others than its host as often.
    s.show.tell(all, s.beams, s.time, gameLogic && gameLogic->isServer() ? 0.12 : 0.35);
    s.show.shown(s.time, s.now);
}

} // anonymous namespace

const std::vector<Shown>& shown()
{
    frame();
    return s.now;
}

const Shown* of(unsigned int key)
{
    frame();
    for (const Shown& one : s.now)
        if (one.key == key)
            return &one;
    return 0;
}

bool beam(int zone, double& degrees)
{
    frame();
    for (const Beam& one : s.beams)
        if (one.id == zone && (one.way == Beam::Round || one.way == Beam::Sector))
        {
            degrees = points(one, s.time - s.show.late());
            return true;
        }
    return false;
}

int changes()
{
    frame();
    return s.show.changes();
}

} // namespace contacts
} // namespace hfe
} // namespace dice
