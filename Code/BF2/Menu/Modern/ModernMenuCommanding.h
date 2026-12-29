// [CHOSEN, not recovered] docs/commander.md. What the page of the commander shows and does, on the engine's side: his squads and what they are at, what they
// want of him, what he can use and in which state his installations are; for everybody else of his side, who commands. It goes through the orders, the
// requests and the assets of the game, so any server understands it; one with our bots tells more (Game/Command/CommandLink.h).
#ifndef MENU_MODERN_COMMANDING_H
#define MENU_MODERN_COMMANDING_H

#include "ModernMenuGame.h"
#include "ModernMenuSpawning.h"
#include "../../RendMisc/ShownThing.h"

namespace dice {
namespace hfe {
namespace modern {
namespace commanding {

bool offered();                                 // the mod has not taken the page away
bool replaces();                                // it stands in for the screen of the commander that the mod has
bool open();                                    // it has the screen: pageOf
std::string keyMeant(const std::string& deed);  // "attack": the key of it on his page as long as he has not chosen another one
void leadersKey();                              // the key that opens the screens of the leaders, while one of our pages is there: to his page, or away from it
void turnTo(int page);                          // 3: this one
// Whom a press there means, as the picture or the map shows him: 0 nobody, else 1 on foot, 2 in or on something. `tells`: his side is told of him, with the sign of what he is.
int spots(double x, double z, double within, double& atX, double& atZ, bool tells);
bool cameraBroken();                            // he whose camera shows the picture has just been killed
void holds(int number);                         // CommandAsset::number: he sets it or aims with it, and the AI leaves it alone; below 0: nothing
void frame(bool there, bool maps, bool moves);  // once for each picture; there: his page has the screen, maps: one with a map; moves: his pointer does
std::vector<modernmenu::CardPerson> enemies(const spawning::Help& help);        // that the map of the game shows him now
const int kGameDrone = -1, kMapBeam = -2;       // of CardRing::zone: the drone of the game over one place; the beam that every other radar has on the map of the game
bool beamAt(int zone, double& degrees);         // where the beam of a CardRing::zone points now, clockwise from the top
bool swingAt(int zone, double& degrees);        // of a cone: how far from its middle
bool pulseAt(int zone, double& way, double& rest);      // of pulses: contacts::pulse
double seenAlpha(unsigned int thing);           // how much of the mark is left that the map of the game has on it
bool scanLine(modernmenu::ScanShow& now);       // where the line of a scan stands now: that of the server, or that of the game
std::vector<modernmenu::CardPerson> falls(const spawning::Help& help);      // likewise, what comes out of the sky for his side
modernmenu::CommandScreen screen(const std::shared_ptr<const modernmenu::MapCard>& card, const spawning::Help& help);
std::vector<modernmenu::CommandAsset> explained(const spawning::Help& help);        // what his side has, for whoever is told nothing of how it stands: of the help

const char* kindCalled(int kind);               // an asset of the mod by what it does: "jam", "land" ...
bool usedLately(const std::string& what);       // that asset of the game, by the commander
std::vector<modernmenu::SquadMeans> meansNow(const spawning::Help& help);        // for a leader: what his commander has, and what has become of what he has asked for
void airNow(std::vector<modernmenu::CardRing>& rings);          // drones, jammers and drops, as far as he may know of them
bool then(const std::vector<int>& squads, bool holds, double x, double z);            // after what they do now
bool order(const std::vector<int>& squads, int deed, double x, double z);           // orders::Deed; to hold and to regroup need no place. False: nobody has got it
// CommandAsset::number; of its dials; along with that squad; where it looks; the way that it flies along
void ridesNow(std::vector<modernmenu::CommandRide>& rides, const spawning::Help& help);
void pick(const std::string& vehicle);              // for the next use(): docs/command-assets.md, "Vehicles"
void use(int asset, double x, double z, const std::vector<int>& notches, int squad = 0, int heading = -1,
         const std::vector<std::pair<double, double>>& way = std::vector<std::pair<double, double>>());
void mark(const std::string& what, double x, double z);         // "tank" of menu.marks: what the commander has seen there, for his side
std::string signOf(const std::string& what, const spawning::Help& help);
void say(const std::string& what, const std::vector<int>& squads);
void answer(const std::string& ask, bool yes);  // CommandAsk::key
void wished(const std::string& what, const std::vector<int>& notches);          // of a leader: how his squad would like to have it
void advise(int number, bool yes);
void repair(int post);                          // the bots see to this one first
void post(bool takes);                          // he asks for the post, or gives it back
void vote();                                    // against who has it
bool ship(bool on);                             // the picture from what flies for him; for each picture. false: nothing does that he aims
void sky(bool on, double x, double z, double wide, double high);        // the level from above, behind the map
void levelEnds();
bool pointAt(double across, double down, double& x, double& z);
Backdrop feedNow();                             // docs/cameras.md: what a camera makes of the picture, that of a mate or that from above

} // namespace commanding
} // namespace modern
} // namespace hfe
} // namespace dice

#endif // MENU_MODERN_COMMANDING_H
