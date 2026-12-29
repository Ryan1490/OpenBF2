// [CHOSEN, not recovered] See BattlePlan.h.
#include "BattlePlan.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <sstream>

namespace dice {
namespace hfe {
namespace plan {

namespace {

const char* const kTriggerNames[kTriggers] = { "signal", "taken", "lost", "delay", "placed", "spotted" };
const char* const kToolNames[kTools] = { "arrow", "position", "watch", "meet", "artillery", "crate", "drone", "vehicle" };
const float kInPlace = 45.0f;               // metres from where he should be
const float kNear = 120.0f;                 // metres from a way or a place of the plan: an enemy there is one of this step
const float kPace = 4.5f;                   // metres a second, with what stands in the way

float apart(const Point& a, const Point& b) { return std::sqrt((a.x - b.x) * (a.x - b.x) + (a.z - b.z) * (a.z - b.z)); }

int numbered(const char* const* names, int count, const std::string& name)
{
    for (int i = 0; i < count; ++i)
        if (name == names[i])
            return i;
    return -1;
}

} // anonymous namespace

const char* triggerName(int trigger) { return trigger >= 0 && trigger < kTriggers ? kTriggerNames[trigger] : ""; }
const char* toolName(int tool) { return tool >= 0 && tool < kTools ? kToolNames[tool] : ""; }

std::string write(const Plan& plan)
{
    std::ostringstream out;
    std::string name = plan.name.substr(0, 40);
    for (char& one : name)
        if (static_cast<unsigned char>(one) < ' ')
            one = ' ';
    out << "plan 1 " << plan.instead << ' ' << name << '\n';
    for (const Step& step : plan.steps)
    {
        out << "step " << triggerName(step.when) << ' ' << step.flag << ' ' << step.seconds << '\n';
        for (const Part& part : step.parts)
        {
            out << "part " << toolName(part.tool) << ' ' << part.squad;
            for (const Point& point : part.path)
                out << ' ' << static_cast<int>(std::floor(point.x + 0.5f)) << ' ' << static_cast<int>(std::floor(point.z + 0.5f));
            out << '\n';
        }
    }
    return out.str();
}

bool read(const std::string& text, Plan& plan)
{
    std::istringstream in(text);
    std::string line, word;
    Plan next;
    int version = 0;
    if (!std::getline(in, line))
        return false;
    {
        std::istringstream first(line);
        if (!(first >> word >> version >> next.instead) || word != "plan")
            return false;
        std::getline(first, next.name);
        next.name.erase(0, next.name.find_first_not_of(' ') == std::string::npos ? next.name.size() : next.name.find_first_not_of(' '));
    }
    while (std::getline(in, line))
    {
        std::istringstream words(line);
        if (!(words >> word))
            continue;
        std::string what;
        words >> what;
        if (word == "step")
        {
            Step step;
            const int when = numbered(kTriggerNames, kTriggers, what);
            words >> step.flag >> step.seconds;
            step.when = when < 0 ? OnSignal : static_cast<Trigger>(when);
            next.steps.push_back(step);
        }
        else if (word == "part" && !next.steps.empty())
        {
            Part part;
            const int tool = numbered(kToolNames, kTools, what);
            Point point;
            words >> part.squad;
            while (part.path.size() <= kCorners && words >> point.x >> point.z)
                part.path.push_back(point);
            if (tool < 0 || part.path.empty())
                continue;
            part.tool = static_cast<Tool>(tool);
            next.steps.back().parts.push_back(part);
        }
    }
    plan = next;
    return true;
}

bool fits(const Plan& plan, float half, std::string& why)
{
    why = plan.steps.empty() ? "empty" : plan.steps.size() > kSteps ? "steps" : plan.instead >= static_cast<int>(plan.steps.size()) || !plan.instead ? "instead" : "";
    bool some = false;
    for (const Step& step : plan.steps)
    {
        if (step.parts.size() > kParts)
            why = "parts";
        if (step.seconds < 0 || step.seconds > 3600)
            why = "delay";
        for (const Part& part : step.parts)
        {
            some = true;
            if (part.squad < 0 || part.squad > kSquads)
                why = "squad";
            if (part.path.empty() || part.path.size() > kCorners || (part.tool != Arrow && part.path.size() != 1))
                why = "path";
            for (const Point& point : part.path)
                if (!(std::fabs(point.x) <= half && std::fabs(point.z) <= half))        // also for what is no number
                    why = "place";
        }
    }
    if (why.empty() && !some)
        why = "empty";
    return why.empty();
}

float metresOf(const Part& part)
{
    float metres = 0.0f;
    for (std::size_t i = 1; i < part.path.size(); ++i)
        metres += apart(part.path[i - 1], part.path[i]);
    return metres;
}

int secondsOf(const Step& step)
{
    float most = 0.0f;
    for (const Part& part : step.parts)
        most = (std::max)(most, part.tool == Arrow ? metresOf(part) : 0.0f);
    return static_cast<int>(most / kPace + 0.5f);
}

void Runner::begin(const Plan& plan)
{
    stop();
    m_plan = plan;
    m_there = !plan.steps.empty();
}

int Runner::last() const
{
    const int all = static_cast<int>(m_plan.steps.size());
    return m_plan.instead > 0 && m_plan.instead == all - 1 ? all - 1 : all;
}

bool Runner::begins(const Step& next, const Field& now) const
{
    if (now.signal)
        return true;                        // he does not have to wait for his own plan
    switch (next.when)
    {
    case OnSignal:
        return false;
    case OnTaken:
    case OnLost:
    {
        const std::map<int, int>::const_iterator flag = now.flags.find(next.flag);
        return flag != now.flags.end() && (flag->second == now.team) == (next.when == OnTaken);
    }
    case OnDelay:
        return now.time - m_since >= next.seconds;
    case OnPlaced:
    {
        bool any = false;
        for (const Part& part : m_plan.steps[m_step].parts)
        {
            if (part.tool > Meet)
                continue;
            for (int squad = part.squad ? part.squad : 1; squad <= (part.squad ? part.squad : kSquads); ++squad)
                if (now.squads[squad].there)
                {
                    any = true;
                    if (apart(now.squads[squad].at, part.goal()) > kInPlace)
                        return false;
                }
        }
        return any;
    }
    case OnSpotted:
        for (const Point& enemy : now.spotted)
            for (const Part& part : m_plan.steps[m_step].parts)
                for (const Point& point : part.path)
                    if (apart(enemy, point) <= kNear)
                        return true;
        return false;
    default:
        return false;
    }
}

int Runner::look(const Field& now)
{
    if (!m_there || m_step + 1 >= last() || m_step >= last())
        return -1;
    if (m_step < 0 ? !now.signal : !begins(m_plan.steps[m_step + 1], now))
        return -1;
    m_since = now.time;
    return ++m_step;
}

bool Runner::fails(const Field& now)
{
    if (!m_there || m_step < 0 || m_plan.instead <= 0 || m_step == m_plan.instead)
        return false;
    m_step = m_plan.instead;
    m_since = now.time;
    return true;
}

const Next* Chain::look(const Field& now, int squad)
{
    if (!m_on || m_next.empty() || squad < 1 || squad > kSquads)
        return 0;
    const Point& goal = m_now.part.goal();
    const Field::Squad& his = now.squads[squad];
    const float x = his.at.x - goal.x, z = his.at.z - goal.z;
    const bool there = his.there && x * x + z * z < 45.0f * 45.0f;
    const std::map<int, int>::const_iterator flag = now.flags.find(m_now.flag);
    const bool attacks = m_now.part.tool == Arrow && flag != now.flags.end();
    const bool ours = attacks && flag->second == now.team;
    if (!m_known)
    {
        m_known = true;
        m_ours = ours;
    }
    if (!there || now.time < m_there)
        m_there = -1.0;
    else if (m_there < 0.0)
        m_there = now.time;
    const double stays = m_now.part.tool == Position || m_now.part.tool == Watch ? 20.0 : 3.0;
    const bool taken = ours && !m_ours;             // whoever took it, and wherever its leader is by now
    const float east = his.to.x - goal.x, north = his.to.z - goal.z;
    const bool lies = his.told && east * east + north * north < 60.0f * 60.0f;
    const bool gone = m_lay && !lies;               // taken off them: a place that they cannot reach would keep all the others waiting
    m_lay = m_lay || lies;
    if (!taken && !gone && (m_there < 0.0 || now.time - m_there < stays || (attacks && !ours)))
        return 0;
    const Next next = m_next.front();
    m_next.erase(m_next.begin());
    begins(next);
    return &m_now;
}

} // namespace plan
} // namespace hfe
} // namespace dice
