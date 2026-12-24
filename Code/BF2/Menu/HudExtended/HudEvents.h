// [CHOSEN, not recovered] docs/hud-extended.md. What happens in the game, by name: an animation, a sound or a calculation ("since(Hit)") can begin with it.
// No engine here: Code/Tests/hud_extended.cpp.
#ifndef MENU_HUDEXTENDED_HUDEVENTS_H
#define MENU_HUDEXTENDED_HUDEVENTS_H

#include <memory>
#include <string>
#include <vector>

namespace dice {
namespace hfe {
namespace hud {
namespace extended {

struct Event
{
    std::string name, about;
    bool        ofMod = false;
    double      last = -1.0;                // when it was; below 0: never
    unsigned    count = 0;                  // how often
};

class Events
{
public:
    Events();                               // with those of the game
    Event*                       find(const std::string& name);         // in any case of its letters; they stay where they are
    const Event*                 find(const std::string& name) const { return const_cast<Events*>(this)->find(name); }
    Event&                       make(const std::string& name);         // one of the mod, or the one that there is
    bool                         raise(const std::string& name, double now);
    void                         forget();                              // a new round
    const std::vector<std::unique_ptr<Event>>& all() const { return m_all; }

private:
    std::vector<std::unique_ptr<Event>> m_all;
};

} // namespace extended
} // namespace hud
} // namespace hfe
} // namespace dice

#endif // MENU_HUDEXTENDED_HUDEVENTS_H
