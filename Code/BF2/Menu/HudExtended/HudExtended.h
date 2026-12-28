// [CHOSEN, not recovered] docs/hud-extended.md. What the engine asks of the additions to hudBuilder, and what they ask of each other.
#ifndef MENU_HUDEXTENDED_HUDEXTENDED_H
#define MENU_HUDEXTENDED_HUDEXTENDED_H
#if !DEDICATED

#include "HudParts.h"

#include <list>
#include <string>

namespace dice {
namespace meme { struct Rect; class System; }
namespace hfe {
class ConsoleObject;
class HudInformationLayer;
namespace hud {
class Bf2HudBuilder;
namespace extended {

class Blows;

void begin(Bf2HudBuilder* builder, meme::System* system);        // before the files of the HUD are read; again when it is built anew
void update(float delta);                                        // once a picture, after the values of the HUD and before its parts
void forget();                                                   // a new round: nothing has happened yet
void end();                                                      // before the HUD is taken apart
void painting(bool begins);                                      // around the painting of the HUD, for its cost
bool killsAsText();                                              // who has killed whom comes into the list of messages: hudBuilder.setKillTexts
bool counting();                                                 // that is asked for
double stopwatch();                                              // seconds
bool ontoScreens();                                              // what is painted now goes onto a texture in the world
bool plainGlass(const Part& of);                                 // the engine's own effects are not there: a part paints its sheet of glass itself, as a plain one
bool beginPicture();                                             // what is painted now goes onto a picture of its own, for setHudEffect; false: it does not
void endPicture();                                               // and that over the view
void paintScreens(meme::System* system);                         // the parts that are shown there; after the HUD
std::string recordsFolder();                                     // Documents/Battlefield 2/HudRecords, made if it is not there (HudThings.cpp)

// A variable of that name for a command of 2005. One that nobody has made stands at nothing from then on, and OpenBF2.log says so: it ended the game before.
bool*           boolOf(const std::string& name);
int*            intOf(const std::string& name);
float*          floatOf(const std::string& name);
const char**    textOf(const std::string& name);
const wchar_t** wideTextOf(const std::string& name);
void            used(const void* variable);                       // a line of 2005 reads it: one that OpenBF2 adds has to be worked out then
void            unknown(const std::string& name, const char* kind);     // only the line of the log: the command goes on without it

void fault(int line, const std::string& what);                   // what hudBuilder said before it ended the game, with the line of its source
void lost(bool now);                                             // a part could not be made: the lines that follow are about nothing, and say nothing

const Clock&         clock();
Events&              events();
const Colour*        colourNamed(const std::string& name);       // null: there is none
// What the player has chosen for every HUD, with a line of the mod or without: Options, Interface.
double               seenByPlayer();                             // how much of it he sees, 0 to 1
double               larger();                                   // how large its parts are in the corners, 1 as the mod has them
bool                 forEyes();                                  // its colours are moved for eyes that see red and green alike
void                 forEyes(float& red, float& green, float& blue);
void                 grown(meme::Quad& quad, meme::Rect& clip);  // a quad of a part that stands in a corner, larger or smaller about that corner
bool                 viewedPlace(float& x, float& y, float& z);  // where he looks, up to 1200 m away; false: into the sky
bool                 hides();                                    // he has put all of it away with its key
void                 putAway(bool away);                         // or it is given back
bool                 pressed(const std::string& key);            // true: it is one of the HUD's (Menu/Modern/ModernMenuBridge.cpp)
void                 released(const std::string& key);           // empty: the window has lost the keyboard
double               lagging();                                  // how far all of the HUD lags behind his head, in units
Blows&               blows();                                    // HudHits.h: what he feels of the last hits
meme::TextureHandle  crackPicture();                             // of setHitPicture; 0: lines instead
Parts&               parts();
const Names&         names();
HudInformationLayer* layer();
Bf2HudBuilder*       builder();
Edges                wholeScreen();
Edges                overScreen();                              // a little more: for what has to cover all of it
Edges                edges(meme::System* system);
float                unitShape(meme::System* system);            // how wide a unit of the HUD is on the screen, against its height
void                 readScreen(meme::System* system);           // once a picture (HudThings.cpp)
float                pixelSize();                                // how many units high a pixel of the screen is
void                 ontoDot(float& x, float& y);                // the nearest place where a dot of a picture lies on one of the screen
bool                 stayPut(bool now);                          // what is drawn is where it says, whatever the mod's menu shader; what it was before
const Colour*        colourAt(int index);
meme::TextureHandle  white(meme::System* system);                // a picture that is white all over
meme::TextureHandle  disc(meme::System* system);                 // white within a circle, nothing around it
meme::TextureHandle  pictureIfThere(const std::string& file);    // of the mod; 0: there is none
meme::TextureHandle  square(meme::System* system);               // white, and nothing at its very edge
void                 play(const std::string& sound);
std::string          noEvent(const std::string& name);                // what to say about an event that there is not
double               motion();                                   // how much of shakes and sways the player wants: 1, a part or 0
double               viewYaw();                                  // where he looks, in degrees
double               viewPitch();
// Where that thing of the world is on the HUD; false: there is none now. `ahead`: not behind him.
bool                 thingKnown(const std::string& name);             // there can be one of that name
bool                 thingAt(meme::System* system, const std::string& name, float& x, float& y, bool& ahead);

std::list<ConsoleObject*>& consoleObjects();

} // namespace extended
} // namespace hud
} // namespace hfe
} // namespace dice

#endif
#endif // MENU_HUDEXTENDED_HUDEXTENDED_H
