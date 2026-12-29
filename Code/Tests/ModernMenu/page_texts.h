// [CHOSEN, not recovered] [TEMP] Test tool, not part of the game (page_picture.cpp): what of a page's words cannot be read.
#pragma once
#include <string>
#include <vector>

namespace pagetexts {

struct Place { int x, y; std::string name; };

std::vector<std::string> lost();        // words cut by an edge, wider than their own place, or one to a line
std::vector<Place>       toPoint();     // everything that shows the hand under the mouse
// The things to click that another one lies over, off the map: at their middle, or near one of their ends. Nothing under a sheet that takes the whole window.
std::vector<std::string> covered();
bool                     placeOf(const std::string& words, int at[2]);   // of the thing that says that, accents left out
bool                     shown(const std::string& path);    // something of that selector is there to be seen, its middle inside of what holds it
std::vector<std::string> ghosts();                          // parts of a circle of the map that has faded away, and that are drawn all the same

}
