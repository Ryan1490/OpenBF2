// [CHOSEN, not recovered] docs/pages.md. The lines of the mod about our pages, and the console object pageBuilder that takes them. In both
// images: a server is asked for the features too.
#ifndef GAME_PAGES_PAGESENGINE_H
#define GAME_PAGES_PAGESENGINE_H

#include "PageBook.h"

#include <string>

namespace dice {
namespace hfe {
namespace pages {

const Book& book();                         // Menu/Pages/*.con, read at the first question, and what the console said since
bool        feature(const char* name);
bool        outlined();                     // pageBuilder.outline 1: every block shows where it is and what it is called
unsigned    said();                         // another number after every change

// What pageBuilder.list answers: the names of the blocks, which the pages know and the engine does not.
void setLister(std::string (*lister)(const std::string& page));

} // namespace pages
} // namespace hfe
} // namespace dice

#endif // GAME_PAGES_PAGESENGINE_H
