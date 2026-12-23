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

// What one sees in the glass of a sight: a red dot, or the marks of a telescope.
struct Dot
{
    std::string texture;
    double      glass[3];                       // its middle: right, up, ahead in metres, in the space of the accessory, or of the weapon
    double      wide, high;                     // half of it, metres
    bool        round;
    double      across;                         // the picture as the eye sees it, degrees
    double      colour[3];                      // red, green, blue, 0 to 1
    bool        crosshair;                      // instead of that: the colour which the player has chosen for his crosshair
};
const std::size_t kMostDots = 4;                // in one sight, over each other

struct Accessory
{
    std::string              name, type;        // "acog", "optic": of one type a weapon has one
    std::string              title, icon;
    std::string              eye;               // "0/-0.02/0.01/0.5": how the weapon moves in the view when he aims with it: right, up, ahead, nose down
    std::string              eyePoint;          // or where his eye is then, in the space of its mesh: that is the same on every weapon
    std::vector<Dot>         dots;
    std::vector<std::string> rails;             // it fits on any of them
    std::vector<Change>      changes;           // in the order of the file
};

struct Rail
{
    std::string type, rail;
    std::string place;                          // where the origin of an accessory comes to lie on the weapon; empty: on that of the weapon
};

// The files Menu/Accessories/*.con of a mod, one after the other.
struct Rack
{
    std::vector<Accessory>                                               accessories;     // their order is that of the page and of the network
    std::map<std::string, std::vector<Rail>>                             rails;           // by the weapon in small letters
    std::map<std::string, std::string>                                   places;          // "weapon accessory": instead of that of its rail
    std::map<std::string, std::string>                                   eyes;            // weapon: his eye behind its own sights, "0/0.143/-0.219/0.59"
    std::map<std::string, std::vector<Dot> >                             dots;            // weapon: in the sight that is a part of its own mesh
    std::map<std::string, std::string>                                   ready;           // "weapon a+b": a weapon that the mod has already
    std::map<std::string, std::pair<std::string, std::vector<std::string>>> variants;     // and that one: which weapon it is, with what
    std::map<std::string, std::string>                                   bare;            // "weapon type": its mesh with such an accessory on it
    std::map<std::string, std::vector<std::pair<std::string, std::string>>> hidden;       // "weapon type": or its own without what lies in these boxes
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

// A kit of the mod can have such a weapon (WeaponTemplate.variant) from the start. It is then the weapon that it was made from, with its own
// accessories on it as long as somebody chooses nothing; this instead of accessories takes them all off.
extern const char* const kNothing;                                          // "none"
bool isVariant(const Rack& rack, const std::string& weapon, std::string& base, std::vector<std::string>& with);

// What is on the weapon when somebody has chosen that, and what to choose so that this is on it.
std::vector<std::string> worn(const Rack& rack, const std::string& weapon, const std::vector<std::string>& choice);
std::vector<std::string> choiceFor(const Rack& rack, const std::string& weapon, const std::vector<std::string>& worn);

// What is on it once somebody has pressed `accessory`: it goes when it was `on`, else it comes, in the place of the one of its type. When the mod
// has it together with others alone, those come with it: of these weapons the one that is nearest to what was on.
std::vector<std::string> pressed(const Rack& rack, const std::string& weapon, const std::vector<std::string>& on, const std::string& accessory);

// How the weapon moves in the view when he aims with that on it, as Accessory::eye; empty: it does not.
std::string aimedWith(const Rack& rack, const std::string& weapon, const Accessory& accessory);

// What shines in the sight on that weapon, with `glass` in the space of the weapon's mesh, and by how many degrees the nose of the weapon points
// up while he aims: the sight does not. False: nothing.
std::vector<Dot> dotsWith(const Rack& rack, const std::string& weapon, const std::vector<std::string>& accessories, double& up);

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
                        const std::function<bool(const std::string& name)>& there = std::function<bool(const std::string& name)>(), bool meshes = true);

// A weapon whose iron sights would stand in a scope: the lines that make its mesh without them, `name` being what that is called, or
// nothing. `text` as for variantText, which takes that mesh when it is told to (`meshes`: a server has none).
std::string meshText(const Rack& rack, const std::string& weapon, const std::string& text, const std::vector<std::string>& accessories, std::string& name);

// "CRD_UNIFORM/1.5/-2/1" and "0.6 1.2" by a factor; the yes or no at the end of a distribution stays.
std::string scaledWords(const std::string& words, double factor);

} // namespace kits
} // namespace hfe
} // namespace dice

#endif // GAME_KITS_ACCESSORIES_H
