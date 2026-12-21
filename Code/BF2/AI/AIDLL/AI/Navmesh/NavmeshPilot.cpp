// [CHOSEN, not recovered] docs/navmesh.md.

#include "NavmeshPilot.h"

#include <algorithm>
#include <cmath>

#include "NavmeshWays.h"

namespace dice {
namespace hfe {
namespace ai {

namespace {

const float kStretch = 30.0f;           // metres he looks for at a time, and more the faster he is
const float kAgain = 10.0f;             // metres left of it when he looks for the next, and more the faster he is
const float kStray = 1.6f;              // metres off it before he looks anew
const float kDrifts = 0.7f;             // and on the way forwards: from where he is he gets on faster than back beside it
const double kPlans = 0.7;              // seconds between two such looks
const float kSoon = 0.2f;               // seconds until he drives by what he asks for now
const float kStands = 0.7f;             // metres a second: slower it stands there
const double kLook = 0.25;              // seconds between two looks whether what he means to drive is still open
const float kBudges = 0.5f;             // metres that are not in vain
const double kLetsGo = 1.0;             // seconds without throttle before he presses afresh: for less he turns his wheels, or looks
const double kRemembers = 12.0;         // seconds he keeps away from what he has run into
const double kGivesUp = 6.0, kLetsPass = 14.0;  // seconds without getting on before he looks for a way round that place; and when
                                        // one with a higher number stands there, who does so first
const double kShuns = 120.0;            // seconds he keeps away from it
const int kMostShuns = 4;               // such places, one soon after the other, with nobody at the wheel there
const double kLeaves = 26.0, kQueues = 60.0;    // seconds before he sees that there is none, and behind somebody at the wheel
const float kGetsOn = 15.0f;            // metres from where he did not get on: farther than he backs off from it
const double kOnceMore = 0.5, kSeldom = 4.0;    // seconds until he looks again where nothing was found, twice as long each time
const float kElsewhere = 3.0f;          // metres: from so far off it is another question
const float kBefore = 12.0f;            // metres between him and whoever stands in his way
const float kAbsent = 0.5f;             // seconds: longer than that somebody else has had the wheel
const float kAhead = 3.0f;              // seconds of the way of one that comes towards him he keeps off
const float kAside = 0.9f;              // metres, and 0.7 of its half width
const float kAtOnce = 1.2f;             // seconds: whoever is in his way by then, he brakes, whatever his number

float flat(const Vec3& a, const Vec3& b)
{
    return std::sqrt((b.x - a.x) * (b.x - a.x) + (b.z - a.z) * (b.z - a.z));
}

// Metres he needs to stop, and those of a second of looking further.
float aheadAt(const DriveFeel& feel, float speed) { return std::fabs(speed) * 1.2f + speed * speed / (2.0f * feel.stops); }

Vec3 between(const Vec3& a, const Vec3& b, float share)
{
    const Vec3 at = {a.x + (b.x - a.x) * share, a.y + (b.y - a.y) * share, a.z + (b.z - a.z) * share};
    return at;
}

} // namespace

NavmeshPilot::NavmeshPilot() : m_leg(0), m_left(0.0f), m_off(0.0f), m_asks(false), m_last(false), m_anew(false), m_stale(false),
      m_looked(-1.0), m_still(-1.0), m_failed(-1.0), m_place(), m_held(-1.0), m_heldAt(), m_closed(), m_shunned(-1000.0), m_shuns(0), m_next(-1.0),
      m_delay(0.0), m_asked(), m_drove(0.0), m_planned(0.0), m_stood(), m_pressed(0.0f), m_pushed(0.0f), m_pushes(0.0), m_behind(-1000.0), m_bumps(0)
{
}

// Metres from there to his way.
float NavmeshPilot::beside(const Vec3& at) const
{
    float least = 1e9f;
    for (std::size_t i = 0; i + 1 < m_way.size(); ++i)
    {
        const Vec3 &a = m_way[i], &b = m_way[i + 1];
        const float length = flat(a, b), share = ((at.x - a.x) * (b.x - a.x) + (at.z - a.z) * (b.z - a.z)) / std::max(length * length, 1e-6f);
        least = std::min(least, flat(between(a, b, std::max(0.0f, std::min(1.0f, share))), at));
    }
    return least;
}

void NavmeshPilot::take(const std::vector<WayPoint>& way, bool elsewhere)
{
    m_way.clear();
    for (std::size_t i = 0; i < way.size(); ++i)
        m_way.push_back(way[i].at);
    m_leg = 0;
    m_left = m_off = 0.0f;
    for (std::size_t i = 1; i < m_way.size(); ++i)
        m_left += flat(m_way[i - 1], m_way[i]);
    if (elsewhere && m_failed >= 0.0 && beside(m_closed) > kElsewhere)
    {
        m_failed = -1.0;
        m_shuns = 0;
    }
    // What he is on may still do for its beginning. If not he drives on by it until he knows better, which is at once.
    m_anew = m_last || !m_follower.has() || !m_follower.plan().whole || beside(m_follower.plan().steps.back().pose.at) > kStray;
    m_stale = m_asks;
    m_last = false;
}

void NavmeshPilot::drop()
{
    m_way.clear();
    m_follower.drop();
    m_asks = m_last = m_anew = m_stale = false;
    m_looked = m_failed = m_held = m_still = m_next = -1.0;
    m_delay = 0.0;
}

void NavmeshPilot::fails(const PilotView& view)
{
    if (m_failed >= 0.0)
        return;
    m_failed = view.time;
    m_place = view.state.pose.at;
    if (m_held < 0.0)
    {
        m_held = m_failed;
        m_heldAt = m_place;
    }
}

// The place on his way he does not get through.
Vec3 NavmeshPilot::ahead(const DriveHull& hull) const
{
    float rest = std::max(0.0f, m_left - hull.front - 2.0f);            // of the way, beyond that place
    for (std::size_t i = m_way.size(); i-- > 1;)
    {
        const float length = flat(m_way[i - 1], m_way[i]);
        if (length >= rest)
            return between(m_way[i], m_way[i - 1], rest / std::max(length, 1e-3f));
        rest -= length;
    }
    return m_way.empty() ? m_place : m_way[0];
}

// Where he is on his way: the nearest place of the next stretch, never one further back.
void NavmeshPilot::progress(const DrivePose& pose)
{
    float best = 1e9f, left = 0.0f, ahead = 0.0f;
    std::size_t leg = m_leg;
    for (std::size_t i = m_leg; i + 1 < m_way.size() && ahead < kStretch; ++i)
    {
        const float alongX = m_way[i + 1].x - m_way[i].x, alongZ = m_way[i + 1].z - m_way[i].z, length = flat(m_way[i], m_way[i + 1]);
        const float share = std::max(0.0f, std::min(1.0f, ((pose.at.x - m_way[i].x) * alongX + (pose.at.z - m_way[i].z) * alongZ) / std::max(length * length, 1e-6f)));
        const Vec3 on = between(m_way[i], m_way[i + 1], share);
        const float off = flat(on, pose.at) + std::fabs(on.y - pose.at.y) * 0.5f + ahead * 0.05f;
        ahead += length;
        if (off >= best)
            continue;
        best = off;
        leg = i;
        left = length * (1.0f - share);
        m_off = flat(on, pose.at);
    }
    m_leg = leg;
    m_left = left;
    for (std::size_t i = leg + 1; i + 1 < m_way.size(); ++i)
        m_left += flat(m_way[i], m_way[i + 1]);
}

// What he has to drive round: whoever stands there, and whoever comes towards him, along all of where that one is going to be.
// Two that meet keep to the right of each other.
void NavmeshPilot::inTheWay(const PilotView& view, std::vector<DriveThing>& out) const
{
    out.clear();
    const DrivePose& own = view.state.pose;
    for (std::size_t i = 0; i < view.others.size(); ++i)
    {
        const DriveOther& other = view.others[i];
        const float moves = std::sqrt(other.speedX * other.speedX + other.speedZ * other.speedZ);
        if (moves < kStands)
        {
            out.push_back(other.thing);
            continue;
        }
        const float toX = other.thing.pose.at.x - own.at.x, toZ = other.thing.pose.at.z - own.at.z, far = std::sqrt(toX * toX + toZ * toZ);
        if (far < 1.0f || -(other.speedX * toX + other.speedZ * toZ) < 0.8f * moves * far)
            continue;
        DriveThing coming = other.thing;
        const float goesX = other.speedX / moves, goesZ = other.speedZ / moves, onwards = std::min(far, moves * kAhead);
        if (goesX * coming.pose.x + goesZ * coming.pose.z < 0.0f)
            std::swap(coming.front, coming.rear);
        coming.pose.x = goesX;
        coming.pose.z = goesZ;
        coming.front += onwards;
        const float aside = kAside + 0.7f * coming.half;
        coming.pose.at.x += goesZ * aside;              // a little over to its own right, which is his left
        coming.pose.at.z -= goesX * aside;
        out.push_back(coming);
    }
    for (std::size_t i = 0; i < m_hits.size(); ++i)
        if (m_hits[i].until > view.time)
            out.push_back(m_hits[i].thing);
}

void NavmeshPilot::ask(NavmeshWays& ways, unsigned int key, const PilotView& view)
{
    if (m_asks)
    {
        DrivePlan plan;
        const NavmeshWays::Answer answer = ways.driven(key, plan);
        if (answer == NavmeshWays::Searching)
            return;
        const bool stale = m_stale;
        m_asks = m_stale = false;
        if (!stale)
        {
            m_anew = false;
            m_delay = plan.whole ? 0.0 : std::min(kSeldom, std::max(kOnceMore, m_delay * 2.0));
            m_next = view.time + m_delay;
            m_asked = view.state.pose.at;
            if (!plan.whole)
                fails(view);
            if (answer == NavmeshWays::None || (!plan.whole && plan.steps.size() < 3))
                return;
            m_last = plan.whole && plan.ends;
            m_follower.take(plan);
            m_planned = view.time;
            return;
        }
    }
    // What was not there half a second ago is not there yet, and looking for it in vain takes longer than anything else.
    if (flat(m_asked, view.state.pose.at) > kElsewhere)
        m_delay = 0.0;
    if (!m_anew && view.time < m_next && view.time >= m_next - m_delay)
        return;
    DriveAsk ask;
    question(ways, view, ask);
    ask.waits = m_delay > 0.0 && !m_follower.has();
    ways.drive(key, ask);
    m_asks = true;
}

void NavmeshPilot::question(const NavmeshWays& ways, const PilotView& view, DriveAsk& ask) const
{
    ask.hull = view.hull;
    ask.from = view.state.pose;
    ask.speed = view.state.speed;
    ask.gear = m_follower.has() ? m_follower.gear() : 0;
    ask.near = std::max(1.0f, view.near);
    ask.ends = true;
    inTheWay(view, ask.things);
    if (std::fabs(ask.speed) > 2.0f)
    {
        const float angle = std::atan2(ask.from.x, ask.from.z), goes = angle + view.state.yaw * kSoon * 0.5f, faces = angle + view.state.yaw * kSoon;
        DrivePose soon = ask.from;
        soon.at.x += std::sin(goes) * ask.speed * kSoon;
        soon.at.z += std::cos(goes) * ask.speed * kSoon;
        soon.x = std::sin(faces);
        soon.z = std::cos(faces);
        float excess = 0.0f;
        if (ways.fits(ask.hull, soon, ask.things, ways.isOutside(ask.from.at), excess))
            ask.from = soon;
    }
    // From where he is on it: some thirty metres, and as far behind the last corner as he needs to be round it.
    const float clear = std::max(8.0f, view.hull.turn + view.hull.front * 0.5f), stretch = kStretch + aheadAt(view.hull.feel(), view.state.speed);
    float length = 0.0f;
    const Vec3 &a = m_way[m_leg], &b = m_way[m_leg + 1];
    const float leg = flat(a, b), squared = std::max(leg * leg, 1e-6f);
    const float share = std::max(0.0f, std::min(1.0f, ((ask.from.at.x - a.x) * (b.x - a.x) + (ask.from.at.z - a.z) * (b.z - a.z)) / squared));
    ask.way.push_back(between(a, b, share));
    for (std::size_t i = m_leg + 1; i < m_way.size(); ++i)
    {
        const float piece = flat(ask.way.back(), m_way[i]), most = std::max(clear, stretch - length);
        if (piece < 0.3f && ask.way.size() > 1)
        {
            ask.way.back() = m_way[i];
            continue;
        }
        if (length + piece > stretch && most < piece - 0.5f)
        {
            ask.way.push_back(between(ask.way.back(), m_way[i], most / piece));
            ask.ends = false;
            break;
        }
        ask.way.push_back(m_way[i]);
        length += piece;
        if (length > 2.0f * stretch)
        {
            ask.ends = i + 1 == m_way.size();
            break;
        }
    }
    if (ask.way.size() < 2)
        ask.way.push_back(m_way.back());
}

// Whether the next part of what he means to drive is still free, as far as he needs to stop and some more.
bool NavmeshPilot::isOpen(const NavmeshWays& ways, const PilotView& view) const
{
    std::vector<DriveThing> things;
    inTheWay(view, things);
    const std::vector<DriveStep>& steps = m_follower.plan().steps;
    const bool outside = m_follower.plan().outside;
    const float speed = std::fabs(view.state.speed), most = 6.0f + speed * speed / (2.0f * view.hull.feel().brakes);
    float far = 0.0f, excess = 0.0f;
    ways.fits(view.hull, view.state.pose, things, outside, excess);
    const float allowed = excess + 0.1f;                // who sticks in something backs out of it
    for (std::size_t i = m_follower.at() + 1; i < steps.size() && far < most; ++i)
    {
        far += flat(steps[i - 1].pose.at, steps[i].pose.at);
        if (!ways.fits(view.hull, steps[i].pose, things, outside, excess) && excess > allowed)
            return false;
    }
    return true;
}

// How fast he may go for others on the move. Who is behind somebody keeps behind him; where two ways cross, the one with the
// higher number waits.
float NavmeshPilot::yield(const PilotView& view) const
{
    float fastest = view.fastest;
    const std::vector<DriveStep>& steps = m_follower.plan().steps;
    const DrivePose& own = view.state.pose;
    const float speed = std::max(2.0f, std::fabs(view.state.speed));
    for (std::size_t i = 0; i < view.others.size(); ++i)
    {
        const DriveOther& other = view.others[i];
        const float moves = std::sqrt(other.speedX * other.speedX + other.speedZ * other.speedZ);
        if (moves < kStands || std::fabs(other.thing.pose.at.y - own.at.y) > 5.0f)
            continue;
        const float gear = static_cast<float>(m_follower.gear()), goesX = own.x * gear, goesZ = own.z * gear;
        const float ahead = (other.thing.pose.at.x - own.at.x) * goesX + (other.thing.pose.at.z - own.at.z) * goesZ;
        const float with = (other.speedX * goesX + other.speedZ * goesZ) / moves;
        const bool same = with > 0.5f;
        if (ahead < 0.0f)
            continue;
        const float looks = !same && other.who && view.who < other.who ? kAtOnce : 4.0f;
        const float wide = view.hull.half + other.thing.half + 0.6f, long_ = other.thing.front + view.hull.front;
        float far = 0.0f;
        for (std::size_t j = m_follower.at() + 1; j < steps.size() && far < 35.0f; ++j)
        {
            far += flat(steps[j - 1].pose.at, steps[j].pose.at);
            const float when = far / speed;
            const float x = other.thing.pose.at.x + other.speedX * when - steps[j].pose.at.x;
            const float z = other.thing.pose.at.z + other.speedZ * when - steps[j].pose.at.z;
            const float along = std::fabs(x * other.thing.pose.x + z * other.thing.pose.z), off = std::fabs(x * other.thing.pose.z - z * other.thing.pose.x);
            if (when > looks)
                break;
            if (off > wide || along > long_)
                continue;
            const float room = std::max(0.0f, far - 3.0f);
            fastest = std::min(fastest, same ? std::max(moves - 1.0f + room * 0.3f, 0.0f) : std::sqrt(2.0f * view.hull.feel().brakes * room));
            break;
        }
    }
    return fastest;
}

// Presses, and gets nowhere all the same. He gets off it; and where the mesh does not know of anything, he keeps away from there
// for a while.
void NavmeshPilot::feel(const NavmeshWays& ways, const PilotView& view, float throttle, float seconds)
{
    for (std::size_t i = m_hits.size(); i-- > 0;)
        if (m_hits[i].until <= view.time)
            m_hits.erase(m_hits.begin() + i);
    // By where he gets: who presses against a wall shakes and bounces off it, and his speed says nothing.
    const DrivePose& pose = view.state.pose;
    const float along = ((pose.at.x - m_stood.at.x) * m_stood.x + (pose.at.z - m_stood.at.z) * m_stood.z) * (m_pressed > 0.0f ? 1.0f : -1.0f);
    const bool turns = pose.x * m_stood.x + pose.z * m_stood.z < 0.985f, pushes = std::fabs(throttle) >= 0.3f;
    // Nor does he press in vain while he still rolls the other way.
    if ((pushes && throttle * m_pressed <= 0.0f) || m_still < 0.0 || view.time < m_still || view.time - m_pushes > kLetsGo
        || std::fabs(along) > kBudges || (view.hull.tracked && turns))
    {
        m_still = m_pushes = view.time;
        m_stood = pose;
        m_pressed = pushes ? throttle : 0.0f;
        m_pushed = 0.0f;
        return;
    }
    if (!pushes)
        return;
    m_pushes = view.time;
    m_pushed += seconds;
    if (m_pushed < view.hull.feel().presses)
        return;
    m_still = -1.0;
    ++m_bumps;
    fails(view);
    std::vector<DriveThing> none;
    const bool outside = ways.isOutside(pose.at);
    float sticks = 0.0f, excess = 0.0f;
    ways.fits(view.hull, pose, none, outside, sticks);
    const float way = throttle > 0.0f ? 1.0f : -1.0f, far = (throttle > 0.0f ? view.hull.front : view.hull.rear) + 0.7f;
    Bump hit;
    hit.thing.pose = view.state.pose;
    hit.thing.pose.at.x += view.state.pose.x * way * far;
    hit.thing.pose.at.z += view.state.pose.z * way * far;
    // As wide as himself, across his way: he does not know which of his corners it was.
    hit.thing.pose.x = view.state.pose.z;
    hit.thing.pose.z = -view.state.pose.x;
    hit.thing.front = hit.thing.rear = view.hull.half + 0.3f;
    hit.thing.half = 0.3f;
    hit.until = view.time + kRemembers;
    if (m_hits.size() > 5)
        m_hits.erase(m_hits.begin());
    if (sticks < 0.3f)
        m_hits.push_back(hit);
    m_follower.drop();
    m_last = false;
    m_stale = m_asks;                                   // whoever looks for his way knows nothing of this yet
    m_looked = -1.0;

    DrivePlan back;
    DriveStep step = {view.state.pose, way > 0.0f ? -1 : 1, 0.0f, 0.0f, 0.5f};
    back.outside = outside;
    back.steps.push_back(step);
    for (int i = 0; i < 4; ++i)
    {
        step.length = 0.8f;
        step.pose.at.x -= step.pose.x * way * step.length;
        step.pose.at.z -= step.pose.z * way * step.length;
        if (!ways.fits(view.hull, step.pose, none, outside, excess) && excess > sticks + 0.02f)
            break;
        back.steps.push_back(step);
    }
    if (back.steps.size() > 1)
        m_follower.take(back);
}

// Who sits at the wheel of what stands next to him on his way, 0 for nobody.
unsigned int NavmeshPilot::before(const PilotView& view) const
{
    const Vec3& at = view.state.pose.at, to = ahead(view.hull);
    const float far = std::max(flat(at, to), 0.1f), toX = (to.x - at.x) / far, toZ = (to.z - at.z) / far;
    unsigned int who = 0;
    float least = kBefore;
    for (std::size_t i = 0; i < view.others.size(); ++i)
    {
        const DriveOther& other = view.others[i];
        const float x = other.thing.pose.at.x - at.x, z = other.thing.pose.at.z - at.z, away = x * toX + z * toZ;
        const float apart = away - std::max(other.thing.front, other.thing.rear) - view.hull.front;
        if (!other.who || away <= 0.0f || apart >= least || std::fabs(x * toZ - z * toX) > other.thing.half + view.hull.half + 1.0f)
            continue;
        least = apart;
        who = other.who;
    }
    return who;
}

// Nothing leads on from here, or he runs into something again and again. Another way first, and not for ever.
NavmeshPilot::Answer NavmeshPilot::drive(NavmeshWays& ways, unsigned int key, const PilotView& view, float& throttle, float& turn)
{
    const Answer answer = goOn(ways, key, view, throttle, turn);
    const double stuck = m_failed < 0.0 ? 0.0 : view.time - m_failed, since = view.time - m_shunned;
    if (m_failed >= 0.0)
        m_closed = ahead(view.hull);
    if (since > kShuns || since < 0.0)
        m_shuns = 0;
    // Sent to and fro he would begin afresh with each order, and never see that he is shut in.
    const bool held = m_held >= 0.0 && view.time - m_held > kQueues && std::fabs(view.state.speed) < kStands;
    if ((stuck <= kGivesUp && !held) || (m_follower.has() && m_follower.plan().whole))
        return answer;
    unsigned int other = before(view);
    if (other)
        m_behind = view.time;
    else if (view.time - m_behind < kGivesUp && view.time >= m_behind)
        other = view.who;                               // he has only just turned his nose away from him
    if (stuck <= (other > view.who ? kLetsPass : kGivesUp) && !held)
        return answer;
    bool leaves = held || stuck > (other ? kQueues : kLeaves), asks = false;
    if (!leaves && (since < 0.0 || since >= kGivesUp))
    {
        m_shunned = view.time;
        asks = ways.shun(key, m_closed, kShuns);        // if he keeps away from there already, there is no better way than this
        leaves = asks && !other && ++m_shuns > kMostShuns;
    }
    if (leaves)
    {
        drop();
        m_shuns = 0;
        return Lost;
    }
    return asks ? Elsewhere : answer;
}

NavmeshPilot::Answer NavmeshPilot::goOn(NavmeshWays& ways, unsigned int key, const PilotView& view, float& throttle, float& turn)
{
    throttle = turn = 0.0f;
    if (m_way.size() < 2)
        return Arrived;
    const DriveState& state = view.state;
    const float seconds = static_cast<float>(view.time - m_drove);
    m_drove = view.time;
    if (seconds < 0.0f || seconds > kAbsent)
    {
        m_still = -1.0;
        m_failed = m_failed < 0.0 || seconds < 0.0f ? -1.0 : m_failed + seconds;        // that was not his time
        m_held = m_held < 0.0 || seconds < 0.0f ? -1.0 : m_held + seconds;
    }
    if (m_failed >= 0.0 && flat(state.pose.at, m_place) > kGetsOn)
        m_failed = -1.0;
    if (m_held >= 0.0 && flat(state.pose.at, m_heldAt) > kGetsOn)
        m_held = -1.0;
    progress(state.pose);
    const bool near = flat(state.pose.at, m_way.back()) <= std::max(1.0f, view.near) && std::fabs(state.pose.at.y - m_way.back().y) < 4.0f;
    bool goes = m_follower.has();
    if (near || (m_last && !goes))
    {
        throttle = driveStop(view.hull.feel(), state.speed);
        m_follower.drop();
        m_failed = m_held = -1.0;
        return Arrived;
    }
    if (m_looked < 0.0 || view.time - m_looked > kLook || view.time < m_looked)
    {
        m_looked = view.time;
        if (goes && !isOpen(ways, view))
        {
            m_follower.drop();
            m_last = goes = false;
        }
    }
    const bool drifts = m_follower.off() > kDrifts && m_follower.gear() > 0 && !m_follower.shifts()
                        && (view.time - m_planned > kPlans || view.time < m_planned);
    if (m_asks || m_anew || !goes || drifts || m_follower.off() > kStray
        || (!m_last && m_follower.plan().whole && m_follower.left() < kAgain + aheadAt(view.hull.feel(), state.speed) && !m_follower.shifts()))
        ask(ways, key, view);
    goes = m_follower.has();
    float fastest = view.fastest;
    if (goes)
        fastest = yield(view);
    if (!goes || !m_follower.follow(view.hull, state, fastest, seconds, throttle, turn))
    {
        m_follower.drop();
        throttle = driveStop(view.hull.feel(), state.speed);
        turn = 0.0f;
        return m_failed >= 0.0 && view.time - m_failed > kGivesUp ? Blocked : Waits;
    }
    feel(ways, view, throttle, seconds);
    return fastest < 0.5f ? Waits : Goes;
}

} // namespace ai
} // namespace hfe
} // namespace dice
