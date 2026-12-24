// [CHOSEN, not recovered] docs/battle-plan.md. The second face of the page of the commander (ModernMenuCommand.h): he draws what each squad does, step after step,
// keeps such plans for a level and lets one of them run. Whoever has a part in it sees it on the same map.
#if defined(BF2_MODERN_MENU_UI)              // Menu/Modern/ModernMenu.cmake; nothing in the engine's own objects
#include "ModernMenuCommand.h"
#include "ModernMenuWords.h"

#include "../../Game/Pages/PageContents.h"

#include <algorithm>
#include <cmath>
#include <cstdio>

namespace modernmenu {

using dice::hfe::pages::contents;


using namespace dice::hfe::plan;

namespace {

bool operator==(const ShownDuty2& a, const ShownDuty2& b) { return a.icon == b.icon && a.text == b.text; }
template <class T> bool sameAs(const std::vector<T>& a, const std::vector<T>& b)
{
    bool all = a.size() == b.size();
    for (std::size_t i = 0; all && i < a.size(); ++i)
        all = a[i] == b[i];
    return all;
}
bool operator==(const ShownStep& a, const ShownStep& b)
{
    return a.number == b.number && a.title == b.title && a.about == b.about && a.tone == b.tone && a.chosen == b.chosen && a.on == b.on && a.past == b.past && sameAs(a.parts, b.parts);
}
bool operator==(const ShownKept& a, const ShownKept& b) { return a.name == b.name && a.about == b.about && a.chosen == b.chosen; }
bool operator==(const ShownTool& a, const ShownTool& b) { return a.icon == b.icon && a.name == b.name && a.armed == b.armed && a.off == b.off; }

template <class T> void change(std::vector<T>& where, std::vector<T>& with, Rml::DataModelHandle& model, const char* name)
{
    if (sameAs(where, with))
        return;
    where.swap(with);
    model.DirtyVariable(name);
}

const char* const kIcons[kTools] = { "go", "defend", "cover", "regroup", "artillery", "crate", "drone", "vehicle" };

// What there is to draw with, out of contents.con.
std::vector<int> toolsNow()
{
    std::vector<int> tools;
    for (const std::string& name : contents().list("plan.tools"))
        for (int i = 0; i < kTools; ++i)
            if (name == kIcons[i])
                tools.push_back(i);
    return tools;
}

Rml::String picture(const std::string& name) { return "image( \"images/order_" + name + ".png\" contain center center )"; }
double apart(double x, double z, const Point& point) { return std::hypot(point.x - x, point.z - z); }

double apartFrom(double x, double z, const Part& part)          // from the whole of a way
{
    double least = apart(x, z, part.path.front());
    for (std::size_t i = 1; i < part.path.size(); ++i)
    {
        const Point& a = part.path[i - 1];
        const Point& b = part.path[i];
        const double wide = b.x - a.x, high = b.z - a.z, all = wide * wide + high * high;
        const double at = all > 0.0 ? std::max(0.0, std::min(1.0, ((x - a.x) * wide + (z - a.z) * high) / all)) : 0.0;
        least = std::min(least, std::hypot(a.x + at * wide - x, a.z + at * high - z));
    }
    return least;
}

// A hand is not steady: only the corners that matter, and no more than the server takes.
std::vector<Point> plain(const std::vector<Point>& line)
{
    std::vector<Point> all = line;
    while (all.size() > 2)
    {
        std::size_t least = 0;
        double worth = 1.0e9;
        for (std::size_t i = 1; i + 1 < all.size(); ++i)
        {
            Part beside;
            beside.path = { all[i - 1], all[i + 1] };
            const double away = apartFrom(all[i].x, all[i].z, beside);
            if (away < worth)
            {
                worth = away;
                least = i;
            }
        }
        if (worth > 9.0 && all.size() <= 6)
            break;
        all.erase(all.begin() + least);
    }
    return all;
}

Point pointAt(double x, double z)
{
    Point one;
    one.x = static_cast<float>(x);
    one.z = static_cast<float>(z);
    return one;
}

} // anonymous namespace

std::string CommandPage::placeAt(double x, double z) const
{
    std::string name;
    double nearest = 130.0;
    if (m_spawn.card)
        for (const CardFlag& flag : m_spawn.card->flags)
        {
            const double away = std::hypot(flag.told.x - x, flag.told.z - z);
            if (away < nearest)
            {
                nearest = away;
                name = flag.name;
            }
        }
    return name.empty() ? m_text("plan.point") : name;
}

std::string CommandPage::wordsOf(const Part& part) const
{
    std::string who = m_text("plan.everybody"), key = std::string("plan.") + toolName(part.tool);
    for (const CommandSquad& squad : m_now.squads)
        if (squad.number == part.squad)
            who = squad.name;
    if (part.squad && who == m_text("plan.everybody"))
        who = std::to_string(part.squad);
    if (part.tool == Arrow && m_spawn.card)
        for (const CardFlag& flag : m_spawn.card->flags)
            if (apart(flag.told.x, flag.told.z, part.goal()) < 45.0 && flag.team != m_now.side)
                key = "plan.attack";
    return filled(filled(m_text(key), "#1", who), "#2", placeAt(part.goal().x, part.goal().z));
}

std::string CommandPage::titleOf(const Plan& plan, int step) const
{
    if (step == plan.instead)
        return m_text("plan.title.instead");
    const Step& one = plan.steps[step];
    const std::string text = m_text(std::string("plan.title.") + (step ? triggerName(one.when) : "signal"));
    if (step && one.when == OnDelay)
        return filled(text, "#", std::to_string(one.seconds));
    std::string flag = "?";
    if (m_spawn.card)
        for (const CardFlag& each : m_spawn.card->flags)
            if (each.told.id == one.flag)
                flag = each.name;
    return filled(text, "#", flag);
}

void CommandPage::bindPlan(Rml::DataModelConstructor& model)
{
    if (auto one = model.RegisterStruct<ShownDuty2>())
    {
        one.RegisterMember("icon", &ShownDuty2::icon);
        one.RegisterMember("text", &ShownDuty2::text);
    }
    model.RegisterArray<std::vector<ShownDuty2>>();
    if (auto one = model.RegisterStruct<ShownStep>())
    {
        one.RegisterMember("number", &ShownStep::number);
        one.RegisterMember("title", &ShownStep::title);
        one.RegisterMember("about", &ShownStep::about);
        one.RegisterMember("tone", &ShownStep::tone);
        one.RegisterMember("chosen", &ShownStep::chosen);
        one.RegisterMember("on", &ShownStep::on);
        one.RegisterMember("past", &ShownStep::past);
        one.RegisterMember("parts", &ShownStep::parts);
    }
    model.RegisterArray<std::vector<ShownStep>>();
    if (auto one = model.RegisterStruct<ShownKept>())
    {
        one.RegisterMember("name", &ShownKept::name);
        one.RegisterMember("about", &ShownKept::about);
        one.RegisterMember("chosen", &ShownKept::chosen);
    }
    model.RegisterArray<std::vector<ShownKept>>();
    model.Bind("planning", &m_planning);
    model.Bind("planSteps", &m_steps);
    model.Bind("planKept", &m_kept);
    model.Bind("planWhens", &m_whens);
    model.Bind("planTools", &m_planTools);
    model.Bind("planFors", &m_fors);
    model.Bind("planWhenTitle", &m_whenTitle);
    model.Bind("planHint", &m_planHint);
    model.Bind("planGo", &m_planGo);
    model.Bind("planOn", &m_planOn);
    model.Bind("planIsOn", &m_isOn);
    model.Bind("planAtEnd", &m_atEnd);

    const auto place = [](const Rml::VariantList& told) { return told.empty() ? -1 : told[0].Get<int>(); };
    const auto truth = [](const Rml::VariantList& told) { return !told.empty() && told[0].Get<bool>(); };
    const auto on = [this, &model](const char* name, std::function<void(Rml::Event&, const Rml::VariantList&)> does) {
        model.BindEventCallback(name, [this, does](Rml::DataModelHandle, Rml::Event& event, const Rml::VariantList& told) {
            if (!m_now.commands)
                return;
            m_game.sound("buttonPress");
            does(event, told);
            fill();
        });
    };
    on("planView", [this, truth](Rml::Event&, const Rml::VariantList& told) { planView(truth(told)); });
    on("planStep", [this, place](Rml::Event&, const Rml::VariantList& told) { m_step = std::max(0, std::min(place(told), static_cast<int>(m_plan.steps.size()) - 1)); });
    on("planDrop", [this, place](Rml::Event& event, const Rml::VariantList& told) {
        event.StopPropagation();                // the line below would choose it
        const int at = place(told);
        if (at < 0 || at >= static_cast<int>(m_plan.steps.size()) || m_plan.steps.size() < 2)
            return;
        m_plan.steps.erase(m_plan.steps.begin() + at);
        m_plan.instead = m_plan.instead == at ? -1 : m_plan.instead > at ? m_plan.instead - 1 : m_plan.instead;
        m_step = std::min(m_step, static_cast<int>(m_plan.steps.size()) - 1);
        keepPlan();
    });
    on("planAdd", [this, truth](Rml::Event&, const Rml::VariantList& told) {
        if (m_plan.steps.size() >= kSteps || (truth(told) && m_plan.instead > 0))
        {
            m_step = m_plan.instead > 0 && truth(told) ? m_plan.instead : m_step;
            return;
        }
        Step step;
        step.when = OnTaken;
        // Most plans go on once the first aim of the step before has fallen.
        const int before = m_plan.instead > 0 ? m_plan.instead - 1 : static_cast<int>(m_plan.steps.size()) - 1;
        if (m_spawn.card && before >= 0)
            for (const Part& part : m_plan.steps[before].parts)
                for (const CardFlag& flag : m_spawn.card->flags)
                    if (step.flag < 0 && apart(flag.told.x, flag.told.z, part.goal()) < 45.0 && flag.team != m_now.side)
                        step.flag = flag.told.id;
        if (step.flag < 0)
            step.when = OnPlaced;
        if (truth(told))
        {
            m_plan.steps.push_back(step);
            m_plan.instead = m_step = static_cast<int>(m_plan.steps.size()) - 1;
        }
        else
        {
            m_plan.steps.insert(m_plan.steps.begin() + before + 1, step);
            m_plan.instead += m_plan.instead > 0;
            m_step = before + 1;
        }
        keepPlan();
    });
    on("planWhen", [this, place](Rml::Event&, const Rml::VariantList& told) { changeWhen(static_cast<Trigger>(std::max(0, std::min(place(told), kTriggers - 1)))); });
    on("planTool", [this, place](Rml::Event&, const Rml::VariantList& told) {
        const std::vector<int> tools = toolsNow();
        const int chosen = place(told) >= 0 && place(told) < static_cast<int>(tools.size()) ? tools[place(told)] : -1;
        m_planTool = m_planTool == chosen ? -1 : chosen;
        planView(true);
    });
    on("planFor", [this, place](Rml::Event&, const Rml::VariantList& told) {
        const int at = place(told);
        if (at >= 0 && at <= static_cast<int>(m_now.squads.size()))
            m_for = at < static_cast<int>(m_now.squads.size()) ? m_now.squads[at].number : 0;
        if (m_planTool < 0)
            m_planTool = Arrow;
        planView(true);
    });
    on("planOpen", [this, place](Rml::Event&, const Rml::VariantList& told) { openPlan(place(told)); });
    on("planNew", [this](Rml::Event&, const Rml::VariantList&) {
        m_plan = Plan();
        m_plan.steps.resize(1);
        m_plan.name = filled(m_text("plan.name"), "#", std::to_string(m_files.size() + 1));
        m_file = -1;
        m_step = 0;
        m_planTool = Arrow;
        planView(true);
    });
    on("planCopy", [this](Rml::Event&, const Rml::VariantList&) {
        m_plan.name = filled(m_text("plan.name"), "#", std::to_string(m_files.size() + 1));
        m_file = -1;
        keepPlan();
    });
    on("planErase", [this](Rml::Event&, const Rml::VariantList&) {
        if (m_file < 0 || m_file >= static_cast<int>(m_files.size()) || m_files[m_file].ofMod)
        {
            m_plan.steps.assign(1, Step());
            m_plan.instead = -1;
            m_step = 0;
            return;
        }
        m_files.erase(m_files.begin() + m_file);
        m_game.planKeep(m_files);
        m_file = -1;
        openPlan(0);
    });
    on("planGo", [this](Rml::Event&, const Rml::VariantList&) {
        std::string why;
        if (m_isOn && !m_atEnd)
            m_game.planSay(1, m_plan);              // plan::Signal
        else if (!m_isOn && fits(m_plan, 8192.0f, why))
            m_game.planSay(0, m_plan);              // plan::Begin
        m_next = 0.0;
    });
    on("planStop", [this](Rml::Event&, const Rml::VariantList&) {
        m_game.planSay(3, m_plan);                  // plan::Stop
        m_next = 0.0;
    });
}

void CommandPage::planView(bool on)
{
    m_planning = on && m_now.commands && m_now.plans;
    m_model.DirtyVariable("planning");
    m_order = m_tool = -1;
    if (m_planning && !m_filesRead)
    {
        m_filesRead = true;
        m_files = m_game.planFiles();
        if (m_plan.steps.empty())
            openPlan(0);
    }
    if (m_planning && m_planTool >= 0)
        m_card.draws([this](int phase, double x, double z) { drawn(phase, x, z); });
    else
        m_card.draws(std::function<void(int, double, double)>());
    m_line.clear();
}

void CommandPage::openPlan(int place)
{
    m_step = 0;
    m_file = place >= 0 && place < static_cast<int>(m_files.size()) ? place : -1;
    if (m_file >= 0 && read(m_files[m_file].text, m_plan) && !m_plan.steps.empty())
        return;
    m_file = -1;
    m_plan = Plan();
    m_plan.steps.resize(1);
    m_plan.name = filled(m_text("plan.name"), "#", std::to_string(m_files.size() + 1));
}

// One of the mod stays as it is: what he changes is a plan of his own.
void CommandPage::keepPlan()
{
    std::string why;
    if (m_file >= 0 && m_files[m_file].ofMod)
    {
        m_plan.name = filled(m_text("plan.name"), "#", std::to_string(m_files.size() + 1));
        m_file = -1;
    }
    if (!fits(m_plan, 8192.0f, why))
        return;                                 // nothing is drawn yet
    if (m_file < 0)
    {
        m_file = 0;
        m_files.insert(m_files.begin(), Game::PlanFile());
    }
    m_files[m_file].name = m_plan.name;
    m_files[m_file].text = write(m_plan);
    m_game.planKeep(m_files);
}

void CommandPage::changeWhen(Trigger when)
{
    if (m_step <= 0 || m_step >= static_cast<int>(m_plan.steps.size()) || m_step == m_plan.instead)
        return;
    Step& step = m_plan.steps[m_step];
    const bool again = step.when == when;
    step.when = when;
    if (when == OnDelay && again)               // the same button again: the next time, the next flag
    {
        const std::vector<std::string>& waits = contents().list("plan.waits");
        std::size_t at = 0;
        while (at < waits.size() && std::atoi(waits[at].c_str()) <= step.seconds)
            ++at;
        if (!waits.empty())
            step.seconds = std::max(1, std::min(3600, std::atoi(waits[at % waits.size()].c_str())));
    }
    if ((when == OnTaken || when == OnLost) && m_spawn.card && !m_spawn.card->flags.empty())
    {
        const std::vector<CardFlag>& flags = m_spawn.card->flags;
        std::size_t at = 0;
        while (at < flags.size() && flags[at].told.id != step.flag)
            ++at;
        step.flag = flags[at == flags.size() ? 0 : again ? (at + 1) % flags.size() : at].told.id;
    }
    keepPlan();
}

void CommandPage::drawn(int phase, double x, double z)
{
    if (!m_planning || m_planTool < 0 || m_step >= static_cast<int>(m_plan.steps.size()))
        return;
    if (phase == 0)
        m_line.clear();
    if (phase < 2)
    {
        if (m_line.empty() || apart(x, z, m_line.back()) > 12.0)
            m_line.push_back(pointAt(x, z));
        if (m_planTool == Arrow)
            fillMap(), fillPlan();
        return;
    }
    m_line.push_back(pointAt(x, z));
    Point end = m_line.back();
    double nearest = contents().number("plan.flagWithin");
    if (m_spawn.card)
        for (const CardFlag& flag : m_spawn.card->flags)
            if (std::hypot(flag.told.x - x, flag.told.z - z) < nearest)
            {
                nearest = std::hypot(flag.told.x - x, flag.told.z - z);
                end = pointAt(flag.told.x, flag.told.z);
            }
    Part part;
    part.tool = static_cast<Tool>(m_planTool);
    part.squad = part.tool <= Meet ? m_for : 0;
    part.path = m_planTool == Arrow ? plain(m_line) : std::vector<Point>(1, end);
    part.path.back() = end;
    m_line.clear();
    std::vector<Part>& parts = m_plan.steps[m_step].parts;
    if (part.tool == Arrow && metresOf(part) < contents().number("plan.shortest"))
    {
        fill();
        return;
    }
    // One thing to do for each squad in a step: the new one takes the place of the old one.
    if (part.tool <= Meet && part.squad)
        parts.erase(std::remove_if(parts.begin(), parts.end(), [&part](const Part& one) { return one.tool <= Meet && one.squad == part.squad; }), parts.end());
    if (parts.size() < kParts)
        parts.push_back(part);
    m_game.sound("buttonPress");
    keepPlan();
    // The next squad that has nothing to do yet is the next one to be drawn for.
    if (part.tool <= Meet && m_for)
        for (const CommandSquad& squad : m_now.squads)
            if (std::none_of(parts.begin(), parts.end(), [&squad](const Part& one) { return one.tool <= Meet && one.squad == squad.number; }))
            {
                m_for = squad.number;
                break;
            }
    fill();
}

bool CommandPage::erased(double x, double z)
{
    if (m_step >= static_cast<int>(m_plan.steps.size()))
        return false;
    std::vector<Part>& parts = m_plan.steps[m_step].parts;
    int which = -1;
    double nearest = 45.0;
    for (std::size_t i = 0; i < parts.size(); ++i)
        if (apartFrom(x, z, parts[i]) < nearest)
        {
            nearest = apartFrom(x, z, parts[i]);
            which = static_cast<int>(i);
        }
    if (which < 0)                              // nothing there: the tool goes
    {
        m_planTool = -1;
        planView(true);
        fill();
        return true;
    }
    parts.erase(parts.begin() + which);
    m_game.sound("buttonPress");
    keepPlan();
    fill();
    return true;
}

void CommandPage::showPlan(const Plan& plan, int looked, bool whole)
{
    std::vector<CardWay> ways;
    std::vector<CardMark> marks;
    for (std::size_t i = 0; i < plan.steps.size(); ++i)
        for (const Part& part : plan.steps[i].parts)
        {
            const int step = whole ? static_cast<int>(i) + 1 : looked + 1;
            const bool faint = whole && static_cast<int>(i) != looked;
            const std::string who = part.tool <= Meet && part.squad ? std::to_string(part.squad) : std::string();
            if (part.tool == Arrow)
            {
                CardWay way;
                for (const Point& point : part.path)
                    way.path.push_back(std::make_pair(point.x, point.z));
                way.step = step;
                way.faint = faint;
                way.label = who;
                ways.push_back(way);
                continue;
            }
            CardMark mark;
            mark.x = part.goal().x;
            mark.z = part.goal().z;
            mark.icon = kIcons[part.tool];
            mark.metres = part.tool == Artillery ? 40.0 : part.tool == Position ? 35.0 : part.tool == Drone ? 100.0 : 0.0;
            mark.label = who;
            mark.step = step;
            mark.faint = faint;
            marks.push_back(mark);
        }
    if (m_line.size() > 1)
    {
        CardWay way;
        for (const Point& point : plain(m_line))
            way.path.push_back(std::make_pair(point.x, point.z));
        way.step = m_step + 1;
        ways.push_back(way);
    }
    airWays(ways, marks);
    m_card.ways(ways, marks);
}

void CommandPage::fillPlan()
{
    m_onNow = m_game.planNow();
    const bool on = !m_onNow.plan.steps.empty();
    put(m_isOn, on, "planIsOn");
    put(m_mayPlan, m_now.commands && m_now.plans, "cmdMayPlan");
    if (m_planning && !m_mayPlan)
        planView(false);
    const Plan& shown = m_planning && !(on && m_onNow.whole) ? m_plan : m_onNow.plan;       // while one runs that is the one to look at
    const bool running = &shown == &m_onNow.plan && on;
    const int last = static_cast<int>(shown.steps.size()) - (shown.instead > 0 ? 1 : 0);
    put(m_atEnd, on && m_onNow.step + 1 >= last, "planAtEnd");
    if (m_planning || on)
        showPlan(shown, running ? std::max(0, m_onNow.step) : m_step, !running || m_onNow.whole);       // without one fillMap() has its lines there

    std::vector<ShownStep> steps;
    for (std::size_t i = 0; i < shown.steps.size() && (m_planning || on); ++i)
    {
        const Step& step = shown.steps[i];
        ShownStep one;
        one.number = std::to_string(i + 1);
        one.tone = static_cast<int>(i) + 1;
        one.title = titleOf(shown, static_cast<int>(i));
        const int seconds = secondsOf(step);
        char time[24];
        std::snprintf(time, sizeof time, "%d:%02d", seconds / 60, seconds % 60);
        one.about = seconds ? filled(m_text("plan.about"), "#", time) : m_text("plan.stay");
        one.on = running && static_cast<int>(i) == m_onNow.step;
        one.past = running && static_cast<int>(i) < m_onNow.step;
        one.chosen = !running && static_cast<int>(i) == m_step;
        for (const Part& part : step.parts)
        {
            ShownDuty2 duty;
            duty.icon = picture(part.tool == Arrow ? "attack" : kIcons[part.tool]);
            duty.text = wordsOf(part);
            one.parts.push_back(duty);
        }
        if (step.parts.empty())
        {
            ShownDuty2 duty;
            duty.text = m_text("plan.empty");
            one.parts.push_back(duty);
        }
        steps.push_back(one);
    }
    change(m_steps, steps, m_model, "planSteps");
    put(m_planOn, Rml::String(on && !m_planning ? filled(m_text("plan.on"), "#", m_onNow.step >= 0 ? titleOf(m_onNow.plan, m_onNow.step) : m_text("plan.title.signal")) : std::string()), "planOn");

    std::vector<ShownTool> whens, tools, fors;
    std::vector<ShownKept> kept;
    if (m_planning)
    {
        const bool may = !running && m_step > 0 && m_step < static_cast<int>(m_plan.steps.size()) && m_step != m_plan.instead;
        for (int i = 0; may && i < kTriggers; ++i)
        {
            ShownTool one;
            const Step& step = m_plan.steps[m_step];
            one.name = filled(m_text(std::string("plan.") + triggerName(i)), "#", std::to_string(step.seconds));
            one.armed = step.when == i;
            whens.push_back(one);
        }
        for (const int i : toolsNow())
        {
            ShownTool one;
            one.name = m_text(std::string("plan.tool.") + toolName(i));
            one.icon = picture(kIcons[i]);
            one.armed = m_planTool == i;
            tools.push_back(one);
        }
        for (const CommandSquad& squad : m_now.squads)
        {
            ShownTool one;
            one.name = std::to_string(squad.number);
            one.armed = m_for == squad.number;
            fors.push_back(one);
        }
        ShownTool all;
        all.name = m_text("plan.all");
        all.armed = m_for == 0;
        fors.push_back(all);
        for (std::size_t i = 0; i < m_files.size() && kept.size() < 6; ++i)
        {
            Plan plan;
            read(m_files[i].text, plan);
            ShownKept one;
            one.name = m_files[i].name;
            one.about = filled(filled(m_text(plan.steps.size() == 1 ? "plan.keptAbout1" : "plan.keptAbout"), "#1", std::to_string(plan.steps.size())), "#2", m_text(m_files[i].ofMod ? "plan.ofMod" : "plan.mine"));
            one.chosen = static_cast<int>(i) == m_file;
            kept.push_back(one);
        }
    }
    change(m_whens, whens, m_model, "planWhens");
    change(m_planTools, tools, m_model, "planTools");
    change(m_fors, fors, m_model, "planFors");
    change(m_kept, kept, m_model, "planKept");
    put(m_whenTitle, Rml::String(filled(m_text("plan.when"), "#", std::to_string(m_step + 1))), "planWhenTitle");
    put(m_planHint, Rml::String(m_text(m_planTool < 0 ? "plan.hint.none" : m_planTool == Arrow ? "plan.hint.arrow" : "plan.hint.place")), "planHint");
    std::string why;
    put(m_planGo, Rml::String(on ? m_text(m_atEnd ? "plan.over" : "plan.next") : m_planning && fits(m_plan, 8192.0f, why) ? m_text("plan.begin") : std::string()), "planGo");
}

} // namespace modernmenu
#endif
