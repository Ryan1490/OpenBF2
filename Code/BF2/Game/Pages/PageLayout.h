// [CHOSEN, not recovered] docs/pages.md, "The player's own arrangement". Where a player has moved the blocks of a page, how large he has made
// them and what he does not want to see: on top of what the mod says, and within what it allows. No engine here: Code/Tests/page_layout.cpp
#ifndef GAME_PAGES_PAGELAYOUT_H
#define GAME_PAGES_PAGELAYOUT_H

#include "PageBook.h"

#include <string>
#include <vector>

namespace dice {
namespace hfe {
namespace pages {

// All lengths in lines of a screen that has 1080, as in the lines of a mod. A window has fewer where the player has larger letters.
struct Box
{
    double left, top, width, height;
};

struct Moved
{
    double x = 0.0, y = 0.0;                // to the right and down
    double scale = 1.0, alpha = 1.0;
    bool   hidden = false;

    bool any() const { return x != 0.0 || y != 0.0 || scale != 1.0 || alpha != 1.0 || hidden; }
    bool operator==(const Moved& other) const
    {
        return x == other.x && y == other.y && scale == other.scale && alpha == other.alpha && hidden == other.hidden;
    }
};

struct Limits
{
    double least = 0.7, most = 1.3;         // of the size
    double alpha = 0.4;                     // at least
    bool   fixed = false;                   // the mod does not let him change it
    bool   stays = false;                   // it cannot be hidden: he would not get into the game, or miss a question
};

// Ours, and what the mod says with lockBlock and limitBlock.
Limits limitsOf(const Book& book, const std::string& page, double shape, const std::string& block);

// What of it counts under these limits, wherever the block stands.
Moved allowed(const Moved& moved, const Limits& limits);

// Nothing of the page gives an advantage, but a block that is lost cannot be moved back: some of it stays on the screen. `rest`: where it stands
// when nothing is moved. `from`: the corner from which it grows, "right top". `width` and `height`: of the window.
Moved within(const Moved& wanted, const Limits& limits, const Box& rest, const std::string& from, double width, double height);
Box   shown(const Box& rest, const Moved& moved, const std::string& from);

// While he drags it: an edge or the middle comes to lie on one of the others', or on the margin or the middle of the window, when that is nearer
// than `reach`. `box` is where it is now; `x` and `y` are changed. The lines that it lies on are told.
struct Guide
{
    bool   upright;
    double at;
};
std::vector<Guide> snapped(const Box& box, const std::vector<Box>& others, double width, double height, double reach, double& x, double& y);

// The file of the player: "pageBuilder.moveBlock map -100 40" and so on, for each page and each kind of window by itself.
class Layout
{
public:
    void read(const std::string& text);     // any other line is left out
    std::string text() const;
    std::string forMod(const std::string& page, double shape) const;        // the same lines for one window, as a file of a mod

    Moved of(const std::string& page, double shape, const std::string& block) const;
    void  set(const std::string& page, double shape, const std::string& block, const Moved& moved);
    void  forget(const std::string& page, double shape);
    std::vector<std::string> blocks(const std::string& page, double shape) const;      // that are changed

    unsigned version() const { return m_version; }

private:
    struct Entry
    {
        std::string page, block;
        int         window;                 // which of the kinds
        Moved       moved;
    };
    std::vector<Entry> m_entries;
    unsigned           m_version = 0;
};

// 4:3, 16:10, 16:9, 21:9, 32:9: windows of one kind have the same arrangement.
void windowOf(double shape, double& from, double& to);

} // namespace pages
} // namespace hfe
} // namespace dice

#endif // GAME_PAGES_PAGELAYOUT_H
