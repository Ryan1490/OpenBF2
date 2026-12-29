// [CHOSEN, not recovered] docs/kits.md. What is seen behind the page of the spawn: the place that is chosen, a mate of the squad, and
// the way into one's own soldier. Only the view of this computer is another one. The camera of the player stays where the game has it,
// and with it what a server sends him: nothing is seen that was not there before.
#ifndef GAME_KITS_SPAWNCAMERA_H
#define GAME_KITS_SPAWNCAMERA_H

namespace dice {
namespace hfe {
struct Mat4;

namespace spawncamera {

struct Wish
{
    bool on = false;                        // our page has the screen
    int  group = 0;                         // of ISpawnGroup; 0: none, the level is seen as its maker wanted
    int  mate = -1;                         // the player over whose shoulder one looks; -1: nobody
    bool commands = false;                  // he lives, and looks through that mate from the page of the commander
    bool enters = true;                     // the view goes into the soldier
    bool still = false;                     // the player wants no movement
    float dies = 0.0f;                      // seconds in which he sees himself from above once he is dead; 0: the game's own view of it
    int  killer = -1;                       // the player who has killed him and is looked at (docs/combat.md); -1: not now
};

// docs/commander.md: the level from straight above, without perspective, behind the map of the commander. Metres; `wide` and `high`: of the whole picture.
struct Sky { bool on = false; float x = 0.0f, z = 0.0f, wide = 0.0f, high = 0.0f, above = 160.0f; };
void sky(const Sky& now);
bool looksDown(float& wide, float& high, float& depth);        // by BF2Render: the picture is one of those

// docs/command-assets.md, "What flies about a place and shoots": the level from there, as whoever aims its guns sees it. `field`: the height of the picture, radians.
struct Ship { bool on = false; float x = 0.0f, y = 0.0f, z = 0.0f, toX = 0.0f, toY = 0.0f, toZ = 0.0f, field = 0.2f; };
void ship(const Ship& now);
bool fromShip(float& depth);                // by BF2Render: the picture is one of those, and so many metres deep

void wish(const Wish& now);                 // once for each picture, while the page is there and when it goes

// The next picture is of another place, which the view cannot glide to: what is on the screen is kept and laid over it. leap() says that
// this has been done.
bool leaps();
void leap();

void aim(Mat4& camera, double seconds);     // by BF2Render, before it sets the view
float field(float now);                     // the height of the picture, radians: narrower while somebody is looked at so, wide through the camera of a mate
int   mate();                               // through whose camera one looks now; -1: nobody's
bool watches();                             // Wish::killer is seen now; the server may not have shown him yet
bool takes();                               // the picture is one of ours: of the page, of a mate, of the killer or from above
bool still();                               // Wish::still
// openbf2.kits.enterSeconds: how long the way into the soldier takes, 0.2 to 20.
float enterSeconds();
void setEnterSeconds(float seconds);
float groundAt(float x, float z);           // or the deck of a ship there
bool outside();                             // on the way in: one's own soldier is drawn as the others are
bool hearsBelow(Mat4& ear);                 // while the level is seen from above: the place where that is heard
bool handsAway();                           // a page shows a thing where he sees his hands
void levelEnds();

} // namespace spawncamera
} // namespace hfe
} // namespace dice

#endif // GAME_KITS_SPAWNCAMERA_H
