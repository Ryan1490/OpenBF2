// [CHOSEN, not recovered] docs/hud-extended.md. The variables of the HUD: those of 2005, those that OpenBF2 adds as numbers, and those of the mod. What is new
// here is only what the client knows of its own player anyway: nothing more about an enemy than the HUD of 2005 says.
#ifndef MENU_HUDEXTENDED_HUDVALUES_H
#define MENU_HUDEXTENDED_HUDVALUES_H
#if !DEDICATED

#include "../../Math/Vec3.h"
#include "HudEvents.h"
#include "HudExpression.h"

#include <string>
#include <vector>

namespace dice {
namespace hfe {
class HudInformationLayer;
namespace world { class IObject; class IPlayer; }
namespace hud {
namespace extended {

struct Value
{
    std::string name, about;
    char        type = 'f';             // b, i, f, s, w
    char        from = 'g';             // g: of the game of 2005, n: new, m: of the mod
    const void* at = nullptr;           // bool*, int*, float*, const char**, const wchar_t**
};

std::vector<Value> values();                                         // all of them, by name
bool               valueNamed(const std::string& name, Value& out);  // in any case of its letters
std::string        plain(const Value& value);                        // what it is now, as holdValue takes it
std::string        shown(const Value& value);                        // the same for somebody to read: words between quotation marks

bool isNewValue(const void* at);                                     // one of those that OpenBF2 adds
void beginValues(HudInformationLayer& layer);                        // makes the new ones known, once
void readValues(float delta, const Clock& clock, Events& events);    // once a picture; raises what has happened since the last
void forgetValues();
void endValues();                                                    // the HUD is taken apart: its variables with it
world::IObject* flagAt(int index);                                   // that of Flag1 and so on, or null
world::IPlayer* mateAt(int index);                                   // the man of Mate1 and so on, or null
world::IObject* heldWeapon(world::IPlayer* self);                    // what he holds, or the weapon of his seat
// Where that is: 'c' a contact of his radar, 'm' a mark of his squad, 'r' the missile, 'n' the way his vehicle points, 'w' the way it goes, 'g' the way its gun points, 'h' the horizon
// where he looks. `eye` and `ahead`: his camera. False: it is not there.
bool            placeSaid(char what, int index, const Vec3& eye, const Vec3& ahead, Vec3& out);
// The middle of the vehicle that he can take, in units from the middle of the screen, and how wide and high it is there. False: it is not before him (HudThings.cpp).
bool            rideAt(float& x, float& y, float& wide, float& high);
void            showPage(int page);
bool            hasWheel();                                          // the HUD of the mod has a part that reads VisionWheel: Game/Vision/VisionEngine.h
// The warning that is shown now, for its variables. `colour`: of hudBuilder.createColor.
void            showAlert(bool there, const std::string& words, int gravity, int colour, int count);
unsigned        orderNow();                                          // another number for each order of his squad, 0 while it has none (HudThings.cpp)

// One of the mod. False: that name is taken by another type.
bool makeValue(const std::string& name, char type, const std::string& begin);
// What it is from now on; null for a name that is none of the mod's. A string takes words, the others a calculation.
bool feedValue(const std::string& name, std::unique_ptr<Expression> number, std::unique_ptr<Template> words);
void workValues(const Clock& clock);                                 // the calculations of the mod, in the order of its lines

// A value held in place of what the game says, for the editor and for a recording that is played again.
bool holdValue(const std::string& name, const std::string& value);
// The game tells who has killed whom. `killer`: null for the guns of a commander; `weapon`: its name in the texts of the game; `vehicle`: the picture is the one of a vehicle.
void killTold(world::IPlayer* killer, world::IPlayer& victim, const std::string& weapon, const std::string& picture, bool vehicle);
void releaseValue(const std::string& name);                          // empty: all
void applyHeld();

} // namespace extended
} // namespace hud
} // namespace hfe
} // namespace dice

#endif
#endif // MENU_HUDEXTENDED_HUDVALUES_H
