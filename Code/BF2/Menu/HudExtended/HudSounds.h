// [CHOSEN, not recovered] docs/hud-extended.md, "Sounds". The sounds of a part of the HUD: when it comes, goes or changes, with an event, or for as long as something is
// true. They are those that the mod has declared with Sound.addSound; without a line of the mod there is none.
#ifndef MENU_HUDEXTENDED_HUDSOUNDS_H
#define MENU_HUDEXTENDED_HUDSOUNDS_H

#include "../../Core/BuildConfig.h"
#if !DEDICATED

#include "HudEvents.h"
#include "HudExpression.h"

#include <memory>
#include <vector>

namespace dice {
namespace hfe {
namespace hud {
namespace extended {

class Part;

struct PartSounds
{
    enum class When { Show, Hide, Change, On, While };
    struct One
    {
        When                        when = When::Show;
        std::string                 sound;
        const Event*                event = nullptr;
        unsigned                    seen = 0;
        std::unique_ptr<Expression> is;
        int                         voice = 0;              // of a While that is heard now
    };
    std::vector<One>            all;
    std::unique_ptr<Expression> volume, pitch, side;        // 1 1 0; side: -1 left, 1 right
    bool                        sideOfPlace = false;        // from where it is on the screen
    double                      gap = 0.05;
    int                         rank = 0;

    bool        known = false, was = false;
    std::string value;                                      // what it has shown last
};

void soundsOf(Part& part, PartSounds& sounds, bool seen);  // once a picture, after the HUD has been painted
void playFor(Part* part, const std::string& sound);         // a sound of an animation, as loud and from that side as its part says
void stepVoices();                                          // once a picture
void silence();                                             // all of them, when the HUD goes

} // namespace extended
} // namespace hud
} // namespace hfe
} // namespace dice

#endif
#endif // MENU_HUDEXTENDED_HUDSOUNDS_H
