// [CHOSEN, not recovered] See MapContacts.h.
#include "MapContacts.h"

#include "BF2HudManager.h"
#include "RadarArt.h"
#include "../Game/Command/CommandEngine.h"
#include "../Game/Command/CommandLink.h"
#include "../Game/Objects/IPlayer.h"
#include "../Game/Objects/IObject.h"
#include "../Physics/HeightmapCluster.h"
#include "../Scene/Object/PlayerManager.h"

#include <cstdio>
#include <cstdlib>

namespace dice {
namespace hfe {

extern hud::BF2HudManager* hudManager;
namespace world { extern IBase* heightmapCluster; }

namespace contacts {
namespace {

struct State
{
    Show               show;
    std::vector<Shown> now;
    std::vector<Beam>  beams;
    command::scan::Line line;               // of a scan, and since when it goes
    double             set = 0.0;
    double             at = -1.0, time = 0.0;
    double             began = 0.0;         // the clock of `now` when the server was at its tick 0
    bool               knows = false;
};
State s;

// Every beam of his side that goes round, by the clock of `now`.
void readBeams(double now)
{
    s.beams.clear();
    s.line = command::scan::Line();
    const command::State& told = command::state();
    const double ticks = world::radar::serverTicks(), step = WorldPref::getTickTime();
    if (ticks < 0.0 || !(step > 0.0))
    {
        s.knows = false;
        return;
    }
    // The ticks are whole ones, 30 in a second, and `now` goes on with every picture: reckoned from the tick alone the beam stood still for three pictures and leapt with the next.
    const double began = now - ticks * step;
    s.began = !s.knows || std::fabs(began - s.began) > 0.2 ? began : s.began + 0.02 * (began - s.began);
    s.knows = true;
    for (const command::BeamState& it : told.beams)
    {
        if (it.id == command::kScanZone)
        {
            world::IHeightmapCluster* const land = static_cast<world::IHeightmapCluster*>(world::heightmapCluster);
            for (const command::ZoneState& zone : told.zones)
                if (zone.id == it.id && zone.effect == "scan" && land)
                {
                    command::scan::Way way = command::scan::Pass;
                    command::scan::wayOf(zone.mode, way);
                    s.line = command::scan::lineOf(way, zone.heading == 180, land->getWorldSize(), 1.0, 100.0, zone.x, zone.z, zone.radius);
                    s.line.takes = it.period / 1000.0;
                    s.set = s.began + it.tick * step;
                }
            continue;
        }
        Beam one;
        one.id = it.id;
        one.since = s.began + it.tick * step;
        one.period = it.period / 1000.0;
        one.wave = command::kPulseWave;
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

// With OPENBF2_MENU_TRACE, every two seconds: whom his radar and a drone have told him about, and how many of them have been on the map meanwhile.
void trace(const world::radar::Display& frame, double exact)
{
    static const bool s_tells = std::getenv("OPENBF2_MENU_TRACE") != 0;
    static double     s_said = 0.0;
    static int        s_lit = 0;
    if (!s_tells)
        return;
    int lit = 0, men = 0, still = 0, seen = 0;
    for (const Shown& one : s.now)
    {
        lit += one.alpha > 0.0;
        still += !one.looks;
    }
    s_lit = (std::max)(s_lit, lit);
    if (exact - s_said < 2.0 && exact >= s_said)
        return;
    s_said = exact;
    if (frame.panels.empty() && frame.merged.empty() && s.beams.empty())
        return;
    const world::IPlayer* const self = world::playerManager ? world::playerManager->getLocalHumanPlayer() : 0;
    world::IObject* const body = self ? const_cast<world::IPlayer*>(self)->getVehicle() : 0;
    double nearest = 1.0e9;
    for (const world::radar::Mark& one : frame.merged)
    {
        men += one.kind == world::radar::Infantry;
        seen += !one.echo;
        if (body)
            nearest = (std::min)(nearest, std::hypot(double(one.pos.x) - body->getAbsolutePosition().x, double(one.pos.z) - body->getAbsolutePosition().z));
    }
    std::fprintf(stderr, "Map contacts: %d radars, %d told, %d on foot, %d by a drone alone, %d without an arrow, nearest %.0f m, %d beams, at most %d lit\n", static_cast<int>(frame.panels.size()),
                 static_cast<int>(frame.merged.size()), men, seen, still, frame.merged.empty() ? 0.0 : nearest, static_cast<int>(s.beams.size()), s_lit);
    s_lit = 0;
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
        one.echo = mark.echo;
        all.push_back(one);
    }
    // The server measures ten times a second, and tells others than its host as often.
    s.show.tell(all, s.beams, s.time, gameLogic && gameLogic->isServer() ? 0.12 : 0.35);
    s.show.shown(s.time, s.now);
    trace(frame, exact);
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

bool swing(int zone, double& degrees)
{
    frame();
    for (const Beam& one : s.beams)
        if (one.id == zone && one.way == Beam::Sector)
        {
            degrees = std::remainder(points(one, s.time - s.show.late()) - one.heading, 360.0);
            return true;
        }
    return false;
}

bool pulse(int zone, double& way, double& rest)
{
    frame();
    for (const Beam& one : s.beams)
        if (one.id == zone && one.way == Beam::Pulse && one.wave > 0.0 && one.wave < 1.0)
        {
            const double part = phase(one, s.time - s.show.late());
            way = (std::min)(1.0, part / one.wave);
            rest = (std::max)(0.0, (part - one.wave) / (1.0 - one.wave));
            return true;
        }
    return false;
}

bool scan(command::scan::Line& line, double& at, bool& returns)
{
    frame();
    line = s.line;
    return command::scan::isAt(s.line, s.time - s.show.late() - s.set, at, returns);
}

int changes()
{
    frame();
    return s.show.changes();
}

} // namespace contacts
} // namespace hfe
} // namespace dice
