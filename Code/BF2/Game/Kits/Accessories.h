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

// What comes out of a weapon while it is on: a laser with the dot where it falls, or the light of a lamp.
struct Ray
{
    bool   lamp;
    double from[3];                             // right, up, ahead in metres, in the space of the accessory, or of the weapon
    double colour[3];
    double reach;                               // metres
    bool   infrared;                            // only who sees by amplified light sees it: docs/visions.md
    double wide;                                // of a lamp: its cone, degrees
};
const std::size_t kMostRays = 4;                // on one weapon

// An effect of the mod that hangs on a weapon: docs/effects.md, "Of a weapon".
struct Hung
{
    enum When { On, Always, Fire, Hot };        // On: with lasers and lamps, by the same key
    std::string effect;
    double      from[3];                        // as Ray::from
    When        when;
};
const std::size_t kMostHung = 4;                // on one weapon

// How the world looks through a sight.
struct View
{
    bool        there;
    bool        night;                          // OpenBF2 makes it so, in the glass alone; else two scripts of the mod, as long as he aims
    double      gain, colour[3];                // how many times brighter at most, and in which colour
    std::string on, off;
};

typedef std::vector<std::pair<std::string, std::string>> Textures;     // of a mesh: this file instead of that one

struct Accessory
{
    std::string              name, type;        // "acog", "optic": of one type a weapon has one
    std::string              title, icon;
    std::string              eye;               // "0/-0.02/0.01/0.5": how the weapon moves in the view when he aims with it: right, up, ahead, nose down
    std::string              eyePoint;          // or where his eye is then, in the space of its mesh: that is the same on every weapon
    std::vector<Dot>         dots;
    std::vector<Ray>         rays;
    std::vector<Hung>        hung;
    View                     view;
    Textures                 textures;          // on the mesh of the weapon
    std::vector<std::string> weapons;           // that come with it, each in its own place of the kit: a grenade launcher under the barrel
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
    std::map<std::string, std::vector<Ray> >                             rays;            // weapon: out of what is a part of its own mesh
    std::map<std::string, std::vector<Hung> >                            hung;            // weapon: on itself
    std::map<std::string, View>                                          views;           // weapon: through that sight
    std::map<std::string, Textures>                                      textures;        // "weapon accessory": and those of the accessory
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
// `mesh`: the weapon whose mesh is seen, when that is another one: startOf.
std::vector<Dot> dotsWith(const Rack& rack, const std::string& weapon, const std::vector<std::string>& accessories, double& up, const std::string& mesh = std::string());

// What comes out of that weapon when it is on, `from` in the space of its mesh, and how the world looks through its sight; false: as it is.
std::vector<Ray> raysWith(const Rack& rack, const std::string& weapon, const std::vector<std::string>& accessories, const std::string& mesh = std::string());
bool viewWith(const Rack& rack, const std::string& weapon, const std::vector<std::string>& accessories, View& view, const std::string& mesh = std::string());
std::vector<Hung> hungWith(const Rack& rack, const std::string& weapon, const std::vector<std::string>& accessories, const std::string& mesh = std::string());

// The weapons that come with those into the kit.
std::vector<std::string> weaponsWith(const Rack& rack, const std::vector<std::string>& accessories);

// What a bot puts on it: of each type nothing, twice as often as any one of them. `dice(n)` answers 0 to n - 1.
std::vector<std::string> drawnFor(const Rack& rack, const std::string& weapon, const std::function<int(int)>& dice);

// Many mods name such a weapon after what is on it: "chsht_hawk_coyote" is "chsht_hawk" with the accessory "coyote". Empty: it is not that.
std::string accessoryInName(const Rack& rack, const std::string& weapon, const std::string& base);

// "usrif_scarh__acog__silencer"; the weapon itself without accessories.
std::string variantName(const std::string& weapon, const std::vector<std::string>& accessories);

// Which weapon of the mod to begin with for these: the one that has most of them on it and nothing else, or this one itself. `left`: what is still to
// be put on it.
std::string startOf(const Rack& rack, const std::string& weapon, const std::vector<std::string>& accessories, std::vector<std::string>& left);

// The weapon of the mod that is this one with those, or nothing.
std::string readyMade(const Rack& rack, const std::string& weapon, const std::vector<std::string>& accessories);

// What the files of a weapon say, for the same weapon with accessories under the name of its variant. `text`: its .con with what that
// includes put in its place. Lines "scale <property> <factor>" are for the engine: the text does not have the value. The templates beside
// the weapon that no accessory changes, such as its sounds, stay those of the weapon; one that is changed gets a name after what changes
// it, and is left out when it is `there` already. "replace" counts in all of them, the other changes in the weapon.
std::string variantText(const Rack& rack, const std::string& weapon, const std::string& text, const std::vector<std::string>& accessories,
                        const std::function<bool(const std::string& name)>& there = std::function<bool(const std::string& name)>(), bool meshes = true);

// The lines that give the weapon `name`, which is this one with accessories, their textures. Its mesh stays that of the weapon: only the colours
// are others, and they are loaded when somebody sees them. A server needs none of it.
std::string paintText(const Rack& rack, const std::string& weapon, const std::vector<std::string>& accessories, const std::string& name);
// What such colours look like: the picture that they put on the weapon itself, as the mod has written it. Empty: it has no colours.
std::string swatchOf(const Rack& rack, const std::string& weapon, const std::string& accessory);

// Has it a mesh or sounds that are to be loaded with the level?
bool isHeavy(const Rack& rack, const std::string& weapon, const Accessory& accessory);

// A weapon whose iron sights would stand in a scope: the lines that make its mesh without them, `name` being what that is called, or
// nothing. `text` as for variantText, which takes that mesh when it is told to (`meshes`: a server has none).
std::string meshText(const Rack& rack, const std::string& weapon, const std::string& text, const std::vector<std::string>& accessories, std::string& name);

// "CRD_UNIFORM/1.5/-2/1" and "0.6 1.2" by a factor; the yes or no at the end of a distribution stays.
std::string scaledWords(const std::string& words, double factor);

} // namespace kits
} // namespace hfe
} // namespace dice

#endif // GAME_KITS_ACCESSORIES_H
