// [CHOSEN, not recovered] Retail fix "A question of the HUD that runs out while another takes its place" (docs/retail-fixes.md).
#ifndef MENU_HUDQUESTIONWALK_H
#define MENU_HUDQUESTIONWALK_H

#include <algorithm>
#include <vector>

namespace dice {
namespace hfe {
namespace hud {

// Each question that is there now and still there when its turn comes. What is done with one may take others away, or put a new list in the place of this one: a copy
// is read. The questions themselves are never given back (HudQuestionManager.h).
template <class Question, class Does> void eachQuestion(const std::vector<Question*>& live, Does does)
{
    const std::vector<Question*> now(live);
    for (typename std::vector<Question*>::const_iterator it = now.begin(); it != now.end(); ++it)
        if (*it && std::find(live.begin(), live.end(), *it) != live.end())
            does(*it);
}

} // namespace hud
} // namespace hfe
} // namespace dice

#endif // MENU_HUDQUESTIONWALK_H
