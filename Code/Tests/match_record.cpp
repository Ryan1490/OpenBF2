// What a player has done in a round: Game/Records/Record.h, docs/records.md
#include "../BF2/Game/Records/Record.h"

#include <cstdio>

using namespace dice::hfe::records;

static int s_failed = 0;
#define CHECK(what) do { if (!(what)) { std::printf("line %d: %s\n", __LINE__, #what); ++s_failed; } } while (0)

int main()
{
    Book book;
    const std::vector<int> side = { 1, 2, 3, 4 };
    CHECK(book.of(1, side, 0.0).player == 1 && book.of(1, side, 0.0).lives == -1 && book.of(1, std::vector<int>(), 0.0).weapons.empty());
    book.spawns(1, 10.0, "Reactors");
    book.spawns(9, 10.0, "");
    book.hit(1, 9, 20.0, 30.0, "p90+laser", 40.0, false, true, "Lopez", "Kim");
    book.hit(2, 9, 20.5, 25.0, "m4", 90.0, false, true, "Persson", "Kim");
    book.hit(1, 9, 21.0, 45.0, "p90+laser", 20.0, true, true, "Lopez", "Kim");
    book.dies(9, 21.0);
    {
        const Sheet own = book.of(1, side, 30.0), mate = book.of(2, side, 30.0), enemy = book.of(9, side, 30.0);
        CHECK(own.lives == 20 && own.deeds[Killed] == 1 && own.usual[Killed] == 0.25 && own.weapons.size() == 1 && own.weapons[0].hits == 2 && own.weapons[0].kills == 1 && own.weapons[0].metres == 30.0);
        CHECK(own.moments.size() == 2 && own.moments[0].what == Moment::Kill && own.moments[0].who == "Kim" && own.moments[0].with == "p90+laser" && own.moments[0].amount == 20 && own.moments[0].ago == 9
              && own.moments[1].what == Moment::Spawn && own.moments[1].who == "Reactors");
        CHECK(mate.deeds[Helped] == 1 && mate.deeds[Killed] == 0);
        CHECK(enemy.lives == -1 && enemy.deeds[Fell] == 1 && enemy.moments[0].what == Moment::Death && enemy.moments[0].who == "Lopez" && enemy.moments[1].what == Moment::Wound && enemy.moments[1].amount == 55);
        CHECK(enemy.underFire == 9);
    }
    book.dies(9, 22.0);                                     // he is dead already
    CHECK(book.of(9, side, 30.0).deeds[Fell] == 1);
    book.spawns(9, 40.0, "");
    CHECK(book.of(9, side, 41.0).underFire == -1);
    book.hit(1, 2, 42.0, 5.0, "p90+laser", 3.0, false, false, "Lopez", "Persson");      // one of his own
    CHECK(book.of(1, side, 43.0).deeds[OwnSide] == 1 && book.of(1, side, 43.0).weapons[0].hits == 2 && book.of(2, side, 43.0).underFire == 1);
    book.hit(1, 1, 44.0, 8.0, "", 0.0, false, false, "Lopez", "Lopez");                 // a fall
    CHECK(book.of(1, side, 45.0).deeds[OwnSide] == 1 && book.of(1, side, 45.0).underFire == -1 && book.of(1, side, 45.0).moments[0].what == Moment::Wound);
    book.wrecks(1, 50.0, "ustnk_m1a2", "smaw", 96.4);
    book.did(1, Supplied, Moment::Supply, 51.0, "Lindgren");
    book.did(1, Supplied, Moment::Supply, 52.0, "Lindgren");
    book.did(1, Took, Moment::Flag, 53.0, "Construction Site");
    std::map<std::string, std::pair<int, int>> fired;
    fired["p90"] = std::make_pair(212, 51);
    fired["mines"] = std::make_pair(3, 0);
    fired["knife"] = std::make_pair(0, 0);
    book.shots(1, fired);
    Sheet own = book.of(1, side, 60.0);
    CHECK(own.deeds[Destroyed] == 1 && own.deeds[Supplied] == 2 && own.deeds[Took] == 1 && own.moments[0].what == Moment::Flag && own.moments[1].amount == 2 && own.moments[2].amount == 96);
    CHECK(own.weapons.size() == 2 && own.weapons[0].name == "p90+laser" && own.weapons[0].shots == 212 && own.weapons[0].hits == 51 && own.weapons[1].name == "mines" && own.weapons[1].shots == 3);
    CHECK(book.of(1, side, 60.0 + 200.0).moments.empty());
    own.health = 64;
    own.breath = 40;
    own.points = 34;
    own.usualPoints = 21;
    own.loads.push_back(Load());
    own.loads[0].name = "smaw\tx";
    own.loads[0].rounds = 1;
    own.loads[0].whole = 5;
    Sheet back;
    CHECK(read(write(own), back) && write(back).size() == write(own).size() && back.health == 64 && back.weapons[0].metres == 30.0 && back.moments.size() == own.moments.size()
          && back.loads.size() == 1 && back.loads[0].name == "smaw x" && back.loads[0].whole == 5 && back.usualPoints == 21 && back.deeds[Supplied] == 2);
    CHECK(!read("", back) && !read("hello", back) && back.health == 64 && read("v 2\nnews\t1\nmoment\t1\tdances\ta\tb\t1\ndeed\tflies\t1\t1\n", back) && back.moments.empty());
    for (int i = 0; i < 100; ++i)                           // it does not grow without end
        book.did(3, Healed, Moment::Heal, 100.0 + i * 5.0, i % 2 ? "a" : "b");
    CHECK(book.of(3, side, 600.0).moments.size() <= 24 && book.of(3, side, 600.0).deeds[Healed] == 100);
    book.leaves(1);
    CHECK(book.of(1, side, 60.0).weapons.empty());
    std::printf(s_failed ? "%d failed\n" : "match_record: all well\n", s_failed);
    return s_failed ? 1 : 0;
}
