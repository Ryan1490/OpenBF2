// Badges, medals and ribbons: Game/Career/Awards.h, docs/career.md
#include "../BF2/Game/Career/Awards.h"
#include "../BF2/Game/Career/Shelf.h"

#include <cstdio>
#include <set>

using namespace dice::hfe::career;

static int s_failed = 0;
#define CHECK(what) do { if (!(what)) { std::printf("line %d: %s\n", __LINE__, #what); ++s_failed; } } while (0)

static bool has(const std::vector<Fresh>& got, int id, int level)
{
    for (const Fresh& one : got)
        if (one.id == id && one.level == level)
            return true;
    return false;
}

static const std::vector<Need>& needsOf(const Book& book, int id, int level)
{
    static const std::vector<Need> s_none;
    for (const Award& one : book.awards)
        if (one.id == id)
            return one.levels[level - 1];
    return s_none;
}

int main()
{
    const Book book = standardBook();
    When today;
    today.day = 20261223;
    today.place = "dalian_plant";
    long now, least;
    {
        std::set<int> ids;                                  // the whole of what the game has pictures of, each once
        int kinds[3] = {};
        for (const Award& one : book.awards)
        {
            ids.insert(one.id);
            ++kinds[one.kind];
            CHECK(one.levels.size() == (one.kind == Badge ? 3u : 1u));
        }
        CHECK(ids.size() == book.awards.size() && kinds[Badge] == 20 && kinds[Medal] == 19 && kinds[Ribbon] == 20);
        for (int i = 0; i < CountEnd; ++i)
            CHECK(countNamed(countName(i)) == i);
        CHECK(countNamed("nothing") == -1 && isTime(TimeAll) && isTime(TimeAgainstUs) && !isTime(First) && !isTime(Kills));
        CHECK(forAccessory(book, 0) == 10 && forAccessory(book, 4) == 80 && forAccessory(book, 9) == 80);
    }
    {
        Service own;                                        // five of the enemy as an assault soldier
        own.counted.add(KillsAs2, 4);
        CHECK(got(book, own, today).empty() && part(needsOf(book, 1031119, 1), own, now, least) == 0.8 && now == 4 && least == 5);
        std::vector<Fresh> near = soon(book, own, 3);
        CHECK(near.size() == 1 && near[0].id == 1031119 && near[0].level == 1);
        own.counted.add(KillsAs2, 1);
        std::vector<Fresh> fresh = got(book, own, today);
        CHECK(fresh.size() == 1 && has(fresh, 1031119, 1) && got(book, own, today).empty() && own.has[1031119][0].place == "dalian_plant");
        own.counted.ends();                                 // another round begins at nothing, and the best one stays
        CHECK(own.counted.of[KillsAs2].all == 5 && own.counted.of[KillsAs2].best == 5 && own.counted.of[KillsAs2].round == 0 && own.counted.of[KillsAs2].last == 5);
        own.counted.add(KillsAs2, 6);
        CHECK(got(book, own, today).empty() && part(needsOf(book, 1031119, 2), own, now, least) == 0.6 && now == 6);
        own.counted.add(KillsAs2, 14);                      // two levels at once
        fresh = got(book, own, today);
        CHECK(fresh.size() == 2 && has(fresh, 1031119, 2) && has(fresh, 1031119, 3) && own.has[1031119].size() == 3);
        own.counted.ends();
        CHECK(own.counted.of[KillsAs2].all == 25 && own.counted.of[KillsAs2].best == 20);
        near = soon(book, own, 9);                          // nothing more of that badge; the medals for all seven classes have one of them
        CHECK(near.size() == 3 && near[0].id == 2020903 && near[1].id == 2020913 && near[2].id == 2020919);
    }
    {
        Service own;                                        // the badge of all seven classes: the medal comes in the same look
        for (int place = 0; place < 6; ++place)
            own.counted.add(static_cast<Count>(KillsAs0 + place), 5);
        CHECK(got(book, own, today).size() == 6 && !own.has.count(2020903) && part(needsOf(book, 2020903, 1), own, now, least) > 0.8 && now == 6 && least == 7);
        own.counted.add(KillsAs6, 5);
        const std::vector<Fresh> fresh = got(book, own, today);
        CHECK(has(fresh, 1031120, 1) && has(fresh, 2020903, 1) && !own.has.count(2020913));
    }
    {
        Service own;                                        // two needs: both, and the further one is told
        own.counted.add(Deaths, 20);
        CHECK(part(needsOf(book, 2191608, 1), own, now, least) == 0.0 && now == 0 && least == 5);
        own.counted.add(Kills, 4);
        CHECK(got(book, own, today).empty());
        own.counted.add(Kills, 1);
        CHECK(has(got(book, own, today), 2191608, 1) && part(std::vector<Need>(), own, now, least) == 0.0);
    }
    {
        Service own, back;                                  // the file
        own.counted.add(KillsKnife, 3);
        own.counted.add(TimeAll, 5000);
        got(book, own, today);
        own.counted.ends();
        own.with["usrif_scar"] = 17;
        own.recent = { 40, 84 };
        own.round = today;
        own.seconds = 1080;
        const std::string text = write(own);
        CHECK(read(text, back) && write(back) == text && back.counted.of[KillsKnife].best == 3 && back.counted.of[KillsKnife].last == 3 && back.has[1031406].size() == 1
              && back.has[1031406][0].day == 20261223 && back.with["usrif_scar"] == 17 && back.recent.size() == 2 && back.round.place == "dalian_plant" && back.seconds == 1080);
        CHECK(!read(text.substr(0, text.size() - 5), back) && !read("", back) && !read("OpenBF2 career 1\nend\n", back) && back.with["usrif_scar"] == 17);
        CHECK(read("OpenBF2 awards 1\r\ncount newer 5 5 5\ncount killsKnife -4 2 0\naward x y z\nhello\nweapon a\nend\n", back) && back.has.empty() && back.with.empty()
              && back.counted.of[KillsKnife].all == 0);
        CHECK(read(write(Service()), back) && write(back) == write(Service()));
    }
    {
        Book own = book;                                    // a mod
        std::vector<std::string> complaints;
        readBook("rem hello\nCareer.award 1031406 1 killsKnife round 1\ncareer.noAward 3240102\nCareer.award 2999999 1 kills all 50 flags round 3\n"
                 "Career.rank 3 100\nCareer.accessories 5 5 20\nCareer.award 12 1 kills all 5\nCareer.award 1031406 4 kills all 5\nCareer.award 1031406 1 laser all 5\n"
                 "Career.award 1031406 1\nCareer.accessories 20 10\nCareer.accessories\nCareer.accessories a\n", own, complaints);
        CHECK(own.awards.size() == book.awards.size() && complaints.size() == 7 && forAccessory(own, 1) == 5 && forAccessory(own, 2) == 20);
        Service service;
        service.counted.add(KillsKnife, 1);
        CHECK(has(got(own, service, today), 1031406, 1));
        service.counted.add(Kills, 50);
        service.counted.add(Flags, 3);
        CHECK(has(got(own, service, today), 2999999, 1) && own.awards.back().kind == Medal && own.awards.back().levels.size() == 1);
        readBook("Career.accessories 0\n", own, complaints);
        CHECK(forAccessory(own, 0) == 0 && forAccessory(own, 7) == 0);
    }
    {
        Shelf shelf;                                        // the weapons of the classes, for each mod its own
        CHECK(!shelf.any());
        ShelfGun gun;
        gun.id = "usrif_scar";
        gun.name = "SCAR-H\t";
        gun.icon = "game:a b.png";
        gun.facts.value[0] = 34.5;
        gun.facts.head = 90.0;
        gun.fits.push_back({ "acog", "ACOG", "game:c.png" });
        shelf.classes[2].name = "Assaut";
        shelf.classes[2].guns.push_back(gun);
        gun.level = 1;
        gun.id = "g3";
        gun.fits.clear();
        shelf.classes[2].guns.push_back(gun);
        std::string text = keep("", "AIX", shelf);
        const std::string first = text;
        Shelf other;
        other.classes[0].guns.push_back(gun);
        text = keep(text, "bf2", other);
        const Shelf back = find(text, "AIX");
        CHECK(back.any() && back.classes[2].guns.size() == 2 && back.classes[2].name == "Assaut" && back.classes[2].guns[0].name == "SCAR-H " && back.classes[2].guns[0].icon == "game:a b.png");
        CHECK(back.classes[2].guns[0].facts.value[0] == 34.5 && back.classes[2].guns[0].facts.head == 90.0 && back.classes[2].guns[0].facts.value[3] == -1.0
              && back.classes[2].guns[0].fits.size() == 1 && back.classes[2].guns[1].level == 1 && back.classes[2].guns[1].fits.empty());
        CHECK(find(text, "bf2").classes[0].guns.size() == 1 && !find(text, "bf2").classes[2].guns.size() && !find(text, "fh2").any() && !find("", "AIX").any());
        CHECK(keep(text, "AIX", shelf) == text && keep(keep(text, "bf2", shelf), "bf2", other) == text && find(keep(first, "AIX", other), "AIX").classes[2].guns.empty());
    }
    std::printf(s_failed ? "%d failed\n" : "player_awards: all well\n", s_failed);
    return s_failed ? 1 : 0;
}
