// [CHOSEN, not recovered] A match on one's own computer as the page of Menu/Modern sets it up, and as one word of the
// file of settings: the last one, and those that were saved under a name. docs/match-rules.md

#ifndef MENU_MODERN_SETUP_H
#define MENU_MODERN_SETUP_H

#include "../../Game/Command/DropList.h"
#include "../../Game/MatchRules.h"

#include <cctype>
#include <cstdlib>
#include <cstdio>
#include <cstring>
#include <string>
#include <utility>
#include <vector>

namespace modernmenu {

const char kCoop[] = "gpm_coop";

// The layouts that a level has for one player and his bots. The game itself takes sp1 for up to 16 places, sp2 for up to 32 and sp3 for more.
inline bool ofSolo(const std::string& mode) { return mode == "sp1" || mode == "sp2" || mode == "sp3"; }

struct GameSetup
{
    std::string map, mode;                  // `map` is the name of a saved one, which is for any map
    int         size = 16;
    bool        bots = true;                // as chooseMode has it
    // A match of Multiplayer: the other computers of the network see it and can join. Else one of Solo, that nobody sees (matchrules::closed).
    bool        open = false;
    int         botCount = -1;              // -1: what the map says
    int         minutes = 0;                // 0: no limit
    int         tickets = 100;              // percent
    dice::hfe::matchrules::Rules rules;
    std::string drops;                      // the vehicles of the commanders on that map, write() of Command/DropList.h; empty: as the map has them
    std::string without;                    // what the commanders do not have in this match, "jammercontrolobject,uavcontrolobject": docs/command-assets.md
};

// Something that the commanders of the mod have, on the page of a match: docs/command-assets.md. `name` and `about` are keys of the texts, or texts.
struct AssetOffer { std::string id, name, about, post; };       // post: the installation it takes, "satellite", "uav" or "guns"; "vehicle": what the level lets fall

// Co-operative and everything of Solo is with bots, the others are for people: one choice, not two that can disagree.
inline void chooseMode(GameSetup& setup, const std::string& mode)
{
    setup.mode = mode;
    setup.bots = mode == kCoop || ofSolo(mode);
}

inline bool operator==(const GameSetup& a, const GameSetup& b)
{
    return a.map == b.map && a.mode == b.mode && a.size == b.size && a.bots == b.bots && a.open == b.open && a.botCount == b.botCount
        && a.minutes == b.minutes && a.tickets == b.tickets && a.rules == b.rules && a.drops == b.drops && a.without == b.without;
}

// map:mode:size:bots:count:skill:minutes:tickets:friendly fire:rules:open, and :vehicles:without where there are some. Skill and friendly fire are of before the rules.
inline std::string textOf(const GameSetup& setup)
{
    std::string name = setup.map;
    for (char& letter : name)
        if (letter == ' ')
            letter = '+';
    return name + ":" + setup.mode + ":" + std::to_string(setup.size) + (setup.bots ? ":1:" : ":0:") + std::to_string(setup.botCount) + ":0:"
         + std::to_string(setup.minutes) + ":" + std::to_string(setup.tickets) + ":0:" + dice::hfe::matchrules::textOf(setup.rules) + (setup.open ? ":1" : ":0")
         + (setup.drops.empty() && setup.without.empty() ? std::string() : ":" + setup.drops) + (setup.without.empty() ? std::string() : ":" + setup.without);
}

inline bool setupOf(const std::string& text, GameSetup& setup)
{
    std::vector<std::string> parts(1);
    for (const char letter : text)
        if (letter == ':')
            parts.push_back(std::string());
        else
            parts.back() += letter;
    if (parts.size() < 9 || parts[0].empty())
        return false;
    const auto number = [&parts](int place, int low, int high) {
        const int value = std::atoi(parts[place].c_str());
        return value < low ? low : value > high ? high : value;
    };
    for (char& letter : parts[0])
        if (letter == '+')
            letter = ' ';
    setup.map = parts[0];
    setup.mode = parts[1];
    setup.size = number(2, 1, 255);
    setup.bots = parts[3] == "1" || setup.mode == kCoop || ofSolo(setup.mode);
    if (setup.bots && setup.mode != "*" && !ofSolo(setup.mode))
        setup.mode = kCoop;                 // conquest with bots, of before that was one choice
    setup.open = !ofSolo(setup.mode) && (!setup.bots || (parts.size() > 10 && parts[10] == "1"));
    setup.botCount = number(4, -1, 255);
    setup.minutes = number(6, 0, 1440);
    setup.tickets = number(7, 1, 1000);
    using namespace dice::hfe::matchrules;
    setup.rules = rulesOf(parts.size() > 9 ? parts[9] : std::string());
    setup.drops = parts.size() > 11 ? dice::hfe::command::drops::write(dice::hfe::command::drops::matchOf(parts[11])) : std::string();
    setup.without = parts.size() > 12 && parts[12].find_first_not_of("abcdefghijklmnopqrstuvwxyz0123456789_,") == std::string::npos ? parts[12] : std::string();
    if (parts.size() == 9 && parts[8] == "1")
        for (const Rule rule : { HurtSoldiers, HurtVehicles, BlastSoldiers, BlastVehicles })
            setup.rules.choose(rule, 1);
    return true;
}

// What the file can keep of a name: letters of any language, digits, and single spaces; at most 32 bytes.
inline std::string plainName(const std::string& typed)
{
    std::string name;
    for (const char letter : typed)
    {
        const unsigned char one = static_cast<unsigned char>(letter);
        if (one >= 0x80 || std::isalnum(one) || (one && std::strchr("._-@", letter)))
            name += letter;
        else if (std::isspace(one) && !name.empty() && name.back() != ' ')
            name += ' ';
    }
    if (name.size() > 32)
    {
        std::size_t end = 32;
        while (end && (static_cast<unsigned char>(name[end]) & 0xC0) == 0x80)
            --end;                          // not in the middle of a letter
        name.erase(end);
    }
    while (!name.empty() && name.back() == ' ')
        name.pop_back();
    return name;
}

const std::size_t kLongestList = 64;

// What a player has done on a level, on this computer.
struct Tally
{
    std::string map;                        // its folder
    int         played = 0, won = 0, best = 0;      // rounds, and the highest score in one
};

// What a player has set up: the file OpenBF2Matches.txt of his profile, a line for each.
struct Matches
{
    GameSetup              last;            // no map: nothing yet
    GameSetup              before;          // the last one of the other side: Solo or Multiplayer
    std::vector<GameSetup> maps;            // the bots of a layout; the newest at the end; the map "*" is for every other one
    std::vector<GameSetup> saved;           // whole matches under a name
    std::string            config;          // the one of them that he works with; empty: as the mod has it
    std::vector<Tally>     tallies;
    std::vector<GameSetup> list;            // matches that are played one after the other, each with all of its own rules
    std::vector<GameSetup> aside;           // the list of the other side: turnTo
    int                    edited = -1;     // the one of them whose rules the page shows; not in the file
    bool                   shuffled = false;        // in another order each time
    bool                   listWasLast = false;     // what was started last: the list, not `last` alone
};

inline std::string textOf(const Matches& matches)
{
    std::string text = "// OpenBF2: matches on this computer. The game writes this file.\n";
    if (!matches.last.map.empty())
        text += "last " + textOf(matches.last) + "\n";
    if (!matches.before.map.empty())
        text += "before " + textOf(matches.before) + "\n";
    for (const GameSetup& one : matches.maps)
        text += "map " + textOf(one) + "\n";
    for (const GameSetup& one : matches.saved)
        text += "saved " + textOf(one) + "\n";
    for (const std::vector<GameSetup>* const list : { &matches.list, &matches.aside })
        for (const GameSetup& one : *list)
            text += "list " + textOf(one) + "\n";
    for (const Tally& one : matches.tallies)
        text += "tally " + std::to_string(one.played) + " " + std::to_string(one.won) + " " + std::to_string(one.best) + " " + one.map + "\n";
    if (!matches.config.empty())
        text += "config " + matches.config + "\n";
    if (matches.shuffled)
        text += "shuffled 1\n";
    if (matches.listWasLast)
        text += "listWasLast 1\n";
    return text;
}

// The Profile.con of a player with another name in it; empty: it is no such file, or that name cannot stand in it.
inline std::string renamed(const std::string& profile, const std::string& name)
{
    if (name.empty() || name.find_first_of("\"\r\n") != std::string::npos)
        return std::string();
    std::string text;
    int found = 0;
    for (std::string::size_type at = 0; at < profile.size();)
    {
        const std::string::size_type end = (std::min)(profile.find('\n', at), profile.size() - 1) + 1;
        std::string line = profile.substr(at, end - at);
        at = end;
        for (const char* const what : { "LocalProfile.setName ", "LocalProfile.setNick " })
            if (line.compare(0, std::string(what).size(), what) == 0)
            {
                line = std::string(what) + '"' + name + '"' + (line.find('\r') != std::string::npos ? "\r\n" : line.find('\n') != std::string::npos ? "\n" : "");
                ++found;
            }
        text += line;
    }
    return found ? text : std::string();
}

inline Matches matchesOf(const std::string& text)
{
    Matches matches;
    std::size_t from = 0;
    while (from < text.size())
    {
        std::size_t end = text.find('\n', from);
        if (end == std::string::npos)
            end = text.size();
        std::string line = text.substr(from, end - from);
        from = end + 1;
        if (!line.empty() && line.back() == '\r')
            line.pop_back();
        const std::size_t space = line.find(' ');
        GameSetup one;
        if (space == std::string::npos)
            continue;
        const std::string what = line.substr(0, space);
        if (what == "config")
            matches.config = line.substr(space + 1);
        else if (what == "shuffled")
            matches.shuffled = line.substr(space + 1) == "1";
        else if (what == "listWasLast")
            matches.listWasLast = line.substr(space + 1) == "1";
        else if (what == "tally")
        {
            Tally tally;
            int name = 0;
            if (std::sscanf(line.c_str(), "tally %9d %9d %9d %n", &tally.played, &tally.won, &tally.best, &name) == 3 && name > 0
                && tally.played > 0 && tally.won >= 0 && tally.won <= tally.played && line.size() > static_cast<std::size_t>(name))
            {
                tally.map = line.substr(name);
                matches.tallies.push_back(tally);
            }
            continue;
        }
        if (!setupOf(line.substr(space + 1), one))
            continue;
        if (what == "last")
            matches.last = one;
        else if (what == "before")
            matches.before = one;
        else if (what == "map")
            matches.maps.push_back(one);
        else if (what == "saved")
            matches.saved.push_back(one);
        else if (what == "list" && matches.list.size() < 2 * kLongestList)
            matches.list.push_back(one);
    }
    return matches;
}

// Solo and Multiplayer have a list each: that of one of them. `open`: Multiplayer. No entry shows its rules then.
inline void turnTo(Matches& matches, bool open)
{
    std::vector<GameSetup> all;
    all.swap(matches.list);
    all.insert(all.end(), matches.aside.begin(), matches.aside.end());
    matches.aside.clear();
    for (const GameSetup& one : all)
        (one.open == open ? matches.list : matches.aside).push_back(one);
    matches.edited = -1;
}

// `setup` has been started.
inline void played(Matches& matches, const GameSetup& setup)
{
    if (!matches.last.map.empty() && matches.last.open != setup.open)
        matches.before = matches.last;
    matches.last = setup;
}

// What was started last on one side; no map: nothing yet.
inline GameSetup lastOf(const Matches& matches, bool open)
{
    if (!matches.last.map.empty() && matches.last.open == open)
        return matches.last;
    if (!matches.before.map.empty() && matches.before.open == open)
        return matches.before;
    GameSetup none;
    none.open = open;
    return none;
}

inline bool ownBots(const GameSetup& setup)
{
    for (int i = 0; i < dice::hfe::matchrules::RuleCount; ++i)
        if (dice::hfe::matchrules::ofBots(static_cast<dice::hfe::matchrules::Rule>(i)) && setup.rules.chosen[i])
            return true;
    return setup.botCount >= 0;
}

// The bots of `from` in `setup`; the rest of it stays.
inline void takeBots(GameSetup& setup, const GameSetup& from)
{
    for (int i = 0; i < dice::hfe::matchrules::RuleCount; ++i)
        if (dice::hfe::matchrules::ofBots(static_cast<dice::hfe::matchrules::Rule>(i)))
        {
            setup.rules.value[i] = from.rules.value[i];
            setup.rules.chosen[i] = from.rules.chosen[i];
        }
    setup.botCount = from.botCount;
}

// One without an end would never reach the next map of a list.
inline void twoRounds(GameSetup& setup)
{
    if (setup.rules[dice::hfe::matchrules::Rounds] == 0)
        setup.rules.choose(dice::hfe::matchrules::Rounds, 2);
}

// The bots that were chosen for this layout, else for another one of the map, else for every map, else the mod's.
inline void recallBots(const Matches& matches, GameSetup& setup)
{
    const GameSetup* same = 0, * map = 0, * any = 0;
    for (const GameSetup& one : matches.maps)
        if (one.map == "*")
            any = &one;
        else if (one.map == setup.map)
        {
            map = &one;
            if (one.mode == setup.mode && one.size == setup.size)
                same = &one;
        }
    takeBots(setup, same ? *same : map ? *map : any ? *any : GameSetup());
    setup.drops = same ? same->drops : map ? map->drops : std::string();        // the vehicles are those of one map
    if (!same && map)
        setup.botCount = -1;                // a number is for one size
}

// `map`: that of the setup, or "*". The mod's own values are kept too where something else would be recalled.
inline void keepBots(Matches& matches, const GameSetup& setup, const std::string& map)
{
    GameSetup kept;
    kept.map = map;
    kept.mode = map == "*" ? "*" : setup.mode;
    kept.size = map == "*" ? 1 : setup.size;
    takeBots(kept, setup);
    kept.drops = map == "*" ? std::string() : setup.drops;
    for (std::size_t i = matches.maps.size(); i-- > 0;)
        if (matches.maps[i].map == kept.map && matches.maps[i].mode == kept.mode && matches.maps[i].size == kept.size)
            matches.maps.erase(matches.maps.begin() + i);
    GameSetup without = kept;
    recallBots(matches, without);
    if (!(without == kept))
        matches.maps.push_back(kept);
}

inline const Tally* tallyOf(const Matches& matches, const std::string& map)
{
    for (const Tally& one : matches.tallies)
        if (one.map == map)
            return &one;
    return 0;
}

// A round is over.
inline void addToTally(Matches& matches, const std::string& map, bool won, int score)
{
    if (map.empty())
        return;
    Tally* tally = const_cast<Tally*>(tallyOf(matches, map));
    if (!tally)
    {
        matches.tallies.push_back(Tally());
        tally = &matches.tallies.back();
        tally->map = map;
        tally->best = score;
    }
    ++tally->played;
    tally->won += won;
    tally->best = score > tally->best ? score : tally->best;
}

// A match saved under a name replaces the one that has it.
inline void keepMatch(Matches& matches, GameSetup setup, const std::string& name)
{
    setup.map = name;
    for (GameSetup& one : matches.saved)
        if (one.map == name)
        {
            one = setup;
            return;
        }
    matches.saved.push_back(setup);
}

// What was saved, on the map and the side of `now`. The mode and the size are of the map: they come along on the side where they were saved.
inline GameSetup recalled(const GameSetup& saved, const GameSetup& now)
{
    GameSetup setup = saved;
    setup.map = now.map;
    if (!dice::hfe::command::drops::alike(dice::hfe::command::drops::matchOf(saved.drops).map, now.map))
        setup.drops = now.drops;            // it was saved on another map, or says nothing of the vehicles
    if (saved.open != now.open)
    {
        setup.mode = now.mode;
        setup.size = now.size;
        setup.bots = now.bots;
        setup.open = now.open;
    }
    return setup;
}

// The rules of the mod, on the map and the side of `now`.
inline GameSetup plainOf(const GameSetup& now)
{
    GameSetup setup;
    setup.map = now.map;
    setup.mode = now.mode;
    setup.size = now.size;
    setup.bots = now.bots;
    setup.open = now.open;
    return setup;
}

// The configuration that he works with, as it was saved; a name that nobody has any more is that of the mod.
inline GameSetup configured(const Matches& matches, const GameSetup& now)
{
    for (const GameSetup& one : matches.saved)
        if (!matches.config.empty() && one.map == matches.config)
            return recalled(one, now);
    return plainOf(now);
}

inline void dropMatch(Matches& matches, const std::string name)         // not a reference: it may be that of the configuration itself
{
    if (matches.config == name)
        matches.config.clear();
    for (std::size_t i = matches.saved.size(); i-- > 0;)
        if (matches.saved[i].map == name)
            matches.saved.erase(matches.saved.begin() + i);
}

// The entry of the list that has all of `setup`, whoever one plays against; -1: none.
inline int placeInList(const Matches& matches, GameSetup setup)
{
    for (std::size_t i = 0; i < matches.list.size(); ++i)
    {
        setup.bots = matches.list[i].bots;
        setup.open = matches.list[i].open;
        if (setup == matches.list[i])
            return static_cast<int>(i);
    }
    return -1;
}

// `setup` at the end of the list, with all that was chosen for it; the same layout may come twice. From then on the entry has
// rules of its own. A match without an end would never reach the next map, so it gets two rounds. False: the list is full.
inline bool addToList(Matches& matches, GameSetup setup)
{
    if (setup.map.empty() || matches.list.size() >= kLongestList)
        return false;
    twoRounds(setup);
    matches.list.push_back(setup);
    return true;
}

// What was changed on the page goes to the entry whose rules it shows. Another map there: it shows none. True: the list has changed.
inline bool editList(Matches& matches, const GameSetup& setup)
{
    if (matches.edited < 0 || matches.edited >= static_cast<int>(matches.list.size()) || matches.list[matches.edited].map != setup.map)
    {
        matches.edited = -1;
        return false;
    }
    GameSetup& entry = matches.list[matches.edited];
    if (entry == setup)
        return false;
    entry = setup;
    return true;
}

inline void moveInList(Matches& matches, int place, int by)
{
    const int count = static_cast<int>(matches.list.size()), to = place + by;
    if (place < 0 || place >= count || to < 0 || to >= count)
        return;
    std::swap(matches.list[place], matches.list[to]);
    matches.edited = matches.edited == place ? to : matches.edited == to ? place : matches.edited;
}

inline void dropFromList(Matches& matches, int place)
{
    if (place < 0 || place >= static_cast<int>(matches.list.size()))
        return;
    matches.list.erase(matches.list.begin() + place);
    matches.edited = matches.edited == place ? -1 : matches.edited > place ? matches.edited - 1 : matches.edited;
}

// The rules of `setup` for every entry; the layouts and their bots stay.
inline void rulesForList(Matches& matches, const GameSetup& setup)
{
    for (GameSetup& entry : matches.list)
    {
        GameSetup one = setup;
        one.map = entry.map;
        one.mode = entry.mode;
        one.size = entry.size;
        one.bots = entry.bots;
        one.open = entry.open;
        one.drops = entry.drops;
        takeBots(one, entry);
        twoRounds(one);
        entry = one;
    }
}

// The matches of the list, all of one side, that of `with`. `chance` is any number, another one for another order.
inline std::vector<GameSetup> matchesOfList(const Matches& matches, const GameSetup& with, unsigned chance)
{
    std::vector<GameSetup> all = matches.list;
    for (GameSetup& one : all)
    {
        one.open = with.open;
        if (all.size() > 1)
            twoRounds(one);                     // a file that was changed by hand
    }
    if (matches.shuffled)
        for (std::size_t i = all.size(); i > 1; --i)
        {
            chance = chance * 1664525u + 1013904223u;
            std::swap(all[i - 1], all[(chance >> 16) % i]);
        }
    return all;
}

} // namespace modernmenu

#endif // MENU_MODERN_SETUP_H
