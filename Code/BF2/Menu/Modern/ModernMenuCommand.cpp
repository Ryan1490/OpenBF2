// [CHOSEN, not recovered] See ModernMenuCommand.h and docs/commander.md.
#if defined(BF2_MODERN_MENU_UI)              // Menu/Modern/ModernMenu.cmake; nothing in the engine's own objects
#include "ModernMenuCommand.h"
#include "ModernMenuWords.h"

#include <algorithm>
#include <cmath>
#include <cstdio>

namespace modernmenu {
namespace {

bool operator==(const ShownBar& a, const ShownBar& b) { return a.part == b.part && a.state == b.state; }
template <class T> bool sameAs(const std::vector<T>& a, const std::vector<T>& b)
{
    bool all = a.size() == b.size();
    for (std::size_t i = 0; all && i < a.size(); ++i)
        all = a[i] == b[i];
    return all;
}
bool operator==(const ShownTroop& a, const ShownTroop& b)
{
    return a.number == b.number && a.name == b.name && a.count == b.count && a.told == b.told && a.tone == b.tone && a.chosen == b.chosen && a.own == b.own && sameAs(a.bars, b.bars);
}
bool operator==(const ShownWish& a, const ShownWish& b)
{
    return a.icon == b.icon && a.name == b.name && a.told == b.told && a.yes == b.yes && a.advice == b.advice && a.placed == b.placed;
}
bool operator==(const ShownTool& a, const ShownTool& b)
{
    return a.icon == b.icon && a.name == b.name && a.told == b.told && a.key == b.key && a.part == b.part && a.tone == b.tone && a.armed == b.armed && a.off == b.off;
}
bool operator==(const ShownCamera& a, const ShownCamera& b)
{
    return a.name == b.name && a.told == b.told && a.age == b.age && a.seen == b.seen && a.alarm == b.alarm && a.squad == b.squad && a.man == b.man;
}
bool operator==(const ShownSite& a, const ShownSite& b) { return a.name == b.name && a.told == b.told && a.tone == b.tone && a.wanted == b.wanted; }
bool operator==(const ShownEntry& a, const ShownEntry& b) { return a.at == b.at && a.who == b.who && a.text == b.text && a.tone == b.tone; }

const double kPause = 0.2;                      // seconds between two looks at the match
const double kSaid = 3.0;                       // seconds: what he has sent stands below the map
const std::size_t kLabels = 4;                  // squads that say on the map what they do

struct Order { const char* icon; const char* name; int deed; bool placed; };       // deed: orders::Deed
const Order kOrders[] = { { "attack", "command.attack", 0, true }, { "defend", "command.defend", 1, true }, { "go", "command.go", 2, true },
                          { "destroy", "command.destroy", 7, true }, { "regroup", "command.regroup", 5, false }, { "hold", "command.hold", 4, false } };
const int kDefault[2] = { 0, 1 };               // an enemy flag, his own

Rml::String picture(const std::string& name) { return "image( \"images/order_" + name + ".png\" contain center center )"; }
Rml::String percent(double part) { return std::to_string(static_cast<int>(std::lround(100.0 * std::max(0.0, std::min(1.0, part))))) + "%"; }
std::string joined(const std::string& a, const std::string& b) { return a.empty() ? b : b.empty() ? a : a + " \xC2\xB7 " + b; }

} // anonymous namespace

template <class T> void CommandPage::put(std::vector<T>& where, std::vector<T>& with, const char* name)
{
    if (sameAs(where, with))
        return;
    where.swap(with);
    m_model.DirtyVariable(name);
}

void CommandPage::bind(Rml::DataModelConstructor& model)
{
    if (auto one = model.RegisterStruct<ShownBar>())
    {
        one.RegisterMember("part", &ShownBar::part);
        one.RegisterMember("state", &ShownBar::state);
    }
    model.RegisterArray<std::vector<ShownBar>>();
    if (auto one = model.RegisterStruct<ShownTroop>())
    {
        one.RegisterMember("number", &ShownTroop::number);
        one.RegisterMember("name", &ShownTroop::name);
        one.RegisterMember("count", &ShownTroop::count);
        one.RegisterMember("told", &ShownTroop::told);
        one.RegisterMember("tone", &ShownTroop::tone);
        one.RegisterMember("chosen", &ShownTroop::chosen);
        one.RegisterMember("own", &ShownTroop::own);
        one.RegisterMember("bars", &ShownTroop::bars);
    }
    model.RegisterArray<std::vector<ShownTroop>>();
    if (auto one = model.RegisterStruct<ShownWish>())
    {
        one.RegisterMember("icon", &ShownWish::icon);
        one.RegisterMember("name", &ShownWish::name);
        one.RegisterMember("told", &ShownWish::told);
        one.RegisterMember("yes", &ShownWish::yes);
        one.RegisterMember("advice", &ShownWish::advice);
        one.RegisterMember("placed", &ShownWish::placed);
    }
    model.RegisterArray<std::vector<ShownWish>>();
    if (auto one = model.RegisterStruct<ShownTool>())
    {
        one.RegisterMember("icon", &ShownTool::icon);
        one.RegisterMember("name", &ShownTool::name);
        one.RegisterMember("told", &ShownTool::told);
        one.RegisterMember("key", &ShownTool::key);
        one.RegisterMember("part", &ShownTool::part);
        one.RegisterMember("tone", &ShownTool::tone);
        one.RegisterMember("armed", &ShownTool::armed);
        one.RegisterMember("off", &ShownTool::off);
    }
    model.RegisterArray<std::vector<ShownTool>>();
    if (auto one = model.RegisterStruct<ShownSite>())
    {
        one.RegisterMember("name", &ShownSite::name);
        one.RegisterMember("told", &ShownSite::told);
        one.RegisterMember("tone", &ShownSite::tone);
        one.RegisterMember("wanted", &ShownSite::wanted);
    }
    model.RegisterArray<std::vector<ShownSite>>();
    if (auto one = model.RegisterStruct<ShownEntry>())
    {
        one.RegisterMember("at", &ShownEntry::at);
        one.RegisterMember("who", &ShownEntry::who);
        one.RegisterMember("text", &ShownEntry::text);
        one.RegisterMember("tone", &ShownEntry::tone);
    }
    model.RegisterArray<std::vector<ShownEntry>>();

    model.Bind("cmdCommands", &m_commands);
    model.Bind("cmdMayApply", &m_apply);
    model.Bind("cmdMayVote", &m_vote);
    model.Bind("cmdSure", &m_postSure);
    model.Bind("cmdSpeaks", &m_speaks);
    model.Bind("cmdLogOpen", &m_logOpen);
    model.Bind("cmdArms", &m_arms);
    model.Bind("cmdLoose", &m_loose);
    model.Bind("cmdLooseTold", &m_looseTold);
    model.Bind("cmdChief", &m_chief);
    model.Bind("cmdChiefTold", &m_chiefTold);
    model.Bind("cmdWho", &m_who);
    model.Bind("cmdHint", &m_hint);
    model.Bind("cmdAssist", &m_assist);
    model.Bind("cmdSide1", &m_side[0]);
    model.Bind("cmdSide2", &m_side[1]);
    model.Bind("cmdTickets1", &m_tickets[0]);
    model.Bind("cmdTickets2", &m_tickets[1]);
    model.Bind("cmdSquads", &m_troops);
    model.Bind("cmdWishes", &m_wishes);
    model.Bind("cmdTools", &m_tools);
    if (auto one = model.RegisterStruct<ShownNotch>())
    {
        one.RegisterMember("name", &ShownNotch::name);
        one.RegisterMember("on", &ShownNotch::on);
    }
    model.RegisterArray<std::vector<ShownNotch>>();
    if (auto one = model.RegisterStruct<ShownDial>())
    {
        one.RegisterMember("name", &ShownDial::name);
        one.RegisterMember("notches", &ShownDial::notches);
    }
    model.RegisterArray<std::vector<ShownDial>>();
    model.Bind("cmdDials", &m_dials);
    model.Bind("cmdCost", &m_cost);
    model.Bind("cmdNarrow", &m_narrowTools);
    model.BindEventCallback("cmdDial", [this](Rml::DataModelHandle, Rml::Event&, const Rml::VariantList& told) {
        if (told.size() == 2)
            dialTo(told[0].Get<int>(-1), told[1].Get<int>(-1));
    });
    model.Bind("cmdOrders", &m_orders);
    model.Bind("cmdRunning", &m_running);
    model.Bind("cmdSites", &m_sites);
    model.Bind("cmdLog", &m_log);
    model.Bind("cmdMayLive", &m_mayLive);
    model.Bind("cmdNear", &m_near);
    model.Bind("cmdSkyTold", &m_skyTold);
    model.Bind("cmdLooks", &m_looks);
    model.Bind("cmdSheet", &m_sheet);
    model.BindEventCallback("cmdSheetOn", [this](Rml::DataModelHandle handle, Rml::Event&, const Rml::VariantList& told) {
        m_sheet = !told.empty() && told[0].Get<bool>();
        handle.DirtyVariable("cmdSheet");
    });
    model.Bind("cmdMayLook", &m_mayLook);
    model.Bind("cmdEyesKey", &m_eyesKey);
    if (auto one = model.RegisterStruct<ShownCamera>())
    {
        one.RegisterMember("name", &ShownCamera::name);
        one.RegisterMember("told", &ShownCamera::told);
        one.RegisterMember("age", &ShownCamera::age);
        one.RegisterMember("seen", &ShownCamera::seen);
        one.RegisterMember("alarm", &ShownCamera::alarm);
    }
    model.RegisterArray<std::vector<ShownCamera>>();
    model.Bind("cmdWall", &m_wall);
    model.Bind("cmdWallOn", &m_wallOn);
    model.Bind("cmdReach", &m_reach);
    model.Bind("cmdReachTone", &m_reachTone);
    model.Bind("cmdEyesTold", &m_eyesTold);
    model.Bind("cmdFilter", &m_filter);

    bindPlan(model);
    const auto place = [](const Rml::VariantList& told) { return told.empty() ? -1 : told[0].Get<int>(); };
    model.BindEventCallback("cmdSquad", [this, place](Rml::DataModelHandle, Rml::Event& event, const Rml::VariantList& told) {
        const int at = place(told);
        event.StopPropagation();                // its number is in its line
        if (!m_now.commands || at < 0 || at >= static_cast<int>(m_now.squads.size()))
            return;
        m_game.sound("buttonPress");
        if (goesAlong(m_now.squads[at].number))
            return;
        choose(m_now.squads[at].number, told.size() > 1 || event.GetParameter<int>("ctrl_key", 0) != 0);
    });
    model.BindEventCallback("cmdAll", [this](Rml::DataModelHandle, Rml::Event&, const Rml::VariantList&) { allOrNone(); });
    model.BindEventCallback("cmdOrder", [this, place](Rml::DataModelHandle, Rml::Event&, const Rml::VariantList& told) { orderAt(place(told)); });
    model.BindEventCallback("cmdTool", [this, place](Rml::DataModelHandle, Rml::Event&, const Rml::VariantList& told) { toolAt(place(told)); });
    model.BindEventCallback("cmdAnswer", [this, place](Rml::DataModelHandle, Rml::Event&, const Rml::VariantList& told) {
        const int at = place(told);
        const bool yes = told.size() > 1 && told[1].Get<bool>();
        const int advice = static_cast<int>(m_now.advice.size());
        if (at < 0)
            return;
        m_game.sound("buttonPress");
        if (at < advice)
            m_game.commandAdvise(m_now.advice[at].number, yes);
        else if (at - advice < static_cast<int>(m_now.asks.size()))
            m_game.commandAnswer(m_now.asks[at - advice].key, yes);
        m_next = 0.0;
    });
    model.BindEventCallback("cmdSee", [this, place](Rml::DataModelHandle, Rml::Event&, const Rml::VariantList& told) {
        const int at = place(told) - static_cast<int>(m_now.advice.size());
        if (at < 0 || at >= static_cast<int>(m_now.asks.size()))
            return;
        m_game.sound("buttonPress");
        m_card.showAt(m_now.asks[at].x, m_now.asks[at].z);
    });
    model.BindEventCallback("cmdSite", [this, place](Rml::DataModelHandle, Rml::Event&, const Rml::VariantList& told) {
        const int at = place(told);
        if (!m_now.commands || !m_now.speaks || at < 0 || at >= static_cast<int>(m_now.posts.size()) || !m_sites[at].tone)
            return;
        m_game.sound("buttonPress");
        m_game.commandRepair(m_now.posts[at].number);
        m_said = "command.repairs";
        m_sent = -1.0;
        fill();
    });
    model.BindEventCallback("cmdPost", [this](Rml::DataModelHandle, Rml::Event&, const Rml::VariantList&) {
        m_game.sound("buttonPress");
        const bool sure = m_sure;
        m_sure = !m_now.mayApply && !sure;
        if (m_now.mayApply)
            m_game.commandPost(true);
        else if (sure)
            m_now.commands ? m_game.commandPost(false) : m_game.commandVote();
        m_next = 0.0;
        fill();
    });
    model.BindEventCallback("cmdWatch", [this, place](Rml::DataModelHandle, Rml::Event&, const Rml::VariantList& told) {
        const int at = place(told);
        if (at < 0 || at >= static_cast<int>(m_wall.size()))
            return;
        m_game.sound("buttonPress");
        m_picked.assign(1, m_wall[at].squad);
        eyes(m_wall[at].man);
        fill();
    });
    model.BindEventCallback("cmdWallTurn", [this](Rml::DataModelHandle, Rml::Event&, const Rml::VariantList&) {
        m_game.sound("buttonPress");
        m_game.commandWall(!m_wallOn);
    });
    model.BindEventCallback("cmdAim", [this](Rml::DataModelHandle, Rml::Event& event, const Rml::VariantList&) {
        aimed(event.GetParameter<float>("mouse_x", 0.0f), event.GetParameter<float>("mouse_y", 0.0f), event.GetParameter<int>("button", 0) == 1);
    });
    model.BindEventCallback("cmdEyes", [this, place](Rml::DataModelHandle, Rml::Event&, const Rml::VariantList& told) { eyesTurn(place(told)); });
    model.BindEventCallback("cmdFilterTo", [this](Rml::DataModelHandle, Rml::Event&, const Rml::VariantList& told) {
        m_game.sound("buttonPress");
        put(m_filter, Rml::String(m_game.commandFilter(told.empty() ? std::string("day") : told[0].Get<Rml::String>())), "cmdFilter");
    });
    model.BindEventCallback("cmdSpan", [this, place](Rml::DataModelHandle, Rml::Event&, const Rml::VariantList& told) { spanTo(place(told)); });
    model.BindEventCallback("cmdFold", [this](Rml::DataModelHandle, Rml::Event&, const Rml::VariantList&) {
        m_game.sound("buttonPress");
        m_open = m_open.empty() ? "log" : "";
        fill();
    });
}

void CommandPage::opened()
{
    m_order = m_tool = -1;
    m_sure = false;
    m_open.clear();
    m_next = 0.0;
    m_sent = -10.0;
    m_framed = false;
    m_card.presses([this](double x, double z, bool right) { return pressed(x, z, right); });
}

void CommandPage::leaves()
{
    planView(false);
    m_card.ways(std::vector<CardWay>(), std::vector<CardMark>());
    m_card.presses(std::function<bool(double, double, bool)>());
    eyes(-1);
    m_card.live(0.0);
    m_game.commandSky(false, 0.0, 0.0, 0.0, 0.0);
    m_card.people(std::vector<CardPerson>());
    m_card.rings(std::vector<CardRing>());
}

bool CommandPage::back()
{
    if (m_planning)
    {
        const bool armed = m_planTool >= 0;
        m_planTool = -1;
        planView(armed);
        fill();
        return true;
    }
    if (m_eyes >= 0)
    {
        eyes(-1);
        fill();
        return true;
    }
    if (m_order < 0 && m_tool < 0 && m_open.empty())
        return false;
    if (m_order < 0 && m_tool < 0)
        m_open.clear();
    m_order = m_tool = -1;
    fill();
    return true;
}

void CommandPage::allOrNone()
{
    m_game.sound("buttonPress");
    const bool all = chosen().size() == m_now.squads.size();
    m_picked.clear();
    for (const CommandSquad& one : m_now.squads)
        if (!all)
            m_picked.push_back(one.number);
    fill();
}

void CommandPage::orderAt(int at)
{
    if (at < 0 || at >= static_cast<int>(m_orders.size()) || m_orders[at].off)
        return;
    m_game.sound("buttonPress");
    m_tool = -1;
    if (kOrders[at].placed)
        m_order = m_order == at ? -1 : at;
    else
    {
        m_order = -1;
        m_game.commandOrder(chosen(), kOrders[at].deed, 0.0, 0.0);
        m_said = kOrders[at].name;
        m_sent = -1.0;                      // refresh() knows the time
        m_next = 0.0;
    }
    fill();
}

void CommandPage::toolAt(int at)
{
    if (at < 0 || at >= static_cast<int>(m_tools.size()) || m_tools[at].off)
        return;
    m_game.sound("buttonPress");
    const int number = m_now.assets[at].number;
    m_order = -1;
    if (number == CommandAsset::Scan)       // of the whole map: it needs no place
    {
        m_tool = -1;
        m_game.commandUse(number, 0.0, 0.0, notchesOf(m_now.assets[at]));
        m_next = 0.0;
    }
    else
        m_tool = m_tool == number ? -1 : number;
    fill();
}

// 0: on or off, else the next one
void CommandPage::eyesTurn(int by)
{
    m_game.sound("buttonPress");
    if (by)
        nextEyes(by);
    else if (m_eyes >= 0)
        eyes(-1);
    else
        for (const CommandSquad& squad : m_now.squads)
            if (m_eyes < 0 && !chosen().empty() && squad.number == chosen().front())
                for (std::size_t i = 0; i < squad.men.size() && m_eyes < 0; ++i)
                    if (squad.health[i] >= 0.0)
                        eyes(squad.men[i].first);
    fill();
}

// How much of the level he sees: 0 live, 1 and 2 twice and four times as much, 3 all of it
void CommandPage::spanTo(int at)
{
    const double nearest = m_now.sky > 0.0 ? m_now.sky : 250.0;
    m_game.sound("buttonPress");
    if (at == 3)
        m_card.showFlags();
    else if (at >= 0)
        m_card.span(nearest * (at == 0 ? 1.0 : at == 1 ? 2.0 : 4.0));
}

// The deeds of the page by its letters. What a button would not do, its key does not either.
bool CommandPage::pressed(int virtualKey)
{
    const bool letter = (virtualKey >= 'A' && virtualKey <= 'Z') || (virtualKey >= '0' && virtualKey <= '9'), high = virtualKey >= 0x70 && virtualKey < 0x70 + 24;     // F1
    if (!m_now.commands || (!letter && !high))
        return false;
    const std::string key = letter ? std::string(1, static_cast<char>(virtualKey)) : "F" + std::to_string(virtualKey - 0x70 + 1);
    const auto is = [&](const std::string& deed) { return m_game.commandKey(deed) == key; };
    for (std::size_t i = 0; i < m_orders.size() && !m_planning; ++i)
        if (is(kOrders[i].icon))
            return orderAt(static_cast<int>(i)), true;
    for (std::size_t i = 0; i < m_now.assets.size() && !m_planning; ++i)
        if (m_now.assets[i].number < 5 && is(m_now.assets[i].name))
            return toolAt(static_cast<int>(i)), true;
    if (is("all"))
        return allOrNone(), true;
    if (is("eyes") && m_mayLook)
        return eyesTurn(0), true;
    if (is("live") && m_eyes < 0 && (m_card.isLive() || m_now.sky > 0.0))
        return spanTo(m_card.isLive() ? 3 : 0), true;
    if (is("plan") && m_eyes < 0)
    {
        m_game.sound("buttonPress");
        return planView(!m_planning), true;
    }
    return false;
}

bool CommandPage::number(int key)
{
    if (!m_now.commands)
        return false;
    for (const CommandSquad& one : m_now.squads)
        if (one.number == key)
        {
            if (!goesAlong(key))
                choose(key, false);
            return true;
        }
    return false;
}

void CommandPage::choose(int squad, bool more)
{
    const auto there = std::find(m_picked.begin(), m_picked.end(), squad);
    const bool was = there != m_picked.end(), alone = m_picked.size() == 1;
    if (more && was)
        m_picked.erase(there);
    else if (more)
        m_picked.push_back(squad);
    else
    {
        m_picked.clear();
        if (!was || !alone)
            m_picked.push_back(squad);
    }
    if (m_picked.empty())
        m_order = -1;
    fill();
}

std::vector<int> CommandPage::chosen() const
{
    std::vector<int> all;
    for (const CommandSquad& one : m_now.squads)
        if (std::find(m_picked.begin(), m_picked.end(), one.number) != m_picked.end())
            all.push_back(one.number);
    return all;
}

std::string CommandPage::clock(int seconds) const
{
    char text[16];
    std::snprintf(text, sizeof text, "%d:%02d", seconds / 60, seconds % 60);
    return text;
}

std::string CommandPage::distance(int metres) const { return metres < 0 ? std::string() : std::to_string(metres) + " m"; }

// The right button gives the order that suits the place, without one having been chosen first.
bool CommandPage::pressed(double x, double z, bool right)
{
    if (!m_now.commands)
        return false;
    if (m_planning)
        return right && erased(x, z);
    if (right && (m_order >= 0 || m_tool >= 0))
    {
        m_order = m_tool = -1;
        fill();
        return true;
    }
    if (m_tool >= 0 && !right)
    {
        m_game.sound("buttonPress");
        int near = 0;                           // on the mark of a squad: what can do so goes along with it
        Card::Window seen;
        double least = 16.0 * (m_card.window(seen) ? (std::max)(0.3, seen.metres) : 1.0);
        for (const CommandSquad& squad : m_now.squads)
            if (squad.there && std::hypot(squad.x - x, squad.z - z) < least)
            {
                least = std::hypot(squad.x - x, squad.z - z);
                near = squad.number;
            }
        if (near && goesAlong(near))
            return true;
        for (const CommandAsset& one : m_now.assets)
            if (one.number == m_tool)
            {
                m_game.commandUse(m_tool, x, z, notchesOf(one));
                m_said = one.title.empty() ? "order." + one.name : one.title;
            }
        m_tool = -1;
        m_sent = -1.0;
        m_next = 0.0;
        fill();
        return true;
    }
    const std::vector<int> squads = chosen();
    if (squads.empty() || (!right && m_order < 0))
        return false;
    int order = m_order;
    if (right)
    {
        order = 2;                              // to go there, unless a flag is near
        if (m_spawn.card)
            for (const CardFlag& flag : m_spawn.card->flags)
                if (std::hypot(flag.told.x - x, flag.told.z - z) < 60.0)
                    order = kDefault[flag.team == m_now.side];
    }
    m_game.sound("buttonPress");
    m_game.commandOrder(squads, kOrders[order].deed, x, z);
    m_said = kOrders[order].name;
    m_sent = -1.0;
    m_order = -1;
    m_next = 0.0;
    fill();
    return true;
}

// What he is about to send up goes along with that squad, if it can. False: it cannot, or nothing is chosen.
bool CommandPage::goesAlong(int squad)
{
    for (const CommandAsset& one : m_now.assets)
        if (m_tool >= 0 && one.number == m_tool && one.follow > 0.0)
        {
            m_game.commandUse(m_tool, 0.0, 0.0, notchesOf(one), squad);
            m_said = one.title.empty() ? "order." + one.name : one.title;
            m_tool = -1;
            m_sent = -1.0;
            m_next = 0.0;
            fill();
            return true;
        }
    return false;
}

void CommandPage::eyes(int player)
{
    m_eyes = player;
    m_game.spawnLook(player);
}

// Through the men of his squads, one after the other; who waits to come in has no camera.
void CommandPage::nextEyes(int by)
{
    std::vector<int> all;
    for (const CommandSquad& squad : m_now.squads)
        for (std::size_t i = 0; i < squad.men.size(); ++i)
            if (squad.health[i] >= 0.0)
                all.push_back(squad.men[i].first);
    if (all.empty())
        return eyes(-1);
    const int at = static_cast<int>(std::find(all.begin(), all.end(), m_eyes) - all.begin()), count = static_cast<int>(all.size());
    eyes(all[at == count ? 0 : (at + by + count) % count]);
}

// The other squads, each through the one of it whom he has seen last, else its first man with a camera.
void CommandPage::fillWall()
{
    std::vector<ShownCamera> wall;
    int own = 0;
    for (const CommandSquad& squad : m_now.squads)
        for (const std::pair<int, std::string>& man : squad.men)
            if (man.first == m_eyes)
                own = squad.number;
    if (own)
        m_lastMan[own] = m_eyes;
    const bool on = m_eyes >= 0 && m_game.commandWall();
    for (const CommandSquad& squad : m_now.squads)
    {
        ShownCamera one;
        std::string who;
        for (std::size_t i = 0; i < squad.men.size(); ++i)
            if (squad.health[i] >= 0.0 && (one.man < 0 || (m_lastMan.count(squad.number) && m_lastMan[squad.number] == squad.men[i].first)))
            {
                one.man = squad.men[i].first;
                who = squad.men[i].second;
            }
        if (!on || squad.number == own || one.man < 0)
            continue;
        for (const double health : squad.health)
            one.alarm = one.alarm || (health >= 0.0 && health <= 0.0);
        const int ago = m_game.commandSeen(squad.number);
        one.squad = squad.number;
        one.seen = ago >= 0;
        one.age = ago < 0 ? m_text("command.wall.none") : filled(m_text("radio.ago"), "#", std::to_string(ago));
        one.name = std::to_string(squad.number) + " " + squad.name + " \xC2\xB7 " + who;
        for (const ShownTroop& troop : m_troops)
            if (troop.number == std::to_string(squad.number))
                one.told = troop.told;
        wall.push_back(one);
    }
    put(m_wall, wall, "cmdWall");
    put(m_wallOn, m_game.commandWall(), "cmdWallOn");
}

void CommandPage::placeWall()
{
    std::vector<Game::CommandStill> all;
    Rml::Element* const strip = m_find("cmdWall");
    std::size_t at = 0;
    for (int i = 0; strip && i < strip->GetNumChildren(); ++i)
    {
        Rml::Element* const tile = strip->GetChild(i);
        if (!tile->IsClassSet("wallTile") || !tile->IsVisible())
            continue;                           // what a list of the page is made from is an element as well, which is not seen
        if (at >= m_wall.size())
            break;
        const ShownCamera& one = m_wall[at++];
        Rml::Element* const picture = tile->GetFirstChild();
        if (!one.seen || !picture)
            continue;
        const Rml::Vector2f from = picture->GetAbsoluteOffset(Rml::BoxArea::Border), size = picture->GetBox().GetSize(Rml::BoxArea::Border);
        Game::CommandStill still;
        still.squad = one.squad;
        still.left = from.x;
        still.top = from.y;
        still.right = from.x + size.x;
        still.bottom = from.y + size.y;
        if (size.x > 1.0f && size.y > 1.0f)
            all.push_back(still);
    }
    m_game.commandStills(all);
}

// An order, or something he uses, to where the picture shows: to the squad of the man who carries the camera.
bool CommandPage::aimed(double x, double y, bool right)
{
    const Rml::Vector2i whole = m_size();
    double east = 0.0, north = 0.0;
    if (m_eyes < 0 || !m_now.commands || whole.x <= 0 || whole.y <= 0 || (!right && m_order < 0 && m_tool < 0))
        return false;
    if (right && (m_order >= 0 || m_tool >= 0))
        return pressed(0.0, 0.0, true);         // what is armed is put away
    if (!m_game.commandPoint(x / whole.x, y / whole.y, east, north))
        return false;
    for (const CommandSquad& squad : m_now.squads)
        for (const std::pair<int, std::string>& man : squad.men)
            if (man.first == m_eyes)
                m_picked.assign(1, squad.number);
    return pressed(east, north, right);
}

// The world is drawn over the whole picture; what lies beside the map is covered by the page.
void CommandPage::look()
{
    std::string who;
    for (const CommandSquad& squad : m_now.squads)
        for (std::size_t i = 0; i < squad.men.size(); ++i)
            if (squad.men[i].first == m_eyes && squad.health[i] >= 0.0)
                who = std::to_string(squad.number) + " " + squad.name + " \xC2\xB7 " + squad.men[i].second + (squad.health[i] <= 0.0 ? " \xC2\xB7 " + m_text("command.down") : std::string());
    if (m_eyes >= 0 && (who.empty() || !m_now.eyes))                    // he has died, or the dish is gone
        eyes(-1);
    m_game.spawnLook(m_eyes);                                           // the game forgets him with the page, which may have been closed meanwhile
    put(m_looks, m_eyes >= 0, "cmdLooks");
    m_record.show(m_model, m_sheet ? m_eyes : -1);
    put(m_mayLook, m_now.commands && m_now.eyes && (m_eyes >= 0 || !chosen().empty()), "cmdMayLook");
    put(m_eyesKey, m_now.commands ? Rml::String(m_game.commandKey("eyes")) : Rml::String(), "cmdEyesKey");
    put(m_eyesTold, Rml::String(who), "cmdEyesTold");
    put(m_filter, Rml::String(m_game.commandFilter(std::string())), "cmdFilter");
    fillWall();
    if (m_eyes >= 0)
    {
        m_card.live(0.0);
        m_game.commandSky(false, 0.0, 0.0, 0.0, 0.0);
        put(m_skyTold, Rml::String(m_text("command.camera")), "cmdSkyTold");
        placeWall();
        return;
    }
    m_card.live(m_now.sky);
    Card::Window seen;
    const bool there = m_card.window(seen);
    const double metres = there ? seen.metres * std::min(seen.size.x, seen.size.y) : 0.0, nearest = m_now.sky > 0.0 ? m_now.sky : 250.0;
    put(m_near, m_card.isLive() || metres < 1.4 * nearest ? 0 : metres < 2.8 * nearest ? 1 : metres < 5.6 * nearest ? 2 : 3, "cmdNear");
    put(m_mayLive, m_now.sky > 0.0, "cmdMayLive");
    put(m_skyTold, Rml::String(!m_now.skyLost.empty() ? m_text("command.sky." + m_now.skyLost) : m_card.isLive() ? m_text("command.live") : std::string()), "cmdSkyTold");
    if (!m_card.isLive() || !there)
    {
        m_game.commandSky(false, 0.0, 0.0, 0.0, 0.0);
        return;
    }
    const Rml::Vector2i whole = m_size();
    const double x = seen.corner.x + 0.5 * seen.size.x - 0.5 * whole.x, y = seen.corner.y + 0.5 * seen.size.y - 0.5 * whole.y;       // pixels from the middle of the picture
    m_game.commandSky(true, seen.x - x * seen.metres, seen.z + y * seen.metres, whole.x * seen.metres, whole.y * seen.metres);
}

void CommandPage::refresh(const SpawnScreen& spawn, double now)
{
    m_spawn = spawn;
    if (!m_framed)
        m_framed = m_card.showFlags();
    const bool said = now - m_sent < kSaid;
    if (m_sent < 0.0 && m_sent > -5.0)
        m_sent = now;
    if (now >= m_next || now < m_next - 2.0 * kPause)
    {
        m_next = now + kPause;
        const bool commanded = m_now.commands;
        m_now = m_game.commandScreen();
        if (commanded != m_now.commands)
            m_picked.clear(), m_order = m_tool = -1, m_sure = false;
        m_arms = said;
        fill();
        if (!(now - m_sent < kSaid))
            m_said.clear();
    }
    look();
}

void CommandPage::fill()
{
    put(m_commands, m_now.commands, "cmdCommands");
    put(m_apply, m_now.mayApply, "cmdMayApply");
    put(m_vote, m_now.mayVote, "cmdMayVote");
    put(m_postSure, m_sure, "cmdSure");
    put(m_speaks, m_now.speaks, "cmdSpeaks");
    put(m_logOpen, m_open == "log", "cmdLogOpen");
    put(m_loose, m_now.loose > 0, "cmdLoose");
    put(m_looseTold, Rml::String(filled(m_text(m_now.loose == 1 ? "command.looseOne" : "command.loose"), "#", std::to_string(m_now.loose))), "cmdLooseTold");
    put(m_chief, Rml::String(m_now.commands ? m_text("command.you") : m_now.commander.empty() ? m_text("command.nobody") : m_now.commander), "cmdChief");
    put(m_chiefTold, Rml::String(m_now.commands ? std::string() : m_now.commander.empty() ? m_text("command.free") : m_text(m_now.bot ? "command.bot" : "command.player")), "cmdChiefTold");
    put(m_assist, Rml::String(m_now.assist < 0 ? std::string() : m_text("command.assist." + std::to_string(m_now.assist))), "cmdAssist");
    static const char* const kSides[] = { "cmdSide1", "cmdSide2" };
    static const char* const kTickets[] = { "cmdTickets1", "cmdTickets2" };
    for (int side = 0; side < 2; ++side)
    {
        put(m_side[side], Rml::String(m_spawn.team[side].empty() ? std::string() : m_card.teamName(m_spawn.team[side])), kSides[side]);
        put(m_tickets[side], Rml::String(m_spawn.card ? Card::ticketsOf(*m_spawn.card, side, 100) : std::string()), kTickets[side]);
    }
    fillSquads();
    fillWishes();
    fillTools();
    fillSites();
    fillLog();
    fillMap();
    fillPlan();
}

void CommandPage::fillSquads()
{
    std::vector<ShownTroop> troops;
    std::string who;
    const std::vector<int> picked = chosen();
    for (const CommandSquad& squad : m_now.squads)
    {
        ShownTroop one;
        one.number = std::to_string(squad.number);
        one.name = squad.name;
        one.count = std::to_string(squad.standing) + " / " + std::to_string(squad.health.size());
        one.own = squad.own;
        one.chosen = std::find(picked.begin(), picked.end(), squad.number) != picked.end();
        if (squad.progress >= 0)
        {
            one.told = joined(filled(m_text("command.job." + squad.job), "#", squad.place), squad.progress == 0 && squad.seconds > 0 ? "~" + clock(squad.seconds) : std::string());
            one.tone = squad.progress == 2 ? 2 : squad.progress >= 3 ? 3 : 1;
            if (squad.progress >= 2)
                one.told = joined(m_text("command.progress." + std::to_string(squad.progress)), filled(m_text("command.job." + squad.job), "#", squad.place));
        }
        else if (squad.duty.kind)
        {
            one.told = m_text("squad.order." + std::to_string(squad.duty.kind)) + (squad.duty.place.empty() ? std::string() : " " + squad.duty.place);
            one.told = joined(one.told, distance(squad.duty.metres));
            one.tone = 1;
        }
        else
        {
            one.told = joined(m_text("command.noOrder"), squad.vehicle);
            one.tone = m_now.commands ? 4 : 0;
        }
        if (m_now.commands)                     // how others are is for him alone
            for (const double health : squad.health)
            {
                ShownBar bar;
                bar.part = percent(health);
                bar.state = health < 0.0 ? 3 : health <= 0.0 ? 2 : health < 0.5 ? 1 : 0;
                one.bars.push_back(bar);
            }
        if (one.chosen)
            who += (who.empty() ? "" : ", ") + std::to_string(squad.number) + " " + squad.name;
        troops.push_back(one);
    }
    put(m_troops, troops, "cmdSquads");
    put(m_who, Rml::String(who), "cmdWho");
}

void CommandPage::fillWishes()
{
    std::vector<ShownWish> wishes;
    for (const CommandAdvice& advice : m_now.advice)
    {
        ShownWish one;
        one.advice = true;
        one.icon = picture(advice.job == "take" ? "attack" : advice.job == "hold" ? "defend" : advice.job == "destroy" ? "destroy" : advice.job == "repair" ? "repair" : "go");
        one.name = filled(filled(textOr(m_text, "radio.advice." + advice.job), "#1", advice.name), "#2", part(m_text, advice.place));
        one.told = joined(filled(textOr(m_text, "radio.because." + advice.why), "#1", part(m_text, advice.place)), clock(advice.left));
        one.yes = m_text("radio.accept");
        wishes.push_back(one);
    }
    for (const CommandAsk& ask : m_now.asks)
    {
        ShownWish one;
        one.icon = picture(ask.name);
        one.name = joined(m_text("order." + ask.name), ask.place);
        one.told = joined(ask.who, filled(m_text("radio.ago"), "#", std::to_string(ask.seconds)));
        one.yes = m_text(ask.type == 0 ? "radio.fire" : "radio.send");
        one.placed = true;
        wishes.push_back(one);
    }
    put(m_wishes, wishes, "cmdWishes");
}

// Where its dials stand: as he has left them, else as the mod has set them.
std::vector<int> CommandPage::notchesOf(const CommandAsset& asset) const
{
    std::vector<int> all;
    const auto mine = m_notches.find(asset.number);
    for (std::size_t i = 0; i < asset.dials.size(); ++i)
    {
        const int count = static_cast<int>(asset.dials[i].notches.size()), his = mine != m_notches.end() && i < mine->second.size() ? mine->second[i] : -1;
        all.push_back(his >= 0 && his < count ? his : asset.dials[i].start);
    }
    return all;
}

void CommandPage::dialTo(int dial, int notch)
{
    for (const CommandAsset& one : m_now.assets)
        if (one.number == m_tool && dial >= 0 && dial < static_cast<int>(one.dials.size()) && notch >= 0 && notch < static_cast<int>(one.dials[dial].notches.size()))
        {
            std::vector<int> all = notchesOf(one);
            all[dial] = notch;
            m_notches[one.number] = all;
            m_game.sound("buttonPress");
        }
    fill();
}

void CommandPage::fillDials()
{
    std::vector<ShownDial> dials;
    std::string cost;
    for (const CommandAsset& asset : m_now.assets)
        if (asset.number == m_tool && !asset.dials.empty())
        {
            const std::vector<int> stand = notchesOf(asset);
            double seconds = asset.wait, least = asset.lasts > 0.0 ? asset.lasts + 15.0 : 5.0;
            for (std::size_t i = 0; i < asset.dials.size(); ++i)
            {
                ShownDial dial;
                const std::string key = "dial." + asset.dials[i].name, name = m_text(key);
                dial.name = name == key ? asset.dials[i].name : name;
                for (std::size_t j = 0; j < asset.dials[i].notches.size(); ++j)
                {
                    ShownNotch notch;
                    const std::string word = "notch." + asset.dials[i].notches[j], said = m_text(word);
                    notch.name = said == word ? asset.dials[i].notches[j] : said;
                    notch.on = static_cast<int>(j) == stand[i];
                    dial.notches.push_back(notch);
                }
                seconds *= asset.dials[i].times[stand[i]];
                if (asset.lasts > 0.0 && asset.dials[i].name == "duration")
                    least = std::atof(asset.dials[i].notches[stand[i]].c_str()) + 15.0;
                dials.push_back(dial);
            }
            cost = filled(m_text("command.cost"), "#", clock(static_cast<int>(std::max(least, seconds) + 0.5)));
            if (asset.follow > 0.0)
                cost = joined(cost, filled(m_text("command.costAlong"), "#", clock(static_cast<int>(std::max(least, seconds * asset.follow) + 0.5))));
        }
    if (dials.size() != m_dials.size() || !std::equal(dials.begin(), dials.end(), m_dials.begin(), [](const ShownDial& a, const ShownDial& b) {
            return a.name == b.name && a.notches.size() == b.notches.size()
                   && std::equal(a.notches.begin(), a.notches.end(), b.notches.begin(), [](const ShownNotch& c, const ShownNotch& d) { return c.name == d.name && c.on == d.on; });
        }))
    {
        m_dials.swap(dials);
        m_model.DirtyVariable("cmdDials");
    }
    put(m_cost, Rml::String(cost), "cmdCost");
}

void CommandPage::fillTools()
{
    fillDials();
    std::vector<ShownTool> tools, orders, running;
    for (const CommandAsset& asset : m_now.assets)
    {
        ShownTool one;
        one.icon = asset.icon.empty() ? picture(asset.name) : Rml::String("image( \"") + asset.icon + "\" contain center center )";
        one.name = m_text(asset.title.empty() ? "order." + asset.name : asset.title);
        one.armed = m_tool == asset.number;
        one.key = m_now.commands && asset.number < 5 ? m_game.commandKey(asset.name) : std::string();       // those of a mod have none
        const bool runs = asset.running > 0;
        one.tone = asset.lost || asset.why == "empty" ? 3 : runs ? 1 : asset.away || asset.left > 0 || !asset.why.empty() ? 2 : 0;
        one.off = one.tone != 0;
        one.told = asset.lost ? m_text(asset.cut ? "command.cut" : asset.number < 5 ? "command.lost." + asset.name : "command.lost.own") : !asset.why.empty() ? asset.why == "busy" ? filled(m_text("command.why.busy"), "#", clock(asset.left)) : m_text("command.why." + asset.why) : runs ? filled(m_text("command.runs"), "#", clock(asset.running))
                 : asset.away ? m_text("command.away")
                 : asset.left > 0 ? filled(m_text("command.in"), "#", clock(asset.left)) : m_text(one.armed ? "command.where" : "command.ready");
        if (asset.left > 0 && asset.damage > 0 && !asset.away)
            one.told = joined(one.told, m_text("command.slower"));
        if (asset.charges > 0)
            one.told = joined(one.told, filled(m_text("command.charges"), "#", std::to_string(asset.charges)));
        if (one.armed && !asset.hint.empty())
            one.told = m_text(asset.hint);
        else if (one.armed && asset.follow > 0.0)
            one.told = m_text("command.whereOrSquad");
        one.part = asset.lost || !asset.why.empty() ? "0%" : asset.left <= 0 || runs ? "100%" : percent(asset.whole > 0 ? 1.0 - static_cast<double>(asset.left) / asset.whole : 0.0);
        tools.push_back(one);
    }
    const bool some = !chosen().empty();
    for (int i = 0; m_now.commands && i < static_cast<int>(sizeof kOrders / sizeof kOrders[0]); ++i)
    {
        ShownTool one;
        one.icon = picture(kOrders[i].icon);
        one.name = m_text(kOrders[i].name);
        one.armed = m_order == i;
        one.off = !some;
        one.key = m_game.commandKey(kOrders[i].icon);
        orders.push_back(one);
    }
    for (const CardRing& ring : m_now.rings)
    {
        if (ring.tone == "foe")
            continue;                           // he does not know for how long
        ShownTool one;
        one.icon = picture(ring.tone);
        one.name = m_text("order." + ring.tone);
        one.told = filled(m_text("command.runs"), "#", clock(ring.seconds));
        if (!ring.what.empty())
            one.told = joined(m_text("notch." + ring.what), one.told);
        if (ring.squad > 0)
            one.told = joined(one.told, filled(m_text("command.along"), "#", std::to_string(ring.squad)));
        running.push_back(one);
    }
    put(m_narrowTools, tools.size() > 6, "cmdNarrow");
    put(m_tools, tools, "cmdTools");
    put(m_orders, orders, "cmdOrders");
    put(m_running, running, "cmdRunning");
    put(m_arms, m_order >= 0 || m_tool >= 0, "cmdArms");
    put(m_hint, Rml::String(m_order >= 0 || m_tool >= 0 ? m_text("command.press") : !m_said.empty() ? filled(m_text("command.sent"), "#", m_text(m_said))
                            : !m_now.commands ? std::string() : m_eyes >= 0 ? m_text("command.pressPicture") : some ? m_text("command.pressRight")
                            : m_text("command.chooseSquad")), "cmdHint");
}

void CommandPage::fillSites()
{
    std::vector<ShownSite> sites;
    for (const CommandPost& post : m_now.posts)
    {
        ShownSite one;
        one.name = m_text("command.post." + post.name);
        one.tone = !post.standing ? 2 : post.health < 60 || post.standing < post.total ? 1 : 0;
        one.told = !post.standing ? m_text(post.cut ? "command.cut" : "command.gone") : std::to_string(post.health) + " %";
        if (post.total > 1)
            one.told = joined(one.told, std::to_string(post.standing) + " / " + std::to_string(post.total));
        if (!post.who.empty())
        {
            one.told = joined(one.told, post.who);
            one.wanted = true;
        }
        sites.push_back(one);
    }
    put(m_sites, sites, "cmdSites");

    const CommandScreen::Near& reach = m_now.reach;
    std::string told;
    if (reach.post > 0 && !reach.stands)
        told = m_text("command.reach.gone");
    else if (reach.post > 0 && reach.metres < 0)
        told = m_text("command.reach.dead");
    else if (reach.post > 0)
        told = filled(filled(m_text("command.reach." + std::to_string(reach.level)), "#1", std::to_string(reach.metres)), "#2", std::to_string(reach.level == 2 ? reach.post : reach.link));
    if (reach.seconds > 0 && !told.empty())
        told = joined(told, filled(m_text("command.reach.soon"), "#", std::to_string(reach.seconds)));
    put(m_reach, Rml::String(told), "cmdReach");
    put(m_reachTone, reach.level == 2 && reach.seconds <= 0 ? 0 : reach.level == 0 ? 2 : 1, "cmdReachTone");
}

void CommandPage::fillLog()
{
    std::vector<ShownEntry> log;
    for (std::size_t i = m_now.log.size(); i-- > 0 && log.size() < 14;)
    {
        const FieldMessage& told = m_now.log[i];
        ShownEntry one;
        one.at = told.seconds < 60 ? filled(m_text("radio.ago"), "#", std::to_string(told.seconds)) : filled(m_text("command.minutesAgo"), "#", std::to_string(told.seconds / 60));
        one.who = spoken(m_text, told.who);
        one.text = spoken(m_text, told.says);
        one.tone = told.tone == "good" ? 2 : told.tone == "danger" ? 3 : 0;
        log.push_back(one);
    }
    put(m_log, log, "cmdLog");
}

void CommandPage::fillMap()
{
    std::vector<CardPerson> people = m_now.people;
    const std::vector<int> picked = chosen();
    for (const CommandSquad& squad : m_now.squads)
    {
        if (!squad.there)
            continue;
        std::string told;
        for (std::size_t i = 0; i < m_troops.size() && i < m_now.squads.size(); ++i)
            if (m_now.squads[i].number == squad.number && m_troops[i].tone > 0 && m_troops[i].tone < 4)
                told = m_troops[i].told.substr(0, m_troops[i].told.find(" \xC2\xB7 "));
        // The orders of nine squads would hide the map; they stand beside it as well. So only those that he has chosen say theirs.
        const bool his = std::find(picked.begin(), picked.end(), squad.number) != picked.end();
        CardPerson one(squad.x, squad.z, std::to_string(squad.number) + (told.empty() || (!his && m_now.squads.size() > kLabels) ? "" : "  " + told), CardPerson::Troop);
        if (his)
            one.kind = CardPerson::TroopChosen;
        people.push_back(one);
        if (squad.duty.kind && one.kind == CardPerson::TroopChosen)
            people.push_back({ squad.duty.x, squad.duty.z, m_text("squad.order." + std::to_string(squad.duty.kind)), CardPerson::Order });
    }
    for (const CommandAsk& ask : m_now.asks)
        people.push_back({ ask.x, ask.z, m_text("order." + ask.name) + " ?", CardPerson::Wish });
    if (m_now.there)
        people.push_back({ m_now.x, m_now.z, std::string(), CardPerson::Himself });
    std::vector<CardRing> rings = m_now.rings;
    for (CardRing& ring : rings)
    {
        ring.label = ring.tone == "foe" ? m_text("command.foe") : joined(m_text(ring.what.empty() ? "order." + ring.tone : "jam." + ring.what), clock(ring.seconds));
        if (ring.squad > 0)
            ring.label = joined(ring.label, filled(m_text("command.along"), "#", std::to_string(ring.squad)));
    }
    if (m_now.reach.post > 0 && m_now.reach.stands)
        for (const int metres : { m_now.reach.post, m_now.reach.link })
        {
            CardRing limit;
            limit.x = m_now.reach.x;
            limit.z = m_now.reach.z;
            limit.metres = metres;
            limit.tone = "limit";
            rings.push_back(limit);
        }
    m_card.jammed(m_now.jammed);
    m_card.side(m_now.side);
    m_card.people(people);
    m_card.rings(rings);
}

} // namespace modernmenu
#endif
