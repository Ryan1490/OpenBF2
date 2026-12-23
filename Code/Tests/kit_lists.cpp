// Game/Kits/KitLists: what a player may put into a kit, and what the server makes of a wish. No game files.
#include "../BF2/Game/Kits/KitLists.h"

#include <cstdio>
#include <string>
#include <vector>

using namespace dice::hfe::kits;

static int failures = 0;

static void check(bool right, const char* what)
{
    if (right)
        return;
    std::printf("FAILED: %s\n", what);
    ++failures;
}

static std::string told(const std::vector<Offer>& offers, int slot)
{
    std::string text;
    for (const Offer& offer : offers)
        if (offer.slot == slot)
            text += (text.empty() ? "" : " ") + offer.item + (offer.own ? "*" : "");
    return text;
}

static const Offer* find(const std::vector<Offer>& offers, const std::string& item)
{
    for (const Offer& offer : offers)
        if (offer.item == item)
            return &offer;
    return 0;
}

static std::vector<Kit> twoArmies()
{
    std::vector<Kit> all;
    all.push_back({ "us_assault", 2, 2, { { "scar", 3, 0 }, { "m9", 2, 0 }, { "frag", 4, 0 }, { "scar_gl", 3, 1 } } });
    all.push_back({ "us_medic", 2, 5, { { "m4", 3, 0 }, { "m9", 2, 0 }, { "medikit", 5, 0 }, { "defib", 6, 0 } } });
    all.push_back({ "ch_assault", 1, 2, { { "ak", 3, 0 }, { "qsz", 2, 0 }, { "frag", 4, 0 } } });
    all.push_back({ "ch_medic", 1, 5, { { "qbz", 3, 0 }, { "qsz", 2, 0 }, { "medikit", 5, 0 } } });
    return all;
}

static bool known(const std::string& item) { return item != "gone"; }

int main()
{
    const std::vector<Kit> all = twoArmies();
    const Kit& medic = all[1];
    const auto nobody = [](const std::string&) { return 0; };
    const auto everything = [](const Offer&) { return true; };
    const auto nothing = [](const Offer& offer) { return offer.level == 0 && offer.unlock == 0; };

    // ---- what is offered without a file
    std::vector<Offer> offers = offersOf(all, medic, AsTheMod, 0, known);
    check(told(offers, 3) == "m4*" && told(offers, 5) == "medikit*" && offers.size() == 4, "as the mod: a kit has what the mod gives it");
    offers = offersOf(all, all[0], AsTheMod, 0, known);
    check(told(offers, 3) == "scar* scar_gl" && offers.size() == 4, "and its unlocks are offered in their place");

    // ---- the mod's own way of choosing: one level for the whole kit
    {
        const Kit twoLevels = { "us_support", 2, 3, { { "saw", 3, 0 }, { "m9", 2, 0 }, { "pkm", 3, 1 }, { "mg36", 3, 2 }, { "tazer", 2, 2 } } };
        const std::vector<Offer> his = offersOf({ twoLevels }, twoLevels, AsTheMod, 0, known);
        check(standing(his, 3, 0) == "saw" && standing(his, 3, 1) == "pkm" && standing(his, 3, 2) == "mg36", "the highest unlock up to the level stands in its place");
        check(standing(his, 2, 1) == "m9" && standing(his, 2, 2) == "tazer" && standing(his, 7, 2).empty(), "and what is anyway there, where nothing is unlocked");
        check(levelFor(his, 3, "PKM", 0) == 1 && levelFor(his, 3, "mg36", 0) == 2 && levelFor(his, 2, "tazer", 1) == 2, "a click on an unlock asks for its level");
        check(levelFor(his, 3, "saw", 2) == 0 && levelFor(his, 2, "m9", 2) == 1, "one on the mod's own thing for the level just below the unlocks of that place");
        check(levelFor(his, 2, "m9", 0) == 0 && levelFor(his, 3, "mg36", 2) == 2, "and what stands there already changes nothing");
    }

    offers = offersOf(all, medic, SameArmy, 0, known);
    check(told(offers, 3) == "m4* scar scar_gl" && told(offers, 2) == "m9*" && told(offers, 4) == "frag", "the same army: every class, each thing once, its own first");
    check(find(offers, "scar_gl")->level == 1 && find(offers, "scar_gl")->place == 2 && find(offers, "m4")->level == 0, "an unlock of the mod stays one, with the class that has it");
    offers = offersOf(all, medic, SameClass, 0, known);
    check(told(offers, 3) == "m4* qbz" && told(offers, 2) == "m9* qsz" && told(offers, 4).empty(), "the same class: of both armies");
    offers = offersOf(all, medic, Everything, 0, known);
    check(told(offers, 3) == "m4* scar scar_gl ak qbz", "everything of the level, one's own army first");

    // ---- what the server makes of a wish
    offers = offersOf(all, medic, SameArmy, 0, known);
    std::vector<Choice> taken = accepted(medic, offers, 0.0, { { 3, "SCAR" }, { 5, "medikit" }, { 9, "scar" } }, nobody, everything);
    check(textOf(taken) == "3:scar", "taken: what is offered at its place, written as the mod does; its own things need no exchange");
    check(accepted(medic, offers, 0.0, { { 3, "ak" }, { 0, "scar" }, { 10, "scar" }, { 3, "gone" } }, nobody, everything).empty(),
          "not taken: the other army, no such place, no such thing");
    check(textOf(accepted(medic, offers, 0.0, { { 3, "scar" }, { 3, "scar_gl" } }, nobody, everything)) == "3:scar", "one thing for a place: the first");
    check(textOf(accepted(medic, offers, 0.0, { { 3, "scar_gl" }, { 4, "frag" } }, nobody, nothing)) == "4:frag", "without the unlock the rest is still taken");
    check(accepted(medic, offersOf(all, medic, AsTheMod, 0, known), 0.0, { { 3, "scar" } }, nobody, everything).empty(), "as the mod: nothing is exchanged");

    // ---- the file of a mod
    File file;
    std::vector<std::string> complaints;
    check(readFile("rem the medic\n\nkitBuilder.slot 3 primary\nkitBuilder.allow 3 m4\nKITBUILDER.ALLOW 3 crossbow\r\nkitBuilder.allow 5 medikit\n"
                   "kitBuilder.allow 5 gone\nkitBuilder.unlock crossbow 40\nkitBuilder.limitPerTeam crossbow 2\nkitBuilder.weight m4 3.5\n"
                   "kitBuilder.weight crossbow 9\nkitBuilder.weight medikit 4\nkitBuilder.maxWeight 16\n", file, complaints)
          && complaints.empty() && file.maxWeight == 16.0 && file.kinds[3] == "primary", "a file of the mod is read");
    offers = offersOf(all, medic, SameArmy, &file, known);
    check(told(offers, 3) == "m4* crossbow" && told(offers, 5) == "medikit*" && told(offers, 2) == "m9*" && told(offers, 6) == "defib*" && told(offers, 4).empty(),
          "with a file its list counts and not the rule; a place that it does not name keeps what the mod gives");
    const Offer* bow = find(offers, "crossbow");
    check(bow && bow->unlock == 40 && bow->perTeam == 2 && bow->weight == 9.0 && find(offers, "m4")->weight == 3.5, "unlock, limit and weight");
    check(textOf(accepted(medic, offers, file.maxWeight, { { 3, "crossbow" } }, nobody, everything)) == "3:crossbow", "light enough");
    check(accepted(medic, offers, 12.0, { { 3, "crossbow" } }, nobody, everything).empty(), "too heavy: 9 and 4 are more than 12");
    check(accepted(medic, offers, 5.0, { { 3, "m4" } }, nobody, everything).empty(), "the kit of the mod is never too heavy, and is no exchange");
    check(accepted(medic, offers, file.maxWeight, { { 3, "crossbow" } }, [](const std::string& item) { return item == "crossbow" ? 2 : 0; }, everything).empty(),
          "two of the side have one already");
    check(accepted(medic, offers, file.maxWeight, { { 3, "crossbow" } }, nobody, nothing).empty(), "not unlocked yet");

    // Another place than its own: the file has the last word on where a thing goes.
    File moved;
    check(readFile("kitBuilder.allow 7 scar\n", moved, complaints) && told(offersOf(all, medic, AsTheMod, &moved, known), 7) == "scar", "a thing goes where the file puts it");

    // ---- what is wrong in a file is told, and the rest counts
    File wrong;
    complaints.clear();
    check(readFile("kitBuilder.allow 0 m4\nkitBuilder.allow 3\nkitBuilder.allow 3 m4\nkitBuilder.colour 3 red\nkitBuilder.maxWeight -4\nkitBuilder.limitPerTeam m4 x\n"
                   "beginRem\nkitBuilder.nonsense\nendRem\n", wrong, complaints)
          && complaints.size() == 5 && complaints[0].find("line 1") != std::string::npos && wrong.offers.size() == 1 && wrong.maxWeight == 0.0,
          "five lines are wrong, each is told");
    File empty;
    complaints.clear();
    check(!readFile("rem nothing here\n", empty, complaints) && complaints.empty(), "an empty file is like none");

    // ---- kept in the profile, and on the wire
    // Bots: guns alone, at the places where they have one.
    {
        const auto gun = [](const std::string& item) { return item == "m4" || item == "scar" || item == "ak" || item == "m9" || item == "qsz"; };
        const std::vector<Offer> all3 = offersOf(all, medic, Everything, 0, known);
        const auto throwing = [](int side) { return [side](int sides) { return side < sides ? side : sides - 1; }; };
        check(drawn(all3, gun, throwing(0)).empty() && drawn(all3, gun, throwing(1)).empty(), "a bot keeps his own guns on two sides of the dice");
        check(textOf(drawn(all3, gun, throwing(2))) == "2:qsz 3:scar", "or has another of the same place, whatever else is offered there");
        check(textOf(drawn(all3, gun, throwing(9))) == "2:qsz 3:ak", "the last one is the last that suits him, not a launcher");
        check(drawn(offersOf(all, medic, AsTheMod, 0, known), gun, throwing(9)).empty(), "as the mod: nothing to choose");
        const auto never = [](const std::string&) { return false; };
        check(drawn(all3, never, throwing(9)).empty(), "what does not suit him stays where it is");
        const auto others = [](const std::string& item) { return item == "scar" || item == "ak"; };
        check(drawn(all3, others, throwing(9)).empty(), "a place whose own thing is no gun of his is left alone");
    }

    check(textOf(choicesOf("3:scar 5:medikit")) == "3:scar 5:medikit" && choicesOf("").empty(), "written and read again");
    check(textOf(choicesOf("3:scar nonsense 12:x 4: 0:y 5:medikit 3:m4")) == "3:scar 5:medikit", "what cannot be read is left out");

    // ---- with accessories
    {
        const Fitted some = [](const std::string& item, const std::vector<std::string>& with) {
            return item == "m4" || item == "scar" ? std::vector<std::string>(1, with[0]) : std::vector<std::string>(); };
        const std::vector<Offer> army = offersOf(all, medic, SameArmy, 0, known);
        check(textOf(accepted(medic, army, 0.0, choicesOf("3:scar+acog+acog"), nobody, everything, some)) == "3:scar+acog", "on what he takes instead");
        check(textOf(accepted(medic, army, 0.0, choicesOf("3:m4+acog"), nobody, nothing, some)) == "3:m4+acog", "on his own, which needs no unlock");
        check(accepted(medic, army, 0.0, choicesOf("3:m4+acog"), nobody, everything).empty(), "or not at all");
        check(textOf(accepted(medic, army, 0.0, choicesOf("3:scar+acog"), nobody, everything)) == "3:scar" , "then the weapon as it is");
        check(accepted(medic, army, 0.0, choicesOf("2:m9+acog"), nobody, everything, some).empty(), "what takes none stays as it is");
        check(textOf(choicesOf("3:scar+acog+silencer 5:medikit+ 4:+x")) == "3:scar+acog+silencer 5:medikit", "written and read again");
    }

    // ---- how often one may ask
    {
        Pace pace;
        int taken = 0;
        for (int i = 0; i < 14; ++i)
            taken += pace.take(100.0) ? 1 : 0;
        check(taken == 14, "whoever comes in tells what he wants for each class of both sides, in one go");
        for (int i = 0; i < 1000; ++i)
            taken += pace.take(100.0) ? 1 : 0;
        check(taken < 40, "but not a thousand times");
        check(!pace.take(100.05) && pace.take(101.0), "a moment later he may again");
        int later = 0;
        for (int i = 0; i < 1000; ++i)
            later += pace.take(200.0 + 0.01 * i) ? 1 : 0;
        check(later > 50 && later < 100, "a flood of ten seconds: a few each second");
        pace.take(0.0);
        check(pace.take(1.0), "a clock that was set back shuts nobody out");
    }

    // ---- what a client sends, and what anybody could send
    {
        Asked asked;
        asked.team = 2;
        asked.place = 6;
        asked.things = { { 3, 0x12345678u, { 4, 0 } }, { 9, 7u, {} } };
        const std::vector<unsigned char> bytes = writeAsked(asked);
        Asked read;
        check(readAsked(&bytes[0], static_cast<unsigned int>(bytes.size()), read) && read.team == 2 && read.place == 6 && read.things == asked.things,
              "a wish arrives as it was sent");
        for (unsigned int size = 0; size < bytes.size(); ++size)
        {
            const std::vector<unsigned char> part(bytes.begin(), bytes.begin() + size);
            if (readAsked(part.empty() ? 0 : &part[0], size, read))
                check(false, "a part of one is none");
        }
        asked.things.assign(40, { 3, 1u, std::vector<unsigned char>(20, 1) });
        const std::vector<unsigned char> many = writeAsked(asked);
        check(readAsked(&many[0], static_cast<unsigned int>(many.size()), read) && read.things.size() == 9 && read.things[0].with.size() == 8, "never more things than places, nor more on one than it can have");
        unsigned int seed = 1;
        const auto next = [&seed]() { seed = seed * 1103515245u + 12345u; return (seed >> 16) & 0xFFu; };
        int understood = 0;
        for (int round = 0; round < 200000; ++round)
        {
            const unsigned int size = next() % 64;
            std::vector<unsigned char> any(size);               // of just that size: a sanitizer sees each byte beyond
            for (unsigned char& one : any)
                one = static_cast<unsigned char>(next());
            if (size > 3 && round % 2)
            {
                any[0] = kVersion;                              // half of them look right at the beginning
                any[3] = static_cast<unsigned char>(next() % 12);
            }
            if (!readAsked(any.empty() ? 0 : &any[0], size, read))
                continue;
            ++understood;
            std::size_t whole = 4;
            for (const AskedThing& thing : read.things)
                whole += 6 + thing.with.size();
            if (read.things.size() > 9 || whole > size)
                check(false, "nothing is read that was not sent");
        }
        check(understood > 1000, "and some of any bytes can be read");
    }

    std::printf("kit lists: %s\n", failures ? "FAILED" : "all checks passed");
    return failures ? 1 : 0;
}
