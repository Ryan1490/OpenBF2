// [CHOSEN, not recovered] docs/command-assets.md: whom a jammed place touches, what the other commander is told of it, and the men who are not there. Without the
// engine and without files of the game.
#include "../BF2/Game/Command/JamField.h"

#include <cstdio>

using namespace dice::hfe::command::jam;

namespace {

int s_failed = 0;

void check(bool holds, const char* what)
{
    if (holds)
        return;
    ++s_failed;
    std::printf("FAILED: %s\n", what);
}

Zone zoneOf(unsigned int effect, unsigned int who = Everybody)
{
    Zone zone;
    zone.id = 3;
    zone.team = 1;
    zone.effect = effect;
    zone.who = who;
    zone.x = 100.0f;
    zone.y = 20.0f;
    zone.z = -50.0f;
    zone.radius = 100.0f;
    zone.since = 10.0;
    zone.until = 40.0;
    return zone;
}

Body bodyOf(int team, unsigned int who, float x, float y, float z)
{
    Body body;
    body.team = team;
    body.who = who;
    body.x = x;
    body.y = y;
    body.z = z;
    return body;
}

void words()
{
    check(effectOf("blind") == Map && effectOf("shield") == (Lock | Cover) && effectOf("both") == (Map | Lock | Cover) && effectOf("decoys") == Decoys, "the effects");
    check(effectOf("map") == Map && effectOf("lock") == Shield && effectOf("cover") == Shield && effectWord("cover") == "shield" && effectWord("map") == "blind", "their older words");
    check(effectOf("") == 0 && effectOf("Map") == 0 && effectOf("everything") == 0 && effectWord("everything").empty(), "no other effect");
    for (const char* const word : { "blind", "shield", "both", "decoys" })
        check(effectName(effectOf(word)) == word, "and their names");
    check(effectName(0) == "-", "none has none");
    check(whoOf("all") == Everybody && whoOf("foot") == Foot && whoOf("ground-air") == (Ground | Air) && whoOf("ground, sea") == (Ground | Sea), "whom it means");
    check(whoOf("") == 0 && whoOf("foot tanks") == 0, "one word that is none spoils it");
}

void times()
{
    const std::vector<Zone> one(1, zoneOf(Map));
    const Body enemy = bodyOf(2, Foot, 100.0f, 21.0f, -50.0f);
    check(!mapJammed(one, enemy, 10.5) && mapJammed(one, enemy, 11.0) && mapJammed(one, enemy, 39.9) && !mapJammed(one, enemy, 40.0), "from a second after it begins until it ends");
    check(strength(one[0], 10.0) == 0.0f && std::fabs(strength(one[0], 10.5) - 0.5f) < 0.01f && strength(one[0], 20.0) == 1.0f && strength(one[0], 40.0) == 0.0f, "it rises and fades");
}

void maps()
{
    std::vector<Zone> one(1, zoneOf(Map));
    check(mapJammed(one, bodyOf(2, Foot, 199.0f, 21.0f, -50.0f), 20.0) && !mapJammed(one, bodyOf(2, Foot, 201.0f, 21.0f, -50.0f), 20.0), "within its circle");
    check(!mapJammed(one, bodyOf(1, Foot, 100.0f, 21.0f, -50.0f), 20.0), "not his own men");
    check(mapJammed(one, bodyOf(2, Air, 100.0f, 319.0f, -50.0f), 20.0) && !mapJammed(one, bodyOf(2, Air, 100.0f, 321.0f, -50.0f), 20.0), "as high as it reaches");
    one[0].who = Ground | Air;
    check(!mapJammed(one, bodyOf(2, Foot, 100.0f, 21.0f, -50.0f), 20.0) && mapJammed(one, bodyOf(2, Ground, 100.0f, 21.0f, -50.0f), 20.0), "only whom it means");
    one[0].effect = Lock;
    check(!mapJammed(one, bodyOf(2, Ground, 100.0f, 21.0f, -50.0f), 20.0), "one for missiles leaves the map alone");
    check(!mapJammed(std::vector<Zone>(), bodyOf(2, Foot, 0.0f, 0.0f, 0.0f), 20.0), "nothing without a zone");
}

void measures()
{
    const std::vector<Zone> one(1, zoneOf(Map, Air));
    check(hides(one, 2, 100.0f, 21.0f, -50.0f, -1.0f, 20.0), "a drone of the other side sees nothing there, whomever it means");
    check(!hides(one, 1, 100.0f, 21.0f, -50.0f, -1.0f, 20.0), "his own does");
    check(!hides(one, 2, 300.0f, 21.0f, -50.0f, -1.0f, 20.0), "nor beside it");
    check(!hides(one, 2, 100.0f, 21.0f, -50.0f, 39.0f, 20.0) && hides(one, 2, 100.0f, 21.0f, -50.0f, 41.0f, 20.0), "a radar that is very near still sees");
}

void missiles()
{
    std::vector<Zone> one(1, zoneOf(Lock));
    const Body inside = bodyOf(2, Ground, 100.0f, 21.0f, -50.0f), far = bodyOf(2, Ground, 400.0f, 21.0f, -50.0f), plane = bodyOf(1, Air, 100.0f, 200.0f, -300.0f);
    check(refuses(one, inside, plane, 20.0) && !refuses(one, far, plane, 20.0), "who stands in it finds no target, who stands beside it does");
    check(!refuses(one, plane, inside, 20.0), "the side that jams is not touched");
    check(!refuses(one, inside, bodyOf(1, Air, 100.0f, 50.0f, -50.0f), 20.0), "very near it works");
    one[0].who = Foot;
    check(!refuses(one, inside, plane, 20.0), "only whom it means: here men on foot");
    one[0] = zoneOf(Cover);
    const Body covered = bodyOf(1, Air, 150.0f, 120.0f, -50.0f);
    check(refuses(one, far, covered, 20.0) && !refuses(one, far, plane, 20.0), "cover: what is in it of his is not found, what is beside it is");
    check(!refuses(one, bodyOf(1, Ground, 400.0f, 21.0f, -50.0f), bodyOf(2, Air, 150.0f, 120.0f, -50.0f), 20.0), "it does not cover the enemy");
    one[0].who = Ground;
    check(!refuses(one, far, covered, 20.0), "cover: only what it means");
    one[0] = zoneOf(Cover);                 // a missile that has been locked before he drove in, and is at his heels
    const Body missile = bodyOf(2, Ground, covered.x + 5.0f, covered.y, covered.z + 5.0f);
    check(!refuses(one, missile, covered, 20.0) && refuses(one, missile, covered, 20.0, between(far, covered)), "on its last metres a missile does not find him again: who has fired it is far");
    check(!refuses(one, missile, covered, 20.0, 15.0f), "and it does if he stands next to him");
}

void known()
{
    check(isKnown(zoneOf(Map)) && isKnown(zoneOf(Map | Shield)), "the other side is told where its maps are blind");
    check(!isKnown(zoneOf(Shield)) && !isKnown(zoneOf(Decoys)) && !isKnown(zoneOf(0)), "but not where its missiles find nothing, nor of men who are not there");
}

void shields()
{
    const std::vector<Zone> one(1, zoneOf(Shield));
    const Body inside = bodyOf(2, Ground, 100.0f, 21.0f, -50.0f), far = bodyOf(2, Ground, 400.0f, 21.0f, -50.0f);
    check(refuses(one, far, bodyOf(1, Air, 150.0f, 120.0f, -50.0f), 20.0) && refuses(one, inside, bodyOf(1, Air, 100.0f, 200.0f, -300.0f), 20.0), "no missile of the enemy into it, and none out of it");
    check(!mapJammed(one, inside, 20.0) && !hides(one, 2, 100.0f, 21.0f, -50.0f, -1.0f, 20.0), "his map is left alone");
}

void ghosts()
{
    const Zone zone = zoneOf(Decoys);
    float fastest = 0.0f, furthest = 0.0f;
    for (int which = 0; which < kGhosts; ++which)
        for (double time = 10.0; time < 40.0; time += 0.1)
        {
            const Ghost a = ghostOf(zone, which, time), b = ghostOf(zone, which, time + 0.1);
            fastest = (std::max)(fastest, std::hypot(a.x - b.x, a.z - b.z) * 10.0f);
            furthest = (std::max)(furthest, std::hypot(a.x - zone.x, a.z - zone.z));
        }
    check(fastest < 6.0f, "nobody runs faster than a man, or jumps");
    check(fastest > 1.0f, "they move");
    check(furthest <= zone.radius, "they stay in it");
    check(ghostOf(zone, 0, 20.0).x == ghostOf(zone, 0, 20.0).x && ghostOf(zone, 0, 20.0).x != ghostOf(zone, 1, 20.0).x, "each his own way, the same for everybody");
}

} // anonymous namespace

int main()
{
    words();
    times();
    maps();
    measures();
    missiles();
    known();
    shields();
    ghosts();
    std::printf(s_failed ? "jam field: %d check(s) failed\n" : "jam field: all checks passed\n", s_failed);
    return s_failed ? 1 : 0;
}
