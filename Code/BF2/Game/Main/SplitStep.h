// [CHOSEN, not recovered] docs/split-step.md: in a local game, one simulation step spread over the frames around its hour.
// Client image only.

#ifndef GAME_MAIN_SPLITSTEP_H
#define GAME_MAIN_SPLITSTEP_H

#include "StepSchedule.h"
#include "../../Core/WeakPtr.h"
#include "../../Math/Mat4.h"
#include "../../Math/Vec3.h"

#include <vector>

namespace dice {
namespace hfe {

class GameServer;
class TickCalculator;
namespace world { class IObject; class IPlayer; }

/// Runs the parts of GameServer's step from BF2Engine::mainLoop. Anything but ordinary play in a local game, or
/// "game.splitStep 0", leaves the step whole, as shipped.
class SplitStep
{
public:
    static SplitStep& instance();

    /// The setting, 1 unless BF2_SPLIT_STEP says otherwise. A change takes effect at the next step.
    static bool isEnabled();
    static void setEnabled(bool enabled);

    /// Runs the parts whose turn it is. Call at the head of a frame, before it reads the simulation clock.
    /// @param sinceReading Seconds since the clock was last read.
    void beforeFrame(const TickCalculator& ticks, double sinceReading);

    /// Call once the clock is read. Ends the step under way if another is due, and brings the next one
    /// forward when its rules changed what the player sees.
    /// @return The number of steps to run in this frame.
    int stepsDue(int steps, TickCalculator& ticks);

    /// Runs the steps due. One step alone moves the world here and leaves its collisions to the next frame.
    /// @return What IGame::update returned for whole steps, else true.
    bool update(int steps, float dt);

    /// True between the moment the world moves and the end of the step.
    bool isUnderWay() const;

    /// True outside the parts, from the rules of a step to its collisions. A soldier's pose made for such a frame must
    /// not stand for the one the step makes to test shots against him.
    static bool isDrawingBeforeCollisions();

    /// Call before a frame moves a fallen soldier along with his rag doll. The next part finds him where the last left him.
    static void keepPlace(world::IObject& body);

    /// Bracket the drawing of a frame. Between the movement of a step and its collisions, the objects in view are
    /// drawn where the last collisions would put them: a soldier on foot sinks a little before the ground pushes back.
    /// Wheels are drawn where the last step left them on their vehicle.
    void beforeDrawing();
    /// @param fraction Where between two steps the frame was drawn.
    void afterDrawing(float fraction);

    /// Ends the step under way. Call before anything that expects the world as a whole step leaves it.
    static void finish();

private:
    SplitStep();
    SplitStep(const SplitStep&);
    SplitStep& operator=(const SplitStep&);

    struct Seat                 // where a player was before the rules
    {
        world::IPlayer* player;
        world::IObject* vehicle;    // to compare only: the rules may have destroyed it
        Vec3            place;
        bool            alive;
    };
    struct Body                 // a fallen soldier, and where the last part left him
    {
        WeakPtr<world::IObject> object;
        Mat4 place;
    };
    struct Pushed               // an object in view
    {
        WeakPtr<world::IObject> object;
        Vec3 before;
        Vec3 push;              // how far the last collisions moved it
        Vec3 lasting;           // what of it will come back: a contact goes on, a shock does not
        Mat4 transform;         // the real one, while the object is drawn elsewhere
        bool drawnElsewhere;
    };
    struct Wheel                // a wheel that waits at the end of its suspension for its collisions
    {
        WeakPtr<world::IObject> object;
        Mat4 last;              // where the last step left it on its vehicle
        Mat4 transform;         // the real one, while the wheel is drawn there
    };

    bool canSplit(const GameServer& server) const;
    bool updateWhole(int steps, float dt);
    void findInView();
    void putBodiesBack();
    static void keepWheel(world::IObject& wheel);
    void runRules(GameServer& server);
    void runCollisions(GameServer& server);
    void measurePushes();
    void runServices(GameServer& server);
    bool seatsChangedInSight() const;

    StepSchedule        m_schedule;
    double              m_lastHead;     // wall clock at the head of the last frame; negative before the first
    bool                m_wholeFrame;   // this frame carried a whole step
    bool                m_followAtOnce; // the rest of the step must not wait for its hour
    bool                m_whole;        // the step due now must not be left in parts
    bool                m_wheelsMoved;  // for the frame being drawn
    std::vector<Seat>   m_seats;
    std::vector<Body>   m_bodies;
    std::vector<Pushed> m_pushed;
    std::vector<Pushed> m_pushedBefore;     // by the collisions of the step before
    std::vector<Wheel>  m_wheels;
    std::vector<world::IObject*> m_inView;
};

} // namespace hfe
} // namespace dice

#endif
