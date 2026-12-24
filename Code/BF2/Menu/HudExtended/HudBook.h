// [CHOSEN, not recovered] docs/hud-extended.md. Every command of hudBuilder that OpenBF2 adds: what it wants, of which kind, and what it does. The console, the
// manual and the HUD space of the editor are made from this one list. No engine here: Code/Tests/hud_extended.cpp.
#ifndef MENU_HUDEXTENDED_HUDBOOK_H
#define MENU_HUDEXTENDED_HUDBOOK_H

#include <string>
#include <vector>

namespace dice {
namespace hfe {
namespace hud {
namespace extended {

enum class Wants
{
    Number, Whole, Flag,        // 1.5; 3; 0 or 1
    New,                        // a name of one's own
    Part,                       // a part of the HUD
    Calculation, Words,         // "PrimaryAmmo < 8"; "{SpeedKmh:%d} km/h"
    Colour, Picture, Font, Sound, File,
    Event, Animation, Model, List, Variable, Property, Curve,
    One,                        // of `choices`
    Rest                        // any more words
};

struct Argument
{
    std::string              name;
    Wants                    wants = Wants::Number;
    std::vector<std::string> choices;
    bool                     optional = false;
};

struct Command
{
    std::string           name;
    std::string           of;           // the kind of part that it is about: "ring", "text"; "part": any; "": none, it stands for itself
    std::vector<Argument> arguments;
    std::string           about;
    std::string           group;        // variables, place, animation, drawing, layers, models, tools

    std::string form() const;           // "createRingNode parent name x y radius thickness"
};

const std::vector<Command>& commands();
const Command*              command(const std::string& name);       // in any case of its letters
std::string                 nearest(const std::string& name, const std::vector<std::string>& among);       // the one probably meant, or none

// Whether these words can be read as what the command wants, as far as words alone can tell. False: `complaint` says which cannot.
bool fits(const Command& command, const std::vector<std::string>& words, std::string& complaint);
std::string help(const std::string& name);                          // of one, or of all with an empty name
bool number(const std::string& word, double& out);                  // whatever the language of the system

} // namespace extended
} // namespace hud
} // namespace hfe
} // namespace dice

#endif // MENU_HUDEXTENDED_HUDBOOK_H
