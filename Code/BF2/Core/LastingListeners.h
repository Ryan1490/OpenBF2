// [CHOSEN, not recovered] Listeners of modules that begin with the first picture and go on until the program ends. EventManager::~EventManager stops the game with an error
// for each one that is still there: BF2Engine::shutdown takes them all off before that. A game that is closed from its menu never comes there (BF2::handleMessages, exit),
// one that was started with a level or a server does.
#ifndef CORE_LASTINGLISTENERS_H
#define CORE_LASTINGLISTENERS_H

#include "EventManager.h"

#include <cstddef>
#include <vector>

namespace dice {
namespace hfe {

namespace lasting {

struct One
{
    EventCategory   category;
    IEventListener* listener;
    bool*           listens;
};

inline std::vector<One>& all()
{
    static std::vector<One> s_all;
    return s_all;
}

// `listens`: the module's own mark that it does, false until then. It is false again once the engine has gone down.
inline bool listen(int category, IEventListener& listener, bool& listens)
{
    for (std::size_t i = 0; !listens && i < all().size(); ++i)
        if (all()[i].listener == &listener && all()[i].category == static_cast<EventCategory>(category))
            listens = true;                 // its module has begun anew with a level, and its mark with it
    if (!listens && eventManager && eventManager->registerEventHandler(static_cast<EventCategory>(category), &listener, 0))
    {
        listens = true;
        const One one = { static_cast<EventCategory>(category), &listener, &listens };
        all().push_back(one);
    }
    return listens;
}

inline void leave()
{
    for (std::size_t i = all().size(); i-- > 0;)
    {
        if (eventManager)
            eventManager->unregisterEventHandler(all()[i].category, all()[i].listener);
        *all()[i].listens = false;
    }
    all().clear();
}

} // namespace lasting
} // namespace hfe
} // namespace dice

#endif // CORE_LASTINGLISTENERS_H
