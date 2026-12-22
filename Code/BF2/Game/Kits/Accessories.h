// [CHOSEN, not recovered] docs/accessories.md. What can be put on a weapon, and the text of the weapon that comes out of it. Words only,
// nothing of the engine: Code/Tests/accessories.cpp.
#ifndef GAME_KITS_ACCESSORIES_H
#define GAME_KITS_ACCESSORIES_H

#include <functional>
#include <map>
#include <string>
#include <utility>
#include <vector>

namespace dice {
namespace hfe {
namespace kits {

struct Change
{
    enum Kind { Set, Replace, Swap, Part, Line };

    Kind        kind;
    std::string what, with;                     // Set: a property and its values; Replace: words; Swap and Part: templates
    std::string place;                          // Swap and Part: a position; empty: that of the thing it replaces
};

struct Accessory
{
    std::string              name, type;        // "acog", "optic": of one type a weapon has one
    std::string              title, icon;
    std::string              eye;               // "0/-0.02/0.01/0.5": how the weapon moves in the view when he aims with it: right, up, ahead, nose down
    std::vector<std::string> rails;             // it fits on any of them
    std::vector<Change>      changes;           // in the order of the file
};

// The files Menu/Accessories/*.con of a mod, one after the other.
struct Rack
{
    std::vector<Accessory>                                               accessories;     // their order is that of the page and of the network
    std::map<std::string, std::vector<std::pair<std::string, std::string>>> rails;        // weapon in small letters: type, rail
    std::map<std::string, std::string>                                   ready;           // "weapon a+b": a weapon that the mod has already
    std::map<std::string, std::string>                                   bare;            // "weapon type": its mesh with such an accessory on it
};

// Adds to `rack`. Each line that cannot be understood is told, and the others count.
void readAccessories(const std::string& text, Rack& rack, std::vector<std::string>& complaints);

const Accessory* accessoryOf(const Rack& rack, const std::string& name);

// The same on two computers only when their files say the same.
unsigned int printOf(const Rack& rack);

// What `weapon` takes, in the order of the rack.
std::vector<const Accessory*> fitting(const Rack& rack, const std::string& weapon);

// Of what somebody wants, what the weapon can have at the same time: known ones that fit, the first of each type, in the order of the rack.
std::vector<std::string> chosen(const Rack& rack, const std::string& weapon, const std::vector<std::string>& wanted);

// What a bot puts on it: of each type nothing, twice as often as any one of them. `dice(n)` answers 0 to n - 1.
std::vector<std::string> drawnFor(const Rack& rack, const std::string& weapon, const std::function<int(int)>& dice);

// "usrif_scarh__acog__silencer"; the weapon itself without accessories.
std::string variantName(const std::string& weapon, const std::vector<std::string>& accessories);

// The weapon of the mod that is this one with those, or nothing.
std::string readyMade(const Rack& rack, const std::string& weapon, const std::vector<std::string>& accessories);

// What the files of a weapon say, for the same weapon with accessories under the name of its variant. `text`: its .con with what that
// includes put in its place. Lines "scale <property> <factor>" are for the engine: the text does not have the value. The templates beside
// the weapon that no accessory changes, such as its sounds, stay those of the weapon; one that is changed gets a name after what changes
// it, and is left out when it is `there` already. "replace" counts in all of them, the other changes in the weapon.
std::string variantText(const Rack& rack, const std::string& weapon, const std::string& text, const std::vector<std::string>& accessories,
                        const std::function<bool(const std::string& name)>& there = std::function<bool(const std::string& name)>());

// "CRD_UNIFORM/1.5/-2/1" and "0.6 1.2" by a factor; the yes or no at the end of a distribution stays.
std::string scaledWords(const std::string& words, double factor);

} // namespace kits
} // namespace hfe
} // namespace dice

#endif // GAME_KITS_ACCESSORIES_H
