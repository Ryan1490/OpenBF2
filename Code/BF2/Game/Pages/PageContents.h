// [CHOSEN, not recovered] docs/pages.md. What the pages list and count with: the tabs of the options, the facts of a weapon that are told, how long
// a line of the chat stays. None of it is in the code. contents.con comes with the pages and says all of it, in the lines with which a mod changes
// it: pageBuilder.setList, addToList, removeFromList and setValue in Menu/Pages/*.con. No engine here: Code/Tests/page_contents.cpp
#ifndef GAME_PAGES_PAGECONTENTS_H
#define GAME_PAGES_PAGECONTENTS_H

#include "PageBook.h"

#include <map>
#include <string>
#include <vector>

namespace dice {
namespace hfe {
namespace pages {

class Contents
{
public:
    // `shipped` is the text of contents.con, `ofMod` are the lines of the mod, which count after it. A name that contents.con does not have, an item
    // that its list cannot have and a number out of its limits are told, with what there is instead, and change nothing. Of a name with a star in it,
    // "match.*.values", there is nothing yet, but a mod can have some.
    void take(const std::string& shipped, const std::vector<Line>& ofMod, std::vector<std::string>& complaints);

    const std::vector<std::string>& list(const std::string& name) const;        // empty: there is none
    bool               lists(const std::string& name, const std::string& item) const;
    const std::string& word(const std::string& name) const;
    double             number(const std::string& name) const;
    int                whole(const std::string& name) const { return static_cast<int>(number(name) + (number(name) < 0.0 ? -0.5 : 0.5)); }
    bool               has(const std::string& name) const { return m_values.count(name) != 0 || m_lists.count(name) != 0; }

    // Names of values of this kind: what "vehicle.tank.icon" and "vehicle.jet.icon" have in the middle.
    std::vector<std::string> between(const std::string& before, const std::string& after) const;

    // The lines that say what counts now, of the names with that part in them; for the console and for the start of a file of a mod.
    std::string text(const std::string& part) const;

private:
    struct Value
    {
        std::string word;
        double      number = 0.0, least = 0.0, most = 0.0;      // least above most: any
        bool        isNumber = false;
    };
    struct List
    {
        std::vector<std::string> items, can;                    // what it may have; empty: anything
        bool                     closed = true;
    };
    std::string say(const Line& line, bool shipped);            // what is wrong with it
    std::string alikeValue(const std::string& name) const;      // a shipped name of the same form, "" without one
    std::string alikeList(const std::string& name) const;       // likewise, but only one with a star
    std::string nearest(const std::string& name) const;

    std::map<std::string, Value> m_values;
    std::map<std::string, List>  m_lists;
    std::vector<std::string>     m_order;                       // of the names in contents.con
};

const Contents& contents();                 // of the running game, PagesEngine.cpp; of a tool or a test, its own

} // namespace pages
} // namespace hfe
} // namespace dice

#endif // GAME_PAGES_PAGECONTENTS_H
