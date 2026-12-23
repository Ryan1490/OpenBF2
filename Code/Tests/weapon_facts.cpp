// [CHOSEN, not recovered] docs/arsenal.md: what weapons do, compared. Without the engine and without files of the game; the numbers are of the kind that
// weapons of the original game have.
#include "../BF2/Game/Arsenal/WeaponFacts.h"

#include <cmath>
#include <cstdio>

using namespace dice::hfe::arsenal;

namespace {

int s_failed = 0;

void check(bool holds, const char* what)
{
    if (holds)
        return;
    ++s_failed;
    std::printf("FAILED: %s\n", what);
}

bool near(double a, double b) { return std::fabs(a - b) < 0.01; }

Facts rifle()
{
    Facts facts;
    facts.value[Damage] = 34.0;
    facts.least = 14.0;
    facts.from = 100.0;
    facts.to = 200.0;
    facts.value[Shots] = shotsAt(facts, 0.0);
    facts.value[Rate] = 600.0;
    facts.value[Standing] = 45.0;
    facts.value[Aimed] = 36.0;
    facts.value[Magazine] = 20.0;
    return facts;
}

void damage()
{
    const Facts facts = rifle();
    check(near(damageAt(facts, 0.0), 34.0) && near(damageAt(facts, 100.0), 34.0), "whole, as far as it goes");
    check(near(damageAt(facts, 150.0), 24.0) && near(damageAt(facts, 200.0), 14.0) && near(damageAt(facts, 900.0), 14.0), "then less, evenly, and never less than that");
    check(shotsAt(facts, 0.0) == 3 && shotsAt(facts, 150.0) == 5 && shotsAt(facts, 300.0) == 8, "how many shots that takes");
    Facts exact;
    exact.value[Damage] = 25.0;
    check(shotsAt(exact, 0.0) == 4 && shotsAt(exact, 5000.0) == 4, "four times 25 are 100; it loses nothing");
    check(shotsAt(Facts(), 0.0) == 0 && damageAt(Facts(), 10.0) == 0.0 && !Facts().any() && exact.any(), "a bag of bandages hurts nobody");
    Facts grenade;
    grenade.value[Blast] = 120.0;
    grenade.value[Radius] = 10.0;
    check(near(damageAt(grenade, 0.0), 120.0) && near(damageAt(grenade, 5.0), 60.0) && damageAt(grenade, 11.0) == 0.0 && shotsAt(grenade, 0.0) == 1 && shotsAt(grenade, 11.0) == 0,
          "what bursts hurts by how near one is");
    grenade.from = 2.0;
    check(near(damageAt(grenade, 2.0), 120.0) && near(damageAt(grenade, 6.0), 60.0) && damageAt(grenade, 10.0) == 0.0, "all of it in its middle");
}

void compared()
{
    Facts before = rifle(), after = before;
    after.value[Damage] = 31.0;
    after.value[Shots] = shotsAt(after, 0.0);
    after.value[Standing] = 40.0;
    after.value[Noise] = 20.0;
    Scale scale;
    scale.add(before);
    scale.add(after);
    Facts other = before;
    other.value[Damage] = 90.0;
    other.value[Shots] = 2.0;
    other.value[Rate] = 60.0;
    scale.add(other);
    const std::vector<Row> all = rows(before, after, scale);
    check(all.size() == 7 && all[0].fact == Damage && all[0].better == -1 && all[1].fact == Shots && all[1].after == 4.0 && all[1].better == -1, "less damage and more shots are worse");
    check(all[2].fact == Rate && all[2].better == 0 && near(all[2].partBefore, 1.0), "the same rate, the best that there is");
    check(all[3].fact == Standing && all[3].better == 1 && all[3].partAfter > all[3].partBefore, "a narrower spread is better, and has the longer bar");
    check(all[6].fact == Noise && all[6].before < 0.0 && all[6].better == 0 && all[6].partBefore == 0.0, "what only one of them has is not compared");
    check(all[0].partBefore > 0.05 && all[0].partBefore < 0.2 && scale.part(Damage, 0.0) > 0.05, "the worst one still has a bar");
    check(near(Scale().part(Damage, 34.0), 0.5), "alone it is in the middle");
}

void drawn()
{
    const Facts facts = rifle();
    const double reach = reachOf(facts, facts), top = topOf(facts, facts);
    check(near(reach, 300.0) && near(top, 40.0), "round ends");
    const std::vector<Piece> pieces = curve(facts, reach, top);
    check(pieces.size() == 3 && near(pieces[0].y0, 0.85) && near(pieces[0].x1, 1.0 / 3.0) && near(pieces[1].x1, 2.0 / 3.0) && near(pieces[1].y1, 0.35) && near(pieces[2].x1, 1.0),
          "level, down, level");
    for (std::size_t i = 1; i < pieces.size(); ++i)
        check(near(pieces[i].x0, pieces[i - 1].x1) && near(pieces[i].y0, pieces[i - 1].y1), "without a gap");
    check(curve(facts, 50.0, top).size() == 1, "of a near picture only what is in it");
    Facts steady;
    steady.value[Damage] = 25.0;
    check(curve(steady, 300.0, 40.0).size() == 1 && curve(Facts(), 300.0, 40.0).empty(), "one line, or none");
    Facts grenade;
    grenade.value[Blast] = 120.0;
    grenade.value[Radius] = 10.0;
    const std::vector<Piece> burst = curve(grenade, reachOf(grenade, grenade), topOf(grenade, grenade));
    check(reachOf(grenade, grenade) == 20.0 && burst.size() == 2 && near(burst[0].x1, 0.5) && burst[1].y1 == 0.0, "of a grenade the metres around it");
}

} // anonymous namespace

static void spreads()                       // a mod whose first shots go straight does not get two rows of nothing
{
    Facts one, other;
    one.value[Damage] = other.value[Damage] = 30.0;
    one.value[Standing] = other.value[Standing] = one.value[Aimed] = other.value[Aimed] = 0.0;
    one.value[Moving] = 420.0;
    other.value[Moving] = 160.0;
    Scale scale;
    scale.add(one);
    scale.add(other);
    std::vector<Row> all = rows(one, other, scale);
    check(all.size() == 2 && all[1].fact == Moving && all[1].better == 1, "only the spread on the move");
    other.value[Standing] = 12.0;
    all = rows(one, other, scale);
    check(all.size() == 3 && all[1].fact == Standing && all[1].better == -1, "one of them has a spread: both are told");
}

int main()
{
    spreads();
    damage();
    compared();
    drawn();
    std::printf(s_failed ? "weapon facts: %d check(s) failed\n" : "weapon facts: all checks passed\n", s_failed);
    return s_failed ? 1 : 0;
}
