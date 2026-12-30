// [CHOSEN, not recovered] docs/mod-functions.md: what a mod has written about the functions of OpenBF2, without the engine.
#include "../BF2/Game/Functions/FunctionBook.h"

#include <cstdio>
#include <set>
#include <string>

using namespace dice::hfe::functions;

static int failures = 0;
#define CHECK(x) do { if (!(x)) { std::printf("line %d: %s\n", __LINE__, #x); ++failures; } } while (0)

static bool says(Book& book, Voice voice, const char* name, const char* word, std::string* why = 0)
{
    std::string complaint;
    const bool taken = book.say(voice, name, word, "openbf2.con:3", complaint);
    if (why)
        *why = complaint;
    return taken && (why || complaint.empty());
}

int main()
{
    {   // Nothing written: nothing is there, whatever it is.
        const Book book;
        for (int i = 0; i < kFunctions; ++i)
            CHECK(!book.has(static_cast<Id>(i)) && !book.on(static_cast<Id>(i)) && book.value(static_cast<Id>(i)) == 0.0 && book.start(static_cast<Id>(i)) == 0.0);
        CHECK(book.text().empty() && book.ignored().empty());
    }
    {   // Every function has one name, limits that make sense, and a word about it. 0 is always allowed: it is how one is off.
        std::set<std::string> names;
        for (const Function& one : all())
        {
            CHECK(names.insert(one.name).second && one.least <= 0.0 && one.most >= 1.0 && std::string(one.about).size() > 10);
            CHECK(std::string(one.name).find('.') != std::string::npos && all()[named(one.name)].name == std::string(one.name));
        }
        CHECK(all().size() == static_cast<std::size_t>(kFunctions) && names.size() == all().size());
        CHECK(named("pages.menu") == PagesMenu && named("PAGES.Menu") == PagesMenu && named("pages.menus") == -1 && named("") == -1);
    }
    {   // A line of the mod: it is there, and its value is where it stands at first. 0 is there as well, and off.
        Book book;
        const unsigned before = book.version();
        CHECK(says(book, OfMod, "combat.killerView", "5") && book.has(CombatKillerView) && book.on(CombatKillerView) && book.value(CombatKillerView) == 5.0);
        CHECK(book.version() != before && !book.has(CombatDamageNumbers));
        CHECK(says(book, OfMod, "combat.damageNumbers", "0") && book.has(CombatDamageNumbers) && !book.on(CombatDamageNumbers));
        CHECK(book.where(CombatKillerView) == "openbf2.con:3");
        CHECK(book.text() == "openbf2.combat.damageNumbers 0 // openbf2.con:3\nopenbf2.combat.killerView 5 // openbf2.con:3\n");
        const unsigned same = book.version();
        CHECK(says(book, OfMod, "combat.killerView", "5") && book.version() == same);         // said again with every level
    }
    {   // The radars go by a word, as the systems of the bots do, and by 0 and 1 as everything else.
        Book book;
        std::string why;
        CHECK(!book.has(RadarSystem) && named("radar.system") == RadarSystem);
        CHECK(says(book, OfMod, "radar.system", "Advanced") && book.on(RadarSystem) && says(book, OfLevel, "Radar.System", "legacy") && book.has(RadarSystem) && !book.on(RadarSystem));
        CHECK(book.text() == "openbf2.radar.system Legacy // openbf2.con:3\n");
        book.forget(OfLevel);
        CHECK(book.on(RadarSystem) && book.text() == "openbf2.radar.system Advanced // openbf2.con:3\n");
        CHECK(says(book, OfHost, "radar.system", "0") && !book.on(RadarSystem));
        CHECK(!says(book, OfMod, "radar.system", "old", &why) && why == "\"old\" should be Legacy or Advanced");
        CHECK(!says(book, OfMod, "combat.killerView", "Legacy", &why) && why.find("a number") != std::string::npos);          // nothing else has words
    }
    {   // The lines of a radar in a .tweak say it by themselves. A line of the mod or of a level goes before them, and the host can turn them off.
        Book book;
        book.declare(RadarSystem, 1.0, "tank.tweak:9");
        CHECK(book.has(RadarSystem) && book.on(RadarSystem) && book.where(RadarSystem) == "tank.tweak:9");
        CHECK(says(book, OfHost, "radar.system", "Legacy") && !book.on(RadarSystem));
        book.forget(OfHost);
        CHECK(book.on(RadarSystem) && says(book, OfMod, "radar.system", "Legacy") && !book.on(RadarSystem));
        book.declare(RadarSystem, 1.0, "jeep.tweak:9");
        CHECK(!book.on(RadarSystem));
    }
    {   // A level says it for itself, over the mod or where the mod says nothing, and only as long as it lasts.
        Book book;
        CHECK(says(book, OfMod, "command.range", "100") && says(book, OfLevel, "command.range", "250") && says(book, OfLevel, "command.plans", "1"));
        CHECK(book.value(CommandRange) == 250.0 && book.on(CommandPlans));
        book.forget(OfLevel);
        CHECK(book.value(CommandRange) == 100.0 && !book.has(CommandPlans));
    }
    {   // The host turns it on, off or to something else, where it is there. He adds nothing.
        Book book;
        CHECK(says(book, OfHost, "combat.killerView", "10") && says(book, OfHost, "command.plans", "1"));
        CHECK(!book.has(CombatKillerView) && !book.on(CombatKillerView) && !book.on(CommandPlans) && book.ignored().size() == 2);
        CHECK(says(book, OfMod, "combat.killerView", "0") && book.value(CombatKillerView) == 10.0 && book.start(CombatKillerView) == 0.0 && book.ignored().size() == 1);
        CHECK(book.ignored()[0] == "openbf2.command.plans 1");
        book.forget(OfHost);
        CHECK(book.has(CombatKillerView) && !book.on(CombatKillerView) && book.ignored().empty());
        CHECK(says(book, OfLevel, "command.plans", "0") && says(book, OfHost, "command.plans", "1") && book.on(CommandPlans));
        book.forget(OfLevel);                       // on the next level the same host has it no more
        CHECK(!book.on(CommandPlans));
    }
    {   // A line that has no effect as long as another one is missing is told, with that one; nothing that a mod writes is silently in vain.
        Book book;
        CHECK(book.unseen().empty() && says(book, OfMod, "pages.squad", "1") && book.unseen().size() == 1);
        CHECK(book.unseen()[0].first == "openbf2.con:3" && book.unseen()[0].second == "openbf2.pages.squad does nothing without openbf2.pages.spawn");
        CHECK(says(book, OfMod, "pages.spawn", "0") && book.unseen().empty());               // whoever makes a match can turn it on
        CHECK(says(book, OfMod, "squads.records", "1") && book.unseen().empty() && says(book, OfMod, "command.plans", "1") && book.unseen().size() == 1);
        CHECK(book.unseen()[0].second.find("openbf2.pages.command") != std::string::npos);
        CHECK(says(book, OfLevel, "pages.command", "1") && book.unseen().empty());
        book.forget(OfLevel);
        CHECK(book.unseen().size() == 1);
    }
    {
        Book book;
        CHECK(says(book, OfMod, "squads.records", "1") && book.unseen().size() == 1 && book.unseen()[0].second.find("openbf2.pages.squad or openbf2.pages.command") != std::string::npos);
        Book career;
        CHECK(says(career, OfMod, "kits.unlocks", "2") && career.unseen().size() == 1 && says(career, OfMod, "kits.unlocks", "1") && career.unseen().empty());
        Book whole;                                 // all that ModKit/openbf2.con has
        for (const Function& one : all())
            CHECK(says(whole, OfMod, one.name, "1"));
        CHECK(whole.unseen().empty());
        for (int i = 0; i < kFunctions; ++i)        // nobody waits for himself, nor two for each other
            for (const int other : needs(i))
            {
                CHECK(other != i && other >= 0 && other < kFunctions);
                for (const int again : needs(other))
                    CHECK(again != i);
            }
    }
    {   // What is wrong with a line is told, and changes nothing else.
        Book book;
        std::string why;
        CHECK(!says(book, OfMod, "combat.killerVew", "5", &why) && why.find("combat.killerView") != std::string::npos);
        CHECK(!says(book, OfMod, "something.else.altogether", "5", &why) && why.find("did you mean") == std::string::npos && !why.empty());
        for (const char* word : { "", "on", "5s", "nan", "inf", "1e999" })
            CHECK(!says(book, OfMod, "combat.killerView", word, &why) && !why.empty() && !book.has(CombatKillerView));
        CHECK(says(book, OfMod, "combat.killerView", "500", &why) && !why.empty() && book.value(CombatKillerView) == 60.0);
        CHECK(says(book, OfMod, "combat.killerView", "-1", &why) && why.empty() && book.value(CombatKillerView) == -1.0 && book.on(CombatKillerView));
        CHECK(says(book, OfMod, "kits.mixing", "1.6", &why) && !why.empty() && book.value(KitsMixing) == 2.0);
        CHECK(says(book, OfMod, "command.range", "120.5", &why) && why.empty() && book.value(CommandRange) == 120.5);
    }
    {   // A file of the mod can say it all by itself; a line has the last word, whichever comes first.
        Book book;
        book.declare(KitsAccessories, 1.0, "Menu/Accessories/some.con");
        CHECK(book.on(KitsAccessories) && book.where(KitsAccessories) == "Menu/Accessories/some.con");
        CHECK(says(book, OfMod, "kits.accessories", "0") && book.has(KitsAccessories) && !book.on(KitsAccessories));
        book.declare(KitsAccessories, 1.0, "Menu/Accessories/some.con");
        CHECK(!book.on(KitsAccessories));
        book.forget(OfMod);
        CHECK(!book.has(KitsAccessories));
    }
    CHECK(nearest("pages.spwan") == "pages.spawn" && nearest("Combat.KillerView") == "combat.killerView" && nearest("zzz").empty());
    if (failures)
        std::printf("%d failed\n", failures);
    else
        std::puts("Function book OK: off without a line, mod, level and host, limits, and what is wrong");
    return failures ? 1 : 0;
}
