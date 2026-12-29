// [CHOSEN, not recovered] docs/orders.md. What the HUD tells and asks our wheel of the orders (Menu/Modern/ModernMenuOrdering.cpp). Null, as without our
// pages: the rose of the mod opens.
#ifndef MENU_OWNWHEEL_H
#define MENU_OWNWHEEL_H

namespace dice {
namespace hfe {
namespace io { class PlayerInput; }
namespace hud {

struct OwnWheel
{
    bool (*key)(bool down) = 0;             // the key of the rose of a squad, in every step. true: it is for our wheel
    void (*moves)(long x, long y) = 0;      // counts of the mouse since the picture before
    bool (*takes)(io::PlayerInput& input) = 0;          // true: it is open, and the mouse, the triggers and the numbers were for it

    // The radio (Menu/Modern/ModernMenuRadio.cpp).
    bool (*lists)() = 0;                    // true: a question to him is in our list, and needs no line of the chat
    bool (*answers)(bool yes) = 0;          // the keys of the game for yes and no. true: the message that our list shows has got it
    bool (*writes)() = 0;                   // true: he writes an order; the keyboard is for that alone, as with the chat

    void (*hears)(int message, int sender) = 0;         // the commander has said something on the radio: VoiceMessages::namesToIds

    bool  placed = false;                   // what a commander uses goes to x/z, and not to where he has clicked on the map of the game
    float x = 0.0f, z = 0.0f;
};

inline OwnWheel& ownWheel()
{
    static OwnWheel s_wheel;
    return s_wheel;
}

} // namespace hud
} // namespace hfe
} // namespace dice

#endif // MENU_OWNWHEEL_H
