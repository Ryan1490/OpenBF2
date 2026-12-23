// [CHOSEN, not recovered] docs/maps.md. The pictures of the maps on the loading page: what the player wants of them
// (openbf2.maps.*), and those that the game takes itself, once for each level, when a match on this computer begins. They go
// to the level: Levels/<level>/Info/loadBackground1.jpg to 4, and its minimap, ingameMap.dds. One that somebody else made is
// never written over.
#ifndef GAME_MAPPICTURES_H
#define GAME_MAPPICTURES_H

#include "MapViews.h"

#include <string>

namespace dice {
namespace hfe {
struct Mat4;

namespace mappictures {

bool wanted();                  // on the loading page; without them it has a drawn ground, which takes no memory
void want(bool on);
bool automatic();               // taken when a level has none
void setAutomatic(bool on);
bool minimapAutomatic();        // the same for its minimap
void setMinimapAutomatic(bool on);

// openbf2.maps.exportCards: the folder that gets a picture of the map card of every layout of every level, empty for none.
std::string cardsFolder();
void askForCards(const std::string& folder);

// A level is loaded for a match on this computer. `folder` is that of the level, "mods/bf2/Levels/Dalian_plant". needed(): is
// there anything to make for it? begin() is true when pictures are going to be taken: until taking() answers false the loading
// page stays, and the game is drawn below it from other places, without its interface.
bool needed(const std::string& level, const std::string& folder);
std::string placeOf(const std::string& level, const std::string& folder);      // where they are, with a "/" at its end
bool begin(const std::string& level, const std::string& folder);
bool taking();
void aim(Mat4& camera);         // the camera of this frame
// It looks straight down, without perspective: what a picture of this many pixels shows, in metres. False: like any other frame.
bool looksDown(float pixelsWide, float pixelsHigh, float& width, float& height, float& depth);
// The fog of the level is taken out of the picture, or is there again. For whatever is drawn with kProjectionFromAfar: the shaders of the game
// have the fog of a point from its w, and there that is ten kilometres.
void clearFog(bool clear);
// The frame is drawn, `height` pixels tall, and no page yet. `save` and `read` are those of RendMisc/OverlayFrame.h.
void take(bool (*save)(const char* file, int widest), bool (*read)(int side, unsigned* points), int height);
int  done();                    // pictures so far
int  total();
float minimapPart();            // 0 to 1 while the minimap is made, negative otherwise
float allParts();               // 0 to 1, of the pictures and the minimap together
double secondsLeft();

// What a line of the level that is loaded meets: its ground, water and buildings, no soldiers or vehicles. See mapviews::Eye.
mapviews::Met sight(const mapviews::Point& from, const mapviews::Point& direction, float reach);

} // namespace mappictures
} // namespace hfe
} // namespace dice

#endif // GAME_MAPPICTURES_H
