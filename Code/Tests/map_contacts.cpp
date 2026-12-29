// [CHOSEN, not recovered] Menu/SweepShow.h: whom a drone has found, as the map of the original game shows it. docs/commander.md, "What the drone shows".
#include "../BF2/Menu/SweepShow.h"
#include "../BF2/Game/Objects/GameLogicComp/AbilityRadarDisplay.h"

#include <cstdio>

using namespace dice::hfe::contacts;

namespace {

int s_failed = 0;
void check(bool good, const char* what)
{
    if (good)
        return;
    ++s_failed;
    std::printf("FAILED: %s\n", what);
}
bool near(double a, double b, double by) { return std::fabs(a - b) <= by; }

Beam turning(double since)
{
    Beam one;
    one.id = 1;
    one.metres = 200.0;
    one.since = since;
    return one;
}
Told man(unsigned int key, double x, double z, double measured, double turn = 90.0)
{
    Told one;
    one.key = key;
    one.x = x;
    one.z = z;
    one.looks = true;
    one.turn = turn;
    one.measured = measured;
    return one;
}
const Shown* of(const std::vector<Shown>& all, unsigned int key)
{
    for (const Shown& one : all)
        if (one.key == key)
            return &one;
    return 0;
}

} // anonymous namespace

int main()
{
    {
        // A pulse: its wave is at the edge after 45 percent of the time to the next one, and finds each on its way there.
        Beam pulse = turning(10.0);
        pulse.way = Beam::Pulse;
        pulse.period = 4.0;
        check(near(passes(pulse, 0.0, 0.0, 14.1), 14.0, 0.001), "who stands in the middle is found first");
        check(near(passes(pulse, 100.0, 0.0, 14.8), 14.9, 0.001) && near(passes(pulse, 0.0, -200.0, 15.7), 15.8, 0.001), "half way later, and at the edge last");
        check(near(phase(pulse, 11.0), 0.25, 0.001) && near(phase(pulse, 18.0), 0.0, 0.001), "how much of the time is over");
        Show all;
        std::vector<Shown> now;
        all.tell({ man(1, 200.0, 0.0, 15.8) }, { pulse }, 15.9, 0.12);
        all.shown(15.9, now);
        const Shown* one = of(now, 1);
        check(one && one->alpha <= 0.0, "not before the wave is seen there");
        all.shown(16.0, now);
        one = of(now, 1);
        check(one && one->alpha > 0.9, "and then at once");
    }
    // Against the clock from the south, a turn in 1.5708 seconds, as m_fieldabc of the game: south, east, north, west.
    const Beam beam = turning(10.0);
    check(near(points(beam, 10.0), 180.0, 0.01), "it sets out in the south");
    check(near(points(beam, 10.0 + 1.5708 / 4.0), 90.0, 0.01), "then it is in the east");
    check(near(points(beam, 10.0 + 1.5708 / 2.0), 0.0, 0.01), "then in the north");
    for (int i = 0; i < 16; ++i)
    {
        const double angle = i * 0.3927, x = 50.0 * std::sin(angle), z = 50.0 * std::cos(angle), at = passes(beam, x, z, 13.3);
        check(std::fabs(at - 13.3) <= 1.5708 / 2.0 + 0.001, "the nearest time that it is there");
        check(std::fabs(std::remainder(points(beam, at) - 57.2957795 * angle, 360.0)) < 0.1, "and there it points at him then");
    }
    Beam cone = turning(10.0);
    cone.way = Beam::Sector;
    cone.heading = 350.0;
    cone.period = 1.2;
    check(near(points(cone, 10.0), 25.0, 0.01), "a cone sets out at its right edge");
    check(near(points(cone, 10.6), 315.0, 0.01), "and turns back at the left one");
    for (int i = -3; i <= 3; ++i)
    {
        const double angle = (350.0 + 10.0 * i) / 57.2957795, at = passes(cone, 40.0 * std::sin(angle), 40.0 * std::cos(angle), 14.1);
        check(std::fabs(std::remainder(points(cone, at) - (350.0 + 10.0 * i), 360.0)) < 0.1 && std::fabs(at - 14.1) <= 0.61, "so does it find him");
    }

    // His mark comes when the beam that is drawn goes over him, stays 0.3 seconds, fades in 0.5 and is gone.
    Show show;
    std::vector<Shown> all;
    const double late = 0.12, lit = passes(beam, 100.0, 0.0, 11.9);       // in the east
    const std::vector<Beam> beams(1, beam);
    double came = -1.0, full = -1.0, gone = -1.0;
    for (double now = 11.0; now < 13.3; now += 0.01)
    {
        const double step = 0.1 * std::floor(now / 0.1);                   // the server looks ten times a second
        std::vector<Told> told;
        if (step >= lit)
            told.push_back(man(7, 100.0 + (step - lit), 0.0, 0.1 * std::ceil(lit / 0.1)));
        show.tell(told, beams, now, late);
        show.shown(now, all);
        const Shown* const one = of(all, 7);
        const double alpha = one ? one->alpha : 0.0;
        if (alpha > 0.0 && came < 0.0)
        {
            came = now;
            check(std::fabs(std::remainder(points(beam, now - late) - 90.0, 360.0)) < 4.0, "it comes with the beam");
        }
        if (alpha < 1.0 && came > 0.0 && full < 0.0)
            full = now;
        if (alpha <= 0.0 && came > 0.0 && gone < 0.0)
            gone = now;
    }
    check(near(full - came, 0.3, 0.03), "0.3 seconds as bright as ever");
    check(near(gone - came, 0.8, 0.03), "and gone after 0.8");
    check(of(all, 7) != 0, "he keeps his place in the list");

    // Two men side by side who change places keep their marks: nothing goes from one to the other.
    Show pair;
    double most = 0.0, last[2] = { 100.0, 104.0 };
    for (int i = 0; i <= 8; ++i)
    {
        const double now = 20.0 + 0.1 * i;
        pair.tell({ man(1, 100.0 + 0.5 * i, 0.0, 20.0), man(2, 104.0 - 0.5 * i, 0.0, 20.0) }, std::vector<Beam>(), now, 0.0);
        pair.shown(now, all);
        for (int k = 0; k < 2; ++k)
        {
            const Shown* const one = of(all, static_cast<unsigned int>(k + 1));
            if (!one)
                continue;
            if (one->alpha > 0.0)               // who is gone may stand anywhere
                most = std::max(most, std::fabs(one->x - last[k]));
            last[k] = one->x;
        }
    }
    check(most <= 0.75, "a mark goes as fast as the man");
    check(last[0] > 102.9 && last[1] < 101.1, "and to where he is");

    // Found again somewhere else he is there at once.
    pair.tell({ man(1, 150.0, 60.0, 22.0) }, std::vector<Beam>(), 22.0, 0.0);
    pair.shown(22.0, all);
    check(of(all, 1) && near(of(all, 1)->x, 150.0, 0.001) && near(of(all, 1)->z, 60.0, 0.001), "no mark goes over the map to where he is found next");

    // What another radar tells, without knowing where he looks, is there as long as it is told, and is seen to be old: a jet is half a kilometre further by then.
    Show plain;
    Told dot = man(3, 10.0, 10.0, 30.0);
    dot.looks = false;
    dot.echo = true;
    double least = 1.0;
    for (int i = 0; i < 40; ++i)
    {
        dot.measured = 30.0 + 0.1 * i;
        plain.tell(std::vector<Told>(1, dot), beams, 30.0 + 0.1 * i, 0.12);
        plain.shown(30.0 + 0.1 * i, all);
        least = std::min(least, of(all, 3) ? of(all, 3)->alpha : 0.0);
    }
    check(least >= 1.0, "a contact of another radar does not blink");
    plain.tell(std::vector<Told>(), beams, 34.2, 0.12);
    plain.shown(34.2, all);
    check(of(all, 3) && of(all, 3)->alpha < 1.0, "it fades when it is lost");
    plain.tell(std::vector<Told>(), beams, 35.0, 0.12);
    plain.shown(35.0, all);
    check(!of(all, 3), "and is gone");
    dot.measured = 40.0;
    double before = 2.0, first = 0.0, half = 0.0, old = 0.0;
    bool falls = true;
    for (int i = 0; i <= 80; ++i)
    {
        plain.tell(std::vector<Told>(1, dot), beams, 40.0 + 0.1 * i, 0.12);
        plain.shown(40.0 + 0.1 * i, all);
        const double is = of(all, 3) ? of(all, 3)->alpha : 0.0;
        falls = falls && is <= before + 1e-9;
        before = is;
        (i == 5 ? first : i == 25 ? half : old) = is;
    }
    check(first >= 1.0, "fresh, it is all there");
    check(falls && half < 0.8 && half > 0.4, "it grows faint while nobody measures it again");
    check(old > 0.2 && old < 0.4, "and stays that faint for as long as the radar remembers it");
    dot.measured = 48.2;
    plain.tell(std::vector<Told>(1, dot), beams, 48.2, 0.12);
    plain.shown(48.2, all);
    check(of(all, 3) && of(all, 3)->alpha >= 1.0, "the next turn finds it again");

    // A drone and a radar have the same man: he does not go away between two turns of the beam, and points to where the server says.
    Show both;
    least = 1.0;
    bool points_ = true;
    for (int i = 0; i <= 60; ++i)
    {
        const double now = 60.0 + 0.1 * i;
        Told him = man(5, 100.0 + 0.4 * i, 0.0, 60.0 + 1.0 * std::floor(0.1 * i), 200.0);
        him.echo = true;
        both.tell(std::vector<Told>(1, him), std::vector<Beam>(1, turning(60.0)), now, 0.12);
        both.shown(now + 0.01, all);
        least = std::min(least, of(all, 5) ? of(all, 5)->alpha : 0.0);
        points_ = points_ && of(all, 5) && of(all, 5)->looks && near(of(all, 5)->turn, 200.0, 0.5);
    }
    check(least >= 0.9, "a radar has him: he stays there");
    check(points_, "and his arrow is where he looks");
    const int changed = both.changes();
    Told dot5 = man(5, 124.0, 0.0, 66.0);
    dot5.looks = false;
    dot5.echo = true;
    both.tell(std::vector<Told>(1, dot5), std::vector<Beam>(), 66.2, 0.12);
    both.shown(66.2, all);
    check(of(all, 5) && !of(all, 5)->looks && of(all, 5)->alpha > 0.9, "without a direction he is a dot");
    check(both.changes() > changed, "and whoever has a list of them hears of it");

    // The radar loses him, and he is again only there with the beam.
    Show lone;
    Told seen = man(6, 100.0, 0.0, 70.0);
    seen.echo = true;
    lone.tell(std::vector<Told>(1, seen), std::vector<Beam>(), 70.0, 0.0);
    seen.echo = false;
    for (int i = 1; i <= 14; ++i)
        lone.tell(std::vector<Told>(1, seen), std::vector<Beam>(), 70.0 + 0.1 * i, 0.0);
    lone.shown(71.4, all);
    check(of(all, 6) && of(all, 6)->alpha <= 0.0, "then he goes with the beam of the drone");

    using namespace dice::hfe::world::radar;
    {
        // What comes from several of them is one mark. The later says where he is; where he looks counts more than where he goes, and that more than nothing.
        std::vector<Mark> marks;
        Mark drone = { { 1.0f, 0.0f, 0.0f }, 9u, Infantry, -1, 10.0, 0.0, 12.0, 0u };
        drone.heading = 1.5f;
        drone.facing = true;
        Mark radar = { { 2.0f, 0.0f, 0.0f }, 9u, Infantry, -1, 11.0, 0.0, 15.0, 0u };
        radar.echo = true;
        Mark goes = { { 3.0f, 0.0f, 0.0f }, 9u, Infantry, 0, 12.0, 0.0, 15.0, 0u };
        goes.echo = true;
        goes.heading = 0.2f;
        Display::merge(marks, drone);
        check(marks.size() == 1 && marks[0].heading == 1.5f && !marks[0].echo, "the drone alone");
        Display::merge(marks, radar);
        check(marks.size() == 1 && marks[0].pos.x == 2.0f && marks[0].measured == 11.0, "the later one says where he is");
        check(marks[0].heading == 1.5f && marks[0].facing && marks[0].echo, "the drone still says where he looks, and a radar has him");
        Display::merge(marks, goes);
        check(marks[0].pos.x == 3.0f && marks[0].heading == 1.5f && marks[0].slot == 0, "where he goes does not count while somebody knows where he looks");
        marks.clear();
        Display::merge(marks, goes);
        Display::merge(marks, radar);
        check(marks[0].heading == 0.2f && !marks[0].facing && marks[0].pos.x == 3.0f, "a radar that tells nothing takes nothing away");
        Display::merge(marks, drone);
        check(marks.size() == 1 && marks[0].pos.x == 3.0f && marks[0].heading == 1.5f && marks[0].echo, "whichever comes first");
        drone.measured = 13.0;
        drone.heading = 0.5f;
        Display::merge(marks, drone);
        check(marks[0].pos.x == 1.0f && marks[0].heading == 0.5f, "a newer look counts");
    }
    {
        // Where he goes: two findings, two metres apart.
        Course way;
        way.found(0.0f, 0.0f);
        check(!way.known, "found once, nobody knows where he goes");
        way.found(0.5f, 0.0f);
        way.found(0.0f, 0.75f);
        check(!way.known, "half a metre is nothing: the places come in quarters of one");
        way.found(0.0f, 5.0f);
        check(way.known && near(way.turn, 0.0, 0.01), "he goes to the north");
        way.found(5.0f, 5.0f);
        check(near(way.turn, 1.5708, 0.01), "then to the east");
        way.found(5.25f, 5.0f);
        check(way.known && near(way.turn, 1.5708, 0.01), "who stops keeps his arrow");
        for (int i = 1; i <= 12; ++i)
            way.found(5.0f, 5.0f - 0.25f * i);
        check(near(std::fabs(way.turn), 3.1416, 0.13), "and slowly, he gets there too");
    }
    {
        // ObjectTemplate.Ability.radarDirection [class] None, Moving or Facing
        Policy one;
        check(one.tells(Infantry, Tells::Moving) == Tells::Moving && one.tells(Tank, Tells::Facing) == Tells::Facing, "unset, it is as usual for what it is");
        check(one.configure("radarDirection", "Facing") && one.tells(Infantry, Tells::Moving) == Tells::Facing, "for all");
        check(one.configure("radarDirection", "Infantry None") && one.tells(Infantry, Tells::Moving) == Tells::None && one.tells(Tank, Tells::Moving) == Tells::Facing, "for one class");
        check(one.configure("radarDirection", "moving") && one.tells(Tank, Tells::Facing) == Tells::Moving && one.tells(Infantry, Tells::Facing) == Tells::None, "the class goes before all");
        check(!one.configure("radarDirection", "sideways") && !one.configure("radarDirection", "1") && !one.configure("radarDirection", "Infantry") && !one.configure("radarDirection", "Soldier None"),
              "nothing else");
        check(!one.configure("radarMinSpeed", "Facing") && one.configure("radarMinSpeed", "Infantry 0.5"), "and the others take numbers as before");
    }

    std::printf(s_failed ? "%d failed\n" : "map_contacts: all good\n", s_failed);
    return s_failed ? 1 : 0;
}
