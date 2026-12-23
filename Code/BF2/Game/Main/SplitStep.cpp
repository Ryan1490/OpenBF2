// [CHOSEN, not recovered] docs/split-step.md: in a local game, one simulation step spread over the frames around its hour.

#include "../../Core/BuildConfig.h"

#if !DEDICATED

#include "SplitStep.h"

#include "BF2ClientSeams.h"
#include "BF2Console.h"
#include "BF2Engine.h"
#include "Demo.h"
#include "SplitStepTrace.h"
#include "../DemoRecorder/DemoRecorder.h"
#include "../GameServer/GameServer.h"
#include "../IGame.h"
#include "../IGameLogic.h"
#include "../Objects/IObject.h"
#include "../Objects/IPlayer.h"
#include "../Python/PythonHost.h"
#include "../../Core/FrameClock.h"      // [CHOSEN] BF2_FRAME_LOG (measurement)
#include "../../Core/Ids.h"
#include "../../Core/System.h"
#include "../../IO/TickCalculator.h"
#include "../../Math/Frustum.h"
#include "../../Physics/PhysicsSpring.h"
#include "../../RendMisc/IRenderView.h"
#include "../../Scene/Object/ObjectManager.h"
#include "../../Scene/Object/GridSearch.h"
#include "../../Scene/Object/ObjectPredicator.h"
#include "../../Scene/Object/PlayerManager.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <cstring>

namespace dice {
namespace hfe {

extern BF2Engine* bf2Engine;

namespace {

const float kStep = 1.0f / 30.0f;       // what BF2Engine::mainLoop hands to IGame::update
const int   kRoundRunning = 3;          // begin-round state of a round in play, as in PythonHost

bool enabledAtStart()
{
    const char* const value = std::getenv("BF2_SPLIT_STEP");
    return !value || !*value || std::atoi(value) != 0;
}

bool s_enabled = enabledAtStart();

GameServer* localServer()
{
    if (!game)
        return 0;
    IGameServer* const server = static_cast<IGameServer*>(game->queryInterface(IID_IGameServer));
    return static_cast<GameServer*>(server);
}

const Frustum* viewFrustum()
{
    BF2Render* const render = bf2Engine->getBF2Render();
    dx9rend::IRenderView* const view = render ? static_cast<dx9rend::IRenderView*>(render->getRenderView()) : 0;
    return view ? view->getFrustumPtr() : 0;
}

} // namespace

SplitStep& SplitStep::instance()
{
    static SplitStep splitStep;
    return splitStep;
}

bool SplitStep::isEnabled()
{
    return s_enabled;
}

void SplitStep::setEnabled(bool enabled)
{
    s_enabled = enabled;
}

SplitStep::SplitStep()
    : m_schedule()
    , m_lastHead(-1.0)
    , m_wholeFrame(false)
    , m_followAtOnce(false)
    , m_whole(false)
    , m_wheelsMoved(false)
{
}

// Only a round in play: level changes and round restarts happen in whole steps.
bool SplitStep::canSplit(const GameServer& server) const
{
    const BF2Engine& engine = *bf2Engine;
    if (!s_enabled || !m_schedule.isFastEnough() || !engine.byte52)
        return false;
    if (menuLogic || engine.getMenuActive() || engine.isMoviePlaying() || engine.bf2Console->getConsoleActive())
        return false;
    if (SplitStepTrace* const trace = SplitStepTrace::instance())
        if (trace->wantsWhole())
            return false;
    if (g_system->getSimulationRate() != 100 || !engine.demo->allowLockFps() || !engine.demo->allowRendering()
        || (engine.demo->recorder() && engine.demo->recorder()->isOpenForPlayback()))
        return false;
    return !isDedicated() && gameLogic && gameLogic->isLevelLoaded() && gameLogic->getGameStatus() == GameStatus_Playing
        && static_cast<int>(gameLogic->getBeginRoundState()) == kRoundRunning && server.isPlayedAlone();
}

bool SplitStep::isUnderWay() const
{
    const GameServer* const server = localServer();
    return server && (server->m_stepPart == GameServer::StepMoved || server->m_stepPart == GameServer::StepCollided);
}

bool SplitStep::isDrawingBeforeCollisions()
{
    const GameServer* const server = localServer();
    return server && !server->m_stepRunning
        && (server->m_stepPart == GameServer::StepRulesDone || server->m_stepPart == GameServer::StepMoved);
}

void SplitStep::keepPlace(world::IObject& body)
{
    if (!isDrawingBeforeCollisions())
        return;
    std::vector<Body>& bodies = instance().m_bodies;
    for (std::size_t i = 0; i < bodies.size(); ++i)
        if (bodies[i].object.get() == &body)
            return;
    const Body kept = { body.getWeakPtr(), body.getAbsoluteTransformation() };
    bodies.push_back(kept);
}

void SplitStep::putBodiesBack()
{
    for (std::size_t i = 0; i < m_bodies.size(); ++i)
        if (world::IObject* const body = m_bodies[i].object.get())
            if (std::memcmp(&body->getAbsoluteTransformation(), &m_bodies[i].place, sizeof(Mat4)) != 0)
                body->setAbsoluteTransformation(m_bodies[i].place);
    m_bodies.clear();
}

void SplitStep::beforeFrame(const TickCalculator& ticks, double sinceReading)
{
    const double now = g_system->getWallClockTime();
    if (m_lastHead >= 0.0 && !m_wholeFrame)
        m_schedule.frame(now - m_lastHead);
    m_lastHead = now;
    m_wholeFrame = false;
    if (SplitStepTrace* const trace = SplitStepTrace::instance())
        trace->frame(now);

    GameServer* const server = localServer();
    if (!server)
        return;
    if (!canSplit(*server))
    {
        finish();
        return;
    }

    int waiting = server->areRulesDone() ? 0 : StepSchedule::Rules;
    if (server->m_stepPart == GameServer::StepMoved)
        waiting |= StepSchedule::Collisions | StepSchedule::Services;
    else if (server->m_stepPart == GameServer::StepCollided)
        waiting |= StepSchedule::Services;

    const double hour = ticks.time + ticks.tickLength;
    const int parts = m_schedule.partsNow(waiting, hour - g_system->getExactTime() - sinceReading);
    if (parts & StepSchedule::Collisions)
        runCollisions(*server);
    if (parts & StepSchedule::Services)
        runServices(*server);
    if ((parts & StepSchedule::Rules) && localServer() == server && canSplit(*server))  // a script may end the round
        runRules(*server);
}

int SplitStep::stepsDue(int steps, TickCalculator& ticks)
{
    SplitStepTrace* const trace = SplitStepTrace::instance();
    if (trace && (steps > 0 || m_followAtOnce))
    {
        const GameServer* const server = localServer();
        trace->step(g_system->getWallClockTime(), steps, server && server->areRulesDone());
    }
    if (steps > 0)
        finish();
    else if (m_followAtOnce)
        steps = ticks.takeNext();
    m_whole = m_followAtOnce;
    m_followAtOnce = false;
    return steps;
}

bool SplitStep::update(int steps, float dt)
{
    GameServer* const server = localServer();
    const bool whole = m_whole;
    m_whole = false;
    putBodiesBack();
    if (!server || whole || steps != 1 || !canSplit(*server))
        return updateWhole(steps, dt);
    if (!server->areRulesDone())
    {
        runRules(*server);
        if (m_followAtOnce)
        {
            m_followAtOnce = false;
            return updateWhole(steps, dt);                      // goes on from the rules
        }
    }
    {
        SplitStepTrace::Scope trace(SplitStepTrace::World);
        const SplitStepTrace* const asked = SplitStepTrace::instance();
        m_wheels.clear();
        world::PhysicsSpring::s_beforeSeating = asked && asked->leavesWheels() ? 0 : &SplitStep::keepWheel;
        server->updateWorld(kStep);
        world::PhysicsSpring::s_beforeSeating = 0;
    }
    if (!canSplit(*server))
    {
        server->completeStep(kStep);
        m_wholeFrame = true;
        m_pushed.clear();
    }
    return true;
}

// The world takes every wheel that is awake to the end of its suspension. The collisions push it back up from there, and
// give the wheel of a tracked vehicle the rest of its turn.
void SplitStep::keepWheel(world::IObject& wheel)
{
    const Mat4& last = wheel.getRelativeTransformation();
    const Wheel kept = { wheel.getWeakPtr(), last, last };
    instance().m_wheels.push_back(kept);
}

bool SplitStep::updateWhole(int steps, float dt)
{
    SplitStepTrace::Scope trace(SplitStepTrace::Whole);
    m_wholeFrame = true;
    m_pushed.clear();
    return game->update(steps, dt);
}

// A soldier that appears, dies or changes seat in view of the player must be drawn as a whole step leaves it.
void SplitStep::runRules(GameServer& server)
{
    frameclock::Scope clock(frameclock::Tick);              // [CHOSEN] measurement
    SplitStepTrace::Scope trace(SplitStepTrace::Rules);
    m_seats.clear();
    const std::list<world::IPlayer*>& players = world::playerManager->getPlayers();
    for (std::list<world::IPlayer*>::const_iterator it = players.begin(); it != players.end(); ++it)
    {
        Seat seat = { *it, (*it)->getVehicle(), Vec3(), (*it)->getIsAlive() };
        if (seat.vehicle)
            seat.place = seat.vehicle->getAbsolutePosition();
        m_seats.push_back(seat);
    }
    const int tick = WorldPref::getTickCount();
    server.updateRules(kStep);
    m_followAtOnce = !canSplit(server) || server.m_stepTick != tick + 1 || seatsChangedInSight();
}

bool SplitStep::seatsChangedInSight() const
{
    const std::list<world::IPlayer*>& players = world::playerManager->getPlayers();
    if (players.size() != m_seats.size())
        return true;
    const Frustum* const frustum = viewFrustum();
    std::vector<Seat>::const_iterator seat = m_seats.begin();
    for (std::list<world::IPlayer*>::const_iterator it = players.begin(); it != players.end(); ++it, ++seat)
    {
        world::IPlayer* const player = *it;
        if (player != seat->player)
            return true;
        world::IObject* const vehicle = player->getVehicle();
        if (vehicle == seat->vehicle && player->getIsAlive() == seat->alive)
            continue;
        if (player == world::playerManager->getLocalHumanPlayer() || !frustum
            || (seat->vehicle && frustum->inside(seat->place, 5.0f))
            || (vehicle && frustum->inside(vehicle->getAbsolutePosition(), 5.0f)))
            return true;
    }
    return false;
}

// The objects BF2FrameInterpolator draws between two steps. What carries the player comes last, if it was not in view.
void SplitStep::findInView()
{
    m_inView.clear();
    if (const Frustum* const frustum = viewFrustum())
    {
        world::ObjectFlagPredicator predicator(world::IObject::OFIsVisible | world::IObject::OFHasMobilePhysics
                                               | world::IObject::OFIsRootParent);
        world::gridsearch::moving(*frustum, m_inView, predicator);
    }
    world::IPlayer* const player = world::playerManager->getLocalHumanPlayer();
    world::IObject* const vehicle = player ? player->getVehicle() : 0;
    world::IObject* const root = vehicle ? world::getRootParent(vehicle) : 0;
    if (root && std::find(m_inView.begin(), m_inView.end(), root) == m_inView.end())
        m_inView.push_back(root);
}

namespace {
// A contact that goes on pushes about as much at every step. Whatever exceeds the push before by more than 2 cm is a shock.
float lastingPart(float last, float before)
{
    const float most = (last * before > 0.0f ? std::fabs(before) : 0.0f) + 0.02f;
    return last > most ? most : last < -most ? -most : last;
}
}

void SplitStep::runCollisions(GameServer& server)
{
    putBodiesBack();
    m_pushedBefore.swap(m_pushed);
    m_pushed.clear();
    findInView();
    for (std::size_t i = 0; i < m_inView.size(); ++i)
    {
        Pushed pushed;
        pushed.object = m_inView[i]->getWeakPtr();
        pushed.before = m_inView[i]->getAbsolutePosition();
        pushed.drawnElsewhere = false;
        m_pushed.push_back(pushed);
    }

    {
        frameclock::Scope clock(frameclock::Tick);              // [CHOSEN] measurement
        SplitStepTrace::Scope trace(SplitStepTrace::Collisions);
        server.updateCollisions(kStep);
    }
    measurePushes();
}

void SplitStep::measurePushes()
{
    std::size_t kept = 0;
    for (std::size_t i = 0; i < m_pushed.size(); ++i)
    {
        Pushed& pushed = m_pushed[i];
        world::IObject* const object = pushed.object.get();
        if (!object)
            continue;
        const Vec3& after = object->getAbsolutePosition();
        pushed.push.x = after.x - pushed.before.x;
        pushed.push.y = after.y - pushed.before.y;
        pushed.push.z = after.z - pushed.before.z;
        const float squared = pushed.push.x * pushed.push.x + pushed.push.y * pushed.push.y + pushed.push.z * pushed.push.z;
        if (squared <= 1.0e-8f)                                 // a tenth of a millimetre: nothing to see
            continue;
        Vec3 before = Vec3();
        for (std::size_t j = 0; j < m_pushedBefore.size(); ++j)
            if (m_pushedBefore[j].object.get() == object)
            {
                before = m_pushedBefore[j].push;
                break;
            }
        pushed.lasting.x = lastingPart(pushed.push.x, before.x);
        pushed.lasting.y = lastingPart(pushed.push.y, before.y);
        pushed.lasting.z = lastingPart(pushed.push.z, before.z);
        m_pushed[kept++] = pushed;
    }
    m_pushed.resize(kept);
}

void SplitStep::runServices(GameServer& server)
{
    frameclock::Scope clock(frameclock::Tick);              // [CHOSEN] measurement
    SplitStepTrace::Scope trace(SplitStepTrace::Services);
    server.updateServices(kStep);
    if (python::pythonHost()->isInitialized())                  // the scripts follow the step, as in mainLoop
        python::pythonHost()->update();
}

void SplitStep::finish()
{
    GameServer* const server = localServer();
    if (!server || server->m_stepRunning)
        return;
    if (server->m_stepPart == GameServer::StepMoved)
        instance().runCollisions(*server);
    if (server->m_stepPart == GameServer::StepCollided)
        instance().runServices(*server);
}

void SplitStep::beforeDrawing()
{
    const GameServer* const server = localServer();
    if (!server || server->m_stepPart != GameServer::StepMoved)
        return;
    SplitStepTrace* const trace = SplitStepTrace::instance();
    if (trace)
    {
        findInView();
        trace->drawing(m_inView);
    }
    for (std::size_t i = 0; i < m_pushed.size(); ++i)
    {
        Pushed& pushed = m_pushed[i];
        world::IObject* const object = pushed.object.get();
        if (!object || object->getParent())
            continue;
        pushed.transform = object->getAbsoluteTransformation();
        Mat4 drawn = pushed.transform;
        drawn.m[12] += pushed.lasting.x;
        drawn.m[13] += pushed.lasting.y;
        drawn.m[14] += pushed.lasting.z;
        object->setAbsoluteTransformation(drawn);
        pushed.drawnElsewhere = true;
    }
    m_wheelsMoved = !m_wheels.empty();
    if (m_wheelsMoved)
    {
        SplitStepTrace::Scope time(SplitStepTrace::Wheels);
        for (std::size_t i = 0; i < m_wheels.size(); ++i)
            if (world::IObject* const object = m_wheels[i].object.get())
            {
                m_wheels[i].transform = object->getRelativeTransformation();
                object->setRelativeTransformation(m_wheels[i].last);
            }
    }
    if (trace)
        trace->corrected();
}

void SplitStep::afterDrawing(float fraction)
{
    if (SplitStepTrace* const trace = SplitStepTrace::instance())
    {
        const GameServer* const server = localServer();
        trace->drawn(fraction);
        trace->wheels(server && server->m_stepPart == GameServer::StepMoved);
    }
    for (std::size_t i = 0; i < m_pushed.size(); ++i)
    {
        Pushed& pushed = m_pushed[i];
        if (!pushed.drawnElsewhere)
            continue;
        pushed.drawnElsewhere = false;
        if (world::IObject* const object = pushed.object.get())
            object->setAbsoluteTransformation(pushed.transform);
    }
    if (m_wheelsMoved)
    {
        SplitStepTrace::Scope time(SplitStepTrace::Wheels);
        m_wheelsMoved = false;
        for (std::size_t i = 0; i < m_wheels.size(); ++i)
            if (world::IObject* const object = m_wheels[i].object.get())
                object->setRelativeTransformation(m_wheels[i].transform);
    }
}

} // namespace hfe
} // namespace dice

#endif // !DEDICATED
