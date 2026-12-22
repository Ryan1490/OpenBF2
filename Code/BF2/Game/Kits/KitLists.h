// [CHOSEN, not recovered] docs/kits.md. What a player may put into a kit, and what the server makes of what he asks for. Names only,
// nothing of the engine: Code/Tests/kit_lists.cpp.
#ifndef GAME_KITS_KITLISTS_H
#define GAME_KITS_KITLISTS_H

#include <functional>
#include <map>
#include <string>
#include <utility>
#include <vector>

namespace dice {
namespace hfe {
namespace kits {

const int kFirstSlot = 1, kLastSlot = 9;        // ObjectTemplate.itemIndex: the keys that take a thing in hand

struct Item
{
    std::string name;                           // of the template, as the mod writes it
    int         slot;
    int         level;                          // of the mod's own unlocks; 0: everybody has it
};

struct Kit
{
    std::string       name;
    int               team, place;              // place: 0 to 6, the class
    std::vector<Item> items;
};

enum Mixing { AsTheMod, SameClass, SameArmy, Everything };      // AsTheMod: with its unlocks; SameClass: of both armies of the level

struct Offer
{
    std::string item;
    int         slot;
    int         level, place;                   // the mod's own unlock, and the class that has it
    int         unlock;                         // of the file
    int         perTeam;                        // 0: any number
    double      weight;
    bool        own;                            // what the kit has anyway
};

// Menu/KitBuilder/<army>_<class>.con of a mod.
struct File
{
    File() : maxWeight(0.0) {}

    std::vector<Offer>         offers;
    std::map<int, std::string> kinds;           // "primary", "gadget"...: the name of a text
    std::map<std::string, double> weights;      // in small letters; also of things that the kit has anyway
    double                     maxWeight;       // 0: none
};

struct Choice
{
    int         slot;
    std::string item;
};

typedef std::function<bool(const std::string& item)> Known;

// False when it says nothing. Each line that cannot be understood is told, and the others count.
bool readFile(const std::string& text, File& file, std::vector<std::string>& complaints);

// For each place its own thing first. `file` may be null; with one, `mixing` does not count.
std::vector<Offer> offersOf(const std::vector<Kit>& all, const Kit& own, Mixing mixing, const File* file, const Known& known);

// The way in which the mod lets one choose among its unlocks, on every server: the kit has one level, and in each place stands the highest
// unlock up to there. Empty: nothing is in that place.
std::string standing(const std::vector<Offer>& offers, int slot, int level);
// The level to ask for so that `item` stands there; `now` where it does already.
int levelFor(const std::vector<Offer>& offers, int slot, const std::string& item, int now);

// What is exchanged: a thing for a place, never the kit's own. What is not allowed is left out, the rest stays.
// `carried`: how many of the side have it now.
std::vector<Choice> accepted(const Kit& own, const std::vector<Offer>& offers, double maxWeight, const std::vector<Choice>& wish,
                             const std::function<int(const std::string& item)>& carried, const std::function<bool(const Offer& offer)>& unlocked);

// What a bot takes with him: at each place where his own thing suits him, one of those that are offered there and suit him as well.
// His own comes up twice as often as any other. `dice(n)` answers 0 to n - 1.
std::vector<Choice> drawn(const std::vector<Offer>& offers, const std::function<bool(const std::string& item)>& suits,
                          const std::function<int(int)>& dice);

// How often one may ask: for each class of both sides in one go when he comes in, then a few times each second.
class Pace
{
public:
    Pace();
    bool take(double now);                      // seconds

private:
    double m_left, m_since;
};

// A wish as a client sends it: with the numbers of templates in place of their names.
struct Asked
{
    int team, place;
    std::vector<std::pair<int, unsigned int>> things;           // the place in the kit, and what is wanted there
};

const unsigned char kVersion = 1;               // the first byte of whatever is sent about kits

// Bytes: the version, the side, the class, how many; for each the place and the number, the lowest byte first.
std::vector<unsigned char> writeAsked(const Asked& asked);
bool                       readAsked(const unsigned char* bytes, unsigned int size, Asked& asked);         // false: not one of these

// "3:usrif_m4 5:gadg_medikit"
std::string         textOf(const std::vector<Choice>& choices);
std::vector<Choice> choicesOf(const std::string& text);

} // namespace kits
} // namespace hfe
} // namespace dice

#endif // GAME_KITS_KITLISTS_H
