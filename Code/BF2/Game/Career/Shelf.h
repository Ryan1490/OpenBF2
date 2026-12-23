// [CHOSEN, not recovered] docs/career.md. The weapons that each class can open, as the last match of this mod had them: the page of the career is open
// where no level is loaded and nothing knows them. No engine: Code/Tests/player_awards.cpp.
#ifndef GAME_CAREER_SHELF_H
#define GAME_CAREER_SHELF_H

#include "Career.h"
#include "../Arsenal/WeaponFacts.h"

#include <string>
#include <vector>

namespace dice {
namespace hfe {
namespace career {

struct ShelfFit                             // an accessory
{
    std::string id, name, icon;
};

struct ShelfGun
{
    std::string           id, name, icon;   // id: the template; icon: as the pages take it
    int                   level = 0;        // 0: he has it from the beginning, 1: the first that his class can open, ...
    arsenal::Facts        facts;
    std::vector<ShelfFit> fits;             // that open with its use, in their order
};

struct ShelfClass
{
    std::string           name, icon;
    std::vector<ShelfGun> guns;             // one of each level, the lowest first
};

struct Shelf
{
    ShelfClass classes[kClasses];

    bool any() const;
};

// The file of the profile has a part for each mod, which begins with "mod <name>". `keep` puts this one in the place of the one that is there.
std::string keep(const std::string& text, const std::string& mod, const Shelf& shelf);
Shelf       find(const std::string& text, const std::string& mod);

} // namespace career
} // namespace hfe
} // namespace dice

#endif // GAME_CAREER_SHELF_H
