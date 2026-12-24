// [CHOSEN, not recovered] docs/kits.md. What the spawn screen of the HUD leaves to our own page, which tells it before every picture
// (Menu/Modern/ModernMenuSpawning.cpp). All false, as without that page: the game goes its own way.
#ifndef MENU_OWNSPAWNPAGE_H
#define MENU_OWNSPAWNPAGE_H

namespace dice {
namespace hfe {
namespace hud {

struct OwnSpawnPage
{
    bool draws = false;                     // it stands in for the screen of the mod, which is not switched on then, not even for one picture
    bool covers = false;                    // one of our pages has the screen, and takes the key that opens the screens of the leaders
    bool hides = false;                     // the HUD is out of the picture on our account. It still goes from one mode to the next
    bool asks = false;                      // he says each time that he wants to come in: no place is asked for while he lives
    bool roams = false;                     // he looks around with the free camera, and wants no place either
    bool stays = false;                     // likewise, but he has only closed the page: the camera is left as it is
    void (*opens)() = 0;                    // the HUD goes to its spawn screen now: it is hidden before it is drawn once
    bool (*squads)() = 0;                   // it goes to one of its two screens of the squads. true: ours opens there instead, with the spawn screen
};

inline OwnSpawnPage& ownSpawnPage()
{
    static OwnSpawnPage s_page;
    return s_page;
}

} // namespace hud
} // namespace hfe
} // namespace dice

#endif // MENU_OWNSPAWNPAGE_H
