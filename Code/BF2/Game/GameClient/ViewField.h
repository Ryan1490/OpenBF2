// [CHOSEN, not recovered] Not in Battlefield 2 1.50: a narrower view than the one that the mod gives, for each thing that one is in, and how
// the free camera of the dead moves. docs/controls.md
//
// The mod's own field is the widest there is, and what a weapon magnifies stays as it is: nobody sees more than the mod lets him.
#ifndef GAME_GAMECLIENT_VIEWFIELD_H
#define GAME_GAMECLIENT_VIEWFIELD_H

namespace dice {
namespace hfe {

namespace world { class IPlayer; }

namespace viewfield {

enum Place { OnFoot, OnLand, AtSea, InPlane, InHelicopter, FreeCamera, PlaceCount };

const float kNarrowest = 0.6f;              // of the mod's

float share(Place place);                   // of the mod's field, kNarrowest to 1
void  setShare(Place place, float value);

// `now` is what is seen, `whole` what the camera shows without a magnification.
inline float narrowed(float now, float whole, float part)
{
    const float most = whole * part;
    return part < 1.0f && whole > 0.0f && now > most ? most : now;
}

float seen(world::IPlayer& player, float now);          // by BF2Render, for the player of this computer

// The free camera flies at a normal pace, at a tenth of it or at ten times it, by the keys that a server is told of. Another pace is made of
// these and of how far the stick is pushed, so that every server moves its own copy of the camera alike.
struct Flight { bool fast; float part; };
inline Flight flight(float pace, bool slowKey, bool fastKey, bool climbs)
{
    Flight now = { false, 1.0f };
    if (slowKey || fastKey)
        return now;                         // he presses one of them: that pace, whole
    now.fast = pace > 1.0f && !climbs;      // up and down there are only keys, no stick: ten times would be too much
    now.part = now.fast ? pace / 10.0f : pace < 1.0f ? pace : 1.0f;
    return now;
}

float pace();                               // 1: that of the game
void  setPace(float value);
float look();                               // of the mouse, 1: that of the game
void  setLook(float value);

// While he flies, docs/controls.md, "The free camera". Another flight begins as he has set it in the options.
void  roll(int notches);                    // the wheel: a quarter faster or slower for each
float flown();                              // pace() and what he has rolled
void  closer(bool held, int notches);       // the button to aim: a narrower picture, and the wheel says how narrow
float zoomed();                             // 1: as wide as ever
void  glide(bool on);                       // the camera starts and stops softly
bool  glides();
void  begins();

} // namespace viewfield
} // namespace hfe
} // namespace dice

#endif // GAME_GAMECLIENT_VIEWFIELD_H
