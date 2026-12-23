// [TEMP] [CHOSEN, not recovered] Evidence for docs/split-step.md. See SplitStepTrace.h.

#include "../../Core/BuildConfig.h"

#if !DEDICATED

#include "SplitStepTrace.h"

#include "BF2ClientSeams.h"
#include "BF2Engine.h"
#include "../IGame.h"
#include "../Objects/IObject.h"
#include "../Objects/IObjectTemplate.h"
#include "../Objects/IPlayer.h"
#include "../Objects/ObjectLayoutAccess.h"
#include "../Objects/GameLogicComp/IArmorGLComp.h"
#include "../../Core/Ids.h"
#include "../../Core/System.h"
#include "../../IO/Input/PlayerInput.h"
#include "../../Physics/IPhysicsNode.h"
#include "../../Physics/PhysicsNodeManager.h"
#include "../../RendMisc/IRenderView.h"
#include "../../Scene/Object/ObjectManager.h"
#include "../../Scene/Object/PlayerManager.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <cstring>

namespace dice {
namespace hfe {

extern BF2Engine* bf2Engine;
namespace world { extern PhysicsNodeManager* physicsNodeManager; }

namespace {

const char* const kParts[SplitStepTrace::PartCount] = { "rules", "world", "collisions", "services", "whole", "wheels" };

int asked(const char* variable)
{
    const char* const value = std::getenv(variable);
    return value ? std::atoi(value) : 0;
}

float largestDifference(const float* a, const float* b, int count)
{
    float largest = 0.0f;
    for (int i = 0; i < count; ++i)
        largest = std::max(largest, std::fabs(a[i] - b[i]));
    return largest;
}

// Value below which the given share of the sorted numbers lies.
template <class T> double share(std::vector<T>& values, double part)
{
    if (values.empty())
        return 0.0;
    std::sort(values.begin(), values.end());
    return values[std::min(values.size() - 1, static_cast<std::size_t>(part * values.size()))];
}

bool isAlive(world::IObject* object)
{
    world::IArmorGLComp* const armor = static_cast<world::IArmorGLComp*>(object->getArmorComponent());
    return !armor || armor->getStatus() == 0;
}

template <class T> double mean(const std::vector<T>& values)
{
    double sum = 0.0;
    for (std::size_t i = 0; i < values.size(); ++i)
        sum += values[i];
    return values.empty() ? 0.0 : sum / values.size();
}

} // namespace

SplitStepTrace* SplitStepTrace::instance()
{
    static SplitStepTrace* trace = 0;
    static bool known = false;
    if (!known)
    {
        known = true;
        const int  log = asked("BF2_SPLIT_LOG");
        const bool check = asked("BF2_SPLIT_CHECK") != 0;
        if (log || check || asked("BF2_SPLIT_WHEELS"))
            if (std::FILE* const file = std::fopen("SplitStep.log", "w"))
                trace = new SplitStepTrace(file, log, check);
    }
    return trace;
}

SplitStepTrace::SplitStepTrace(std::FILE* file, int log, bool check)
    : m_file(file), m_log(log), m_check(check), m_checked(false), m_checkTurn(0), m_wantsWhole(false)
    , m_turns(asked("BF2_SPLIT_WHEELS") == 2 ? 3 : log == 2 ? 2 : 0), m_turn(0), m_nextTurn(0.0), m_nextPrint(0.0), m_ignoreUntil(0.0)
    , m_lastHead(0.0), m_reading(0.0), m_longest(0.0), m_frameSum(0.0), m_shotSum(0.0), m_frames(0), m_steps(0), m_shots(0)
    , m_late(0), m_ahead(0), m_caughtUp(0), m_started(false), m_after(0), m_compared(0)
    , m_wheelFile(0), m_leavesWheels(false), m_nextWheelChoice(0.0), m_wheelFrame(0)
{
    if (asked("BF2_SPLIT_WHEELS"))
        m_wheelFile = std::fopen("SplitWheels.log", "w");
    if (m_wheelFile)
        std::fputs("frame;ms;waiting;mode;vehicle;name;wheel;height;turn;body\n", m_wheelFile);
    for (int i = 0; i < PartCount; ++i)
    {
        m_partSum[i] = 0.0;
        m_partCount[i] = 0;
    }
}

SplitStepTrace::Scope::Scope(Part part)
    : m_part(part), m_start(0.0)
{
    if (SplitStepTrace* const trace = instance())
    {
        trace->enter(part);
        m_start = g_system->getWallClockTime();
    }
}

SplitStepTrace::Scope::~Scope()
{
    if (SplitStepTrace* const trace = instance())
        trace->leave(m_part, g_system->getWallClockTime() - m_start);
}

void SplitStepTrace::frame(double now)
{
    if (m_lastHead > 0.0 && now >= m_ignoreUntil)
    {
        const double length = now - m_lastHead;
        m_longest = std::max(m_longest, length);
        m_frameSum += length;
        ++m_frames;
        if (m_reading > 0.0)
        {
            m_shotSum += now - m_reading;
            ++m_shots;
        }
    }
    m_reading = 0.0;
    m_lastHead = now;
    if (m_turns && now >= m_nextTurn)
    {
        if (m_nextTurn > 0.0)
        {
            print(now);
            m_turn = (m_turn + 1) % m_turns;
        }
        m_nextTurn = now + 4.0;
        m_nextPrint = m_nextTurn + 1.0;
        m_ignoreUntil = now + 0.5;
        m_wantsWhole = m_turn == m_turns - 1;
        m_leavesWheels = m_turns == 3 && m_turn == 1;
        m_started = false;
    }
    else if (now >= m_nextPrint)
    {
        if (m_nextPrint > 0.0)
            print(now);
        m_nextPrint = now + 2.0;
    }
}

void SplitStepTrace::step(double now, int steps, bool rulesWereDone)
{
    if (now < m_ignoreUntil)
        return;
    if (m_started)
        m_worst.push_back(m_longest);
    m_started = true;
    m_longest = 0.0;
    m_reading = now;
    ++m_steps;
    m_late += !rulesWereDone;
    m_caughtUp += steps > 1;
}

void SplitStepTrace::enter(Part part)
{
    if (m_check && part != Whole && part != Wheels)
        compare();
    if (part == Rules)
        m_checked = m_check && m_checkTurn++ % 8 == 0;
}

void SplitStepTrace::leave(Part part, double seconds)
{
    if (g_system->getWallClockTime() >= m_ignoreUntil)
    {
        m_partSum[part] += seconds;
        ++m_partCount[part];
    }
    if (!m_check || part == Wheels)
        return;
    if (part == Collisions)
        measureDrawn();
    m_after = 0;
    if (part != Whole && m_checked)
    {
        capture(m_bodies, m_minds);
        m_after = kParts[part];
    }
}

void SplitStepTrace::capture(std::map<unsigned int, Body>& bodies, std::map<world::IPlayer*, Mind>& minds) const
{
    typedef world::object_detail::LayoutAccess L;
    bodies.clear();
    minds.clear();
    const std::map<unsigned int, world::IObject*>& objects = world::objectManager->getAllRegisteredObjects();
    for (std::map<unsigned int, world::IObject*>::const_iterator it = objects.begin(); it != objects.end(); ++it)
    {
        world::IObject* const object = it->second;
        // Scenery neither moves nor updates.
        if (!object || !(object->getFlags() & (world::IObject::OFHasMobilePhysics | world::IObject::OFHasUpdates)))
            continue;
        Body body;
        body.object = object;
        body.state = "";
        if (object->getTemplate()->getClassID() == world::CID_SoldierTemplate)
            body.state = object->getParent() ? " seated" : isAlive(object) ? "" : " fallen";
        else if (object->getParent())
            if (world::IObject* const root = world::getRootParent(object))
                if (root->getTemplate()->getClassID() == world::CID_SoldierTemplate)
                    body.state = isAlive(root) ? " on a soldier" : " on a fallen soldier";
        body.flags = object->getFlags();
        std::memcpy(body.transform, object->getAbsoluteTransformation().m, sizeof(body.transform));
        std::fill(body.speeds, body.speeds + 6, 0.0f);
        if (world::IPhysicsNode* const node = static_cast<world::IPhysicsNode*>(L::physicsNode(object)))
        {
            const Vec3 speed = node->getPositionalSpeed();
            const Vec3 spin = node->getRotationalSpeed();
            const float speeds[6] = { speed.x, speed.y, speed.z, spin.x, spin.y, spin.z };
            std::memcpy(body.speeds, speeds, sizeof(speeds));
        }
        world::IArmorGLComp* const armor = static_cast<world::IArmorGLComp*>(object->getArmorComponent());
        body.hitPoints = armor ? armor->getHitPoints() : 0.0f;
        bodies.insert(bodies.end(), std::make_pair(it->first, body));
    }
    const std::list<world::IPlayer*>& players = world::playerManager->getPlayers();
    for (std::list<world::IPlayer*>::const_iterator it = players.begin(); it != players.end(); ++it)
    {
        Mind& mind = minds[*it];
        mind.vehicle = (*it)->getVehicle();
        mind.alive = (*it)->getIsAlive();
        if ((*it)->getIsAIPlayer())
            if (const io::PlayerInput* const input = static_cast<const io::PlayerInput*>((*it)->getAIPlayerInput()))
                mind.input.assign(input->inputs, input->inputs + 64);
    }
}

void SplitStepTrace::note(const std::string& key, float size)
{
    Change& change = m_changes[std::string("after ") + m_after + ": " + key];
    ++change.count;
    change.largest = std::max(change.largest, size);
}

void SplitStepTrace::compare()
{
    if (!m_after)
        return;
    std::map<unsigned int, Body> bodies;
    std::map<world::IPlayer*, Mind> minds;
    capture(bodies, minds);
    ++m_compared;
    for (std::map<unsigned int, Body>::const_iterator it = bodies.begin(); it != bodies.end(); ++it)
    {
        const Body& now = it->second;
        const std::string name = now.object->getTemplate()->getName() + now.state;
        const std::map<unsigned int, Body>::const_iterator then = m_bodies.find(it->first);
        if (then == m_bodies.end() || then->second.object != now.object)
        {
            note(name + " appeared", 0.0f);
            continue;
        }
        const Body& before = then->second;
        if (std::memcmp(before.transform, now.transform, sizeof(now.transform)) != 0)
        {
            note(name + " position", largestDifference(before.transform + 12, now.transform + 12, 3));
            note(name + " rotation", largestDifference(before.transform, now.transform, 12));
        }
        if (std::memcmp(before.speeds, now.speeds, sizeof(now.speeds)) != 0)
            note(name + " speed", largestDifference(before.speeds, now.speeds, 6));
        if (before.hitPoints != now.hitPoints)
            note(name + " hit points", std::fabs(before.hitPoints - now.hitPoints));
        // The cullers keep their marks in the reserved bits.
        const unsigned int changed = (before.flags ^ now.flags) & ~world::IObject::OF_RESERVED_MASK;
        if (changed)
            note(name + " flags", static_cast<float>(changed));
    }
    for (std::map<unsigned int, Body>::const_iterator it = m_bodies.begin(); it != m_bodies.end(); ++it)
        if (bodies.find(it->first) == bodies.end())
            note("an object vanished", 0.0f);
    for (std::map<world::IPlayer*, Mind>::const_iterator it = minds.begin(); it != minds.end(); ++it)
    {
        const std::map<world::IPlayer*, Mind>::const_iterator then = m_minds.find(it->first);
        if (then == m_minds.end())
            note("a player appeared", 0.0f);
        else if (then->second.vehicle != it->second.vehicle || then->second.alive != it->second.alive)
            note("a player changed seat", 0.0f);
        else if (then->second.input != it->second.input)
            note("a bot's orders changed", 0.0f);
    }
    m_after = 0;
}

void SplitStepTrace::drawing(const std::vector<world::IObject*>& inView)
{
    m_drawn.clear();
    if (!m_check)
        return;
    world::IPlayer* const player = world::playerManager->getLocalHumanPlayer();
    world::IObject* const vehicle = player ? player->getVehicle() : 0;
    world::IObject* const own = vehicle ? world::getRootParent(vehicle) : 0;
    IBase* const view = bf2Engine->getBF2Render()->getRenderView();
    const float* const eye = static_cast<dx9rend::IRenderView*>(view)->getViewMatrixPtr()->m + 12;
    for (std::size_t i = 0; i < inView.size(); ++i)
    {
        // A shot that hits something in this step is drawn once more: it is not out of place.
        if (inView[i]->getTemplate()->getClassID() == world::CID_GenericProjectileTemplate)
            continue;
        Drawn drawn;
        drawn.object = inView[i]->getWeakPtr();
        drawn.bare = drawn.corrected = inView[i]->getAbsolutePosition();
        const float x = drawn.bare.x - eye[0], y = drawn.bare.y - eye[1], z = drawn.bare.z - eye[2];
        drawn.own = inView[i] == own;
        drawn.distance = drawn.own ? 2.0f : std::max(2.0f, std::sqrt(x * x + y * y + z * z));
        drawn.fraction = 0.0f;
        m_drawn.push_back(drawn);
    }
}

void SplitStepTrace::corrected()
{
    for (std::size_t i = 0; i < m_drawn.size(); ++i)
        if (world::IObject* const object = m_drawn[i].object.get())
            m_drawn[i].corrected = object->getAbsolutePosition();
}

void SplitStepTrace::drawn(float fraction)
{
    for (std::size_t i = 0; i < m_drawn.size(); ++i)
        m_drawn[i].fraction = std::max(0.0f, fraction);
}

// The wheels of up to six vehicles that are awake: those that drive before those that stand, one of a kind before a second.
void SplitStepTrace::chooseWheels()
{
    typedef world::object_detail::LayoutAccess L;
    const std::size_t most = 6;
    std::vector<world::IObject*> awake;
    std::vector<world::IObject*> vehicles;
    const std::list<world::IPhysicsNode*>& nodes = world::physicsNodeManager->getPhysicsNodeList();
    for (std::list<world::IPhysicsNode*>::const_iterator it = nodes.begin(); it != nodes.end(); ++it)
    {
        world::IObject* const object = (*it)->getObject();
        if (object && L::objectTemplate(object)->getClassID() == world::CID_SpringTemplate
            && (object->getFlags() & world::IObject::OFHasUpdates))
            awake.push_back(object);
    }
    for (int turn = 0; turn < 4; ++turn)
        for (std::size_t i = 0; i < awake.size() && vehicles.size() < most; ++i)
        {
            world::IObject* const root = world::getRootParent(awake[i]);
            const world::IPhysicsNode* const node = static_cast<world::IPhysicsNode*>(L::physicsNode(root));
            const float x = node ? node->getPositionalSpeed().x : 0.0f, z = node ? node->getPositionalSpeed().z : 0.0f;
            const bool drives = x * x + z * z > 1.0f;
            bool known = drives != (turn < 2);
            for (std::size_t j = 0; j < vehicles.size() && !known; ++j)
                known = vehicles[j] == root || (turn % 2 == 0 && vehicles[j]->getTemplate() == root->getTemplate());
            if (!known)
                vehicles.push_back(root);
        }
    m_wheels.clear();
    for (std::size_t i = 0; i < awake.size(); ++i)
        if (std::find(vehicles.begin(), vehicles.end(), world::getRootParent(awake[i])) != vehicles.end())
            m_wheels.push_back(awake[i]->getWeakPtr());
}

void SplitStepTrace::wheels(bool waiting)
{
    typedef world::object_detail::LayoutAccess L;
    if (!m_wheelFile || !world::physicsNodeManager)
        return;
    const double now = g_system->getWallClockTime();
    if (now >= m_nextWheelChoice)
    {
        std::fflush(m_wheelFile);
        chooseWheels();
        m_nextWheelChoice = now + 2.0;
    }
    ++m_wheelFrame;
    for (std::size_t i = 0; i < m_wheels.size(); ++i)
    {
        world::IObject* const wheel = m_wheels[i].get();
        if (!wheel || !wheel->getParent() || !(wheel->getFlags() & world::IObject::OFHasUpdates))
            continue;
        world::IObject* const root = world::getRootParent(wheel);
        const float* const on = wheel->getRelativeTransformation().m;
        std::fprintf(m_wheelFile, "%d;%.2f;%d;%d;%u;%s;%u;%.4f;%.1f;%.4f\n", m_wheelFrame, 1000.0 * now, waiting, m_wantsWhole ? 2 : m_leavesWheels,
                     L::objectId(root), root->getTemplate()->getName().c_str(), L::objectId(wheel), on[13],
                     57.29578f * std::atan2(on[6], on[5]), root->getAbsolutePosition().y);
    }
}

// The collisions are done: how far from its place was each object in the frame before?
void SplitStepTrace::measureDrawn()
{
    const float pixels = 1318.0f;                               // 1440 lines over one radian
    for (std::size_t i = 0; i < m_drawn.size(); ++i)
    {
        const Drawn& drawn = m_drawn[i];
        world::IObject* const object = drawn.object.get();
        if (!object)
            continue;
        const Vec3& place = object->getAbsolutePosition();
        for (int k = 0; k < 2; ++k)
        {
            const Vec3& shown = k ? drawn.corrected : drawn.bare;
            const float x = place.x - shown.x, y = place.y - shown.y, z = place.z - shown.z;
            const float error = std::sqrt(x * x + y * y + z * z) * drawn.fraction / drawn.distance * pixels;
            (drawn.own ? m_ownErrors : m_errors)[k].push_back(error);
            if (k && error > 5.0f)
                std::fprintf(m_file, "  drawn %.1f pixels off: %s%s, %.3f %.3f %.3f m away from its place, at %.0f m, fraction %.2f\n",
                             error, object->getTemplate()->getName().c_str(), drawn.own ? " (own)" : "", x, y, z,
                             drawn.distance, drawn.fraction);
        }
    }
    m_drawn.clear();
}

void SplitStepTrace::print(double now)
{
    if (m_steps && m_log)
    {
        std::fprintf(m_file, "%s t=%.0f steps=%d longest mean=%.2f p90=%.2f max=%.2f | frames=%d mean=%.2f | read-to-shown=%.2f |",
                     m_wantsWhole || !m_partCount[World] ? "WHOLE" : m_leavesWheels ? "LEFT" : "PARTS", now, m_steps, 1000.0 * mean(m_worst),
                     1000.0 * share(m_worst, 0.9), 1000.0 * share(m_worst, 1.0), m_frames,
                     m_frames ? 1000.0 * m_frameSum / m_frames : 0.0, m_shots ? 1000.0 * m_shotSum / m_shots : 0.0);
        for (int i = 0; i < PartCount; ++i)
            if (m_partCount[i])
                std::fprintf(m_file, " %s=%.3f(%d)", kParts[i], 1000.0 * m_partSum[i] / m_partCount[i], m_partCount[i]);
        std::fprintf(m_file, " | late=%d ahead=%d caughtup=%d\n", m_late, m_ahead, m_caughtUp);
    }
    if (m_check && m_compared)
    {
        std::fprintf(m_file, "CHECK t=%.0f compared=%d differences=%d\n", now, m_compared, static_cast<int>(m_changes.size()));
        for (std::map<std::string, Change>::const_iterator it = m_changes.begin(); it != m_changes.end(); ++it)
            std::fprintf(m_file, "  %s x%d largest=%g\n", it->first.c_str(), it->second.count, it->second.largest);
        for (int own = 0; own < 2; ++own)
            for (int k = 0; k < 2; ++k)
            {
                std::vector<float>& errors = (own ? m_ownErrors : m_errors)[k];
                if (!errors.empty())
                    std::fprintf(m_file, "DRAWN %s %s n=%d mean=%.3f p99=%.2f max=%.2f pixels\n", own ? "own view" : "in view",
                                 k ? "corrected" : "bare", static_cast<int>(errors.size()), mean(errors), share(errors, 0.99),
                                 share(errors, 1.0));
                errors.clear();
            }
        m_changes.clear();
        m_compared = 0;
    }
    std::fflush(m_file);
    m_worst.clear();
    m_longest = m_frameSum = m_shotSum = 0.0;
    m_frames = m_steps = m_shots = m_late = m_ahead = m_caughtUp = 0;
    m_started = false;
    for (int i = 0; i < PartCount; ++i)
    {
        m_partSum[i] = 0.0;
        m_partCount[i] = 0;
    }
}

} // namespace hfe
} // namespace dice

#endif // !DEDICATED
