#pragma once
// [CHOSEN, not recovered] docs/command-assets.md. The assets of a mod in the game. The server has them from the templates, keeps what each side has used and lets fall what is asked for; the
// players are told what there is. A mod without these files has the original, and nobody is told anything.

#include "AssetBook.h"
#include "../../Math/Vec3.h"

#include <string>
#include <vector>

namespace dice {
namespace hfe {

namespace world { class IObjectTemplate; }

namespace command {

const unsigned int kBookBlock = 0x434D4442u;        // "CMDB", server to client: "v 1", then tellOf() of each one, a line for each

// ---- the server

const AssetBook& book();                            // of this level
// What the templates of the mod and then the files of the level say: AssetConsole.cpp, and ObjectTemplate.rcType. They are gone with the level.
void templateIs(const std::string& owner, const std::string& type);
void templateSays(const std::string& owner, const std::vector<std::string>& words);
void templatesGone();
void readBook();                                    // all of that, without what the match does without
void bookOfLevel();                                 // likewise, if another level has been loaded since
void readAgainAssets();                             // under way: anew, and everybody is told
void bookIsOld();                                   // a rule of the match has changed what there is: likewise, as soon as the server goes on
bool bookIsStale();
std::string bookText(int team);                             // of a kBookBlock; empty: there is nothing to tell
void usesAnew(double time);                         // a round begins: nobody has used anything
const AssetUse& useOf(int team, int asset);
double roundBegan();

// What a page has chosen for the next use of that side; whoever asks in another way has it as the mod has set it.
void choose(int team, const std::vector<int>& notches, int squad = 0, int heading = -1,          // squad: that it goes along with; heading: where it looks, -1: not said
            const std::vector<route::Place>& way = std::vector<route::Place>());                 // way: that it flies along
int  chosenHeading(int team);
const std::vector<route::Place>& chosenWay(int team);
int  bookStamp(int team);                               // another number when bookText() has something else to say to that side
const std::vector<int>& chosen(int team);
int chosenSquad(int team);
// How long what is begun now goes on.
float lasting(int team, int asset, const char* what, float original);
int   severalAtMost(int asset);                 // the highest notch of that dial; 1: it has none
int   several(int team, int asset);             // of the crates and the vehicles that fall at once: as its dial stands, else one
// It has just been used. Seconds until the next one: `running`, and what the mod has written or `original` after that.
float used(int team, int asset, float original, float running = 0.0f);
void bar(int team, int asset, float seconds);       // it could not be used there, and is not asked for again before that
// Seconds from the last use to the next, for what the game counts itself (crates, vehicles, guns).
float waitOf(int team, int asset, float original);

// One of the mod. 0: it is on its way, else why not. `player`: who commands, -1: nobody.
const char* begin(int team, const AssetSheet& sheet, const std::vector<int>& notches, const Vec3& at, int player);
void followFalling(double time);
// One shell from where something flies to where it aims, at so many metres a second. `player`: who has fired it, -1: nobody.
void shootFrom(const world::IObjectTemplate* made, const Vec3& from, const Vec3& to, float speed, int team, int player);

// Of the guns of a side: how many shells each of `guns` fires, 0: as many as it has; and where one of them is to fall, if the mod says how far apart.
int  salvoOf(int team, int guns, int own);            // how many shells of all the guns together the commander has asked for, 0: as they have it. own: of one gun
int  shellsOf(int gun, int guns, int salvo);          // of them those of one gun, the first ones having one more; none, and it keeps still
void aside(int team, int shell, int all, const Vec3& target, Vec3& place);

// ---- the client

const std::vector<AssetSheet>& sheets();            // empty: the five of the game as they are
unsigned int sheetsNumber();                        // another one each time
void bookReceived(const std::string& text);
void bookLeaves();

} // namespace command
} // namespace hfe
} // namespace dice
