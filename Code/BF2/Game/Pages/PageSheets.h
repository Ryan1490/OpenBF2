// [CHOSEN, not recovered] docs/pages.md. A page (RML) as a mod wants it: blocks that it places stand by themselves, things that it adds
// are there, and its rules come last. No engine and no RmlUi here: Code/Tests/page_book.cpp
#ifndef GAME_PAGES_PAGESHEETS_H
#define GAME_PAGES_PAGESHEETS_H

#include "PageBook.h"
#include "PageLayout.h"

#include <functional>
#include <string>
#include <vector>

namespace dice {
namespace hfe {
namespace pages {

struct Name
{
    std::string page;                       // "*": every page that has it
    std::string name;                       // "kit.item.chosen": a block, a part of it, a state of that
    std::string where;                      // a selector of the sheets, or several with commas
    std::string about;
    std::string from;                       // "left bottom": from where it grows
    bool        forMods;                    // a player who arranges the page does not get it
};

// blocks.txt, beside the pages: what can be named and where it is. "page | name | where | about | from | mods"; # begins a remark.
class Names
{
public:
    void read(const std::string& text);
    const Name* find(const std::string& page, const std::string& name) const;
    const std::vector<Name>& all() const { return m_names; }

private:
    std::vector<Name> m_names;
};

struct Page
{
    std::string              text;
    std::vector<std::string> complaints;    // about blocks that the page does not have
};

typedef std::function<std::string(const std::string&)> Worded;      // the name of a translation: its words; anything else: as it is
typedef std::function<bool(const std::string& node, double& width, double& height)> Sized;      // a group of the HUD, in lines of 1080

// `shape` of the window: width by height. `outlined`: every block has a frame and tells its name. `own`: what the player has moved, on top of
// what the mod says. While he is `arranging` the page, what he has hidden is there, but pale.
Page arranged(const std::string& rml, const std::string& page, double shape, const Names& names, const Book& book, const Worded& worded,
              bool outlined = false, const Sized& sized = Sized(), const Layout* own = nullptr, bool arranging = false);

// Whether another shape of the window makes another page.
bool alike(const Book& book, const std::string& page, double shape, double other, const Layout* own = nullptr);

// The corner or the edge of a block that stays where it is when the block gets larger: "right top".
std::string growsFrom(const Names& names, const Book& book, const std::string& page, double shape, const std::string& block);

} // namespace pages
} // namespace hfe
} // namespace dice

#endif // GAME_PAGES_PAGESHEETS_H
