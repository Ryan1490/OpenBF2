// [CHOSEN, not recovered] See LampsEngine.h and docs/lamps.md.
#include "LampsEngine.h"

#include "FireLamps.h"
#include "LevelFaces.h"
#include "MoverShapes.h"
#include "ShotLamps.h"
#include "../Functions/FunctionEngine.h"
#include "../../Core/EventManager.h"
#include "../../RendMisc/LampViews.h"

namespace dice {
namespace hfe {
namespace lamps {

namespace {

class Answers final : public IEventListener
{
public:
    void handleEvent(EventCategory category, unsigned int id, EventNode*, void* data) override
    {
#if !DEDICATED
        if (category == static_cast<EventCategory>(5))
        {
            if (id == 13)                               // CEUnloadLevel
            {
                levelfaces::forget();
                movershapes::forget();
                shotsGone();
                firesGone();
            }
            return;
        }
#endif
        if (id == kLampsEvent && data)
        {
            LampsAsk& ask = *static_cast<LampsAsk*>(data);
            ask.answered = true;
            ask.many = ask.size == sizeof(LampsAsk) && functions::on(functions::LampsMany);
            ask.bounce = ask.size == sizeof(LampsAsk) && functions::on(functions::LampsBounce);
        }
#if !DEDICATED
        else if (id == kLevelFacesEvent && data)
        {
            LevelFacesAsk& ask = *static_cast<LevelFacesAsk*>(data);
            if (ask.size == sizeof(LevelFacesAsk))
                levelfaces::answer(ask);
        }
        else if (id == kLampShotsEvent && data && static_cast<LampShotsAsk*>(data)->size == sizeof(LampShotsAsk))
        {
            shots(*static_cast<LampShotsAsk*>(data));
            fires(*static_cast<LampShotsAsk*>(data));
        }
        else if (id == kLampMoversEvent && data && static_cast<LampMoversAsk*>(data)->size == sizeof(Mover))
            movershapes::answer(*static_cast<LampMoversAsk*>(data));
        else if (id == kMoverShapeEvent && data && static_cast<MoverShapeAsk*>(data)->size == sizeof(MoverShapeAsk))
            movershapes::answer(*static_cast<MoverShapeAsk*>(data));
#endif
    }
} s_answers;
bool s_listening = false;

} // namespace

void listen()
{
#if !DEDICATED
    if (!s_listening && eventManager)
        s_listening = eventManager->registerEventHandler(static_cast<EventCategory>(11), &s_answers, 0) && eventManager->registerEventHandler(static_cast<EventCategory>(5), &s_answers, 0);
#endif
}

} // namespace lamps
} // namespace hfe
} // namespace dice
