// [CHOSEN, not recovered] [TEMP] Test tool, not part of the game (page_picture.cpp): what of a page's words cannot be read.
#pragma once
#include <string>
#include <vector>

namespace pagetexts {

struct Place { int x, y; std::string name; };

std::vector<std::string> lost();        // words cut by an edge, wider than their own place, or one to a line
std::vector<Place>       toPoint();     // everything that shows the hand under the mouse
bool                     placeOf(const std::string& words, int at[2]);   // of the thing that says that, accents left out

}
