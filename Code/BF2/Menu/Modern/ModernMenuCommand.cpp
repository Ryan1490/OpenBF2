// [CHOSEN, not recovered] See ModernMenuCommand.h and docs/commander.md.
#if defined(BF2_MODERN_MENU_UI)              // Menu/Modern/ModernMenu.cmake; nothing in the engine's own objects
#include "ModernMenuCommand.h"
#include "ModernMenuWords.h"

#include "../../Game/Pages/PageContents.h"

#include <algorithm>
#include <map>
#include <cctype>
#include <cmath>
#include <cstdio>

namespace modernmenu {

using dice::hfe::pages::contents;


namespace route = dice::hfe::command::route;

namespace {

bool operator==(const ShownBar& a, const ShownBar& b) { return a.part == b.part && a.state == b.state; }
template <class T> bool sameAs(const std::vector<T>& a, const std::vector<T>& b)
{
    bool all = a.size() == b.size();
    for (std::size_t i = 0; all && i < a.size(); ++i)
        all = a[i] == b[i];
    return all;
}
bool operator==(const ShownSoldier& a, const ShownSoldier& b)
{
    return a.id == b.id && a.name == b.name && a.icon == b.icon && a.told == b.told && a.part == b.part && a.state == b.state && a.leader == b.leader && a.seen == b.seen && a.chosen == b.chosen;
}
bool operator==(const ShownTroop& a, const ShownTroop& b)
{
    return a.number == b.number && a.name == b.name && a.count == b.count && a.told == b.told && a.metres == b.metres && a.tone == b.tone && a.chosen == b.chosen && a.own == b.own && a.open == b.open
        && a.colour == b.colour && sameAs(a.bars, b.bars) && sameAs(a.men, b.men);
}
bool operator==(const ShownWish& a, const ShownWish& b)
{
    return a.icon == b.icon && a.name == b.name && a.told == b.told && a.yes == b.yes && a.advice == b.advice && a.placed == b.placed;
}
bool operator==(const ShownNotch& a, const ShownNotch& b) { return a.name == b.name && a.on == b.on && a.quiet == b.quiet && a.off == b.off; }
bool operator==(const ShownDial& a, const ShownDial& b) { return a.name == b.name && a.goes == b.goes && a.own == b.own && a.value == b.value && sameAs(a.notches, b.notches); }
bool operator==(const ShownRide& a, const ShownRide& b) { return a.icon == b.icon && a.name == b.name && a.told == b.told && a.left == b.left && a.on == b.on && a.off == b.off; }
bool operator==(const ShownTool& a, const ShownTool& b)
{
    return a.icon == b.icon && a.name == b.name && a.told == b.told && a.key == b.key && a.part == b.part && a.tone == b.tone && a.armed == b.armed && a.off == b.off
        && a.sets == b.sets && a.open == b.open && a.cost == b.cost && a.hint == b.hint && sameAs(a.dials, b.dials) && sameAs(a.rides, b.rides);
}
bool operator==(const ShownSite& a, const ShownSite& b) { return a.name == b.name && a.told == b.told && a.tone == b.tone && a.deed == b.deed; }
bool operator==(const ShownEntry& a, const ShownEntry& b) { return a.at == b.at && a.who == b.who && a.text == b.text && a.tone == b.tone; }

const double kPause = 0.2;                      // seconds between two looks at the match
const double kConeReach = 2.0;                  // times its radius: Game/Command/Flights.cpp

struct Order { const char* icon; const char* name; int deed; bool placed; };       // deed: orders::Deed
const Order kOrders[] = { { "attack", "command.attack", 0, true }, { "defend", "command.defend", 1, true }, { "go", "command.go", 2, true },
                          { "destroy", "command.destroy", 7, true }, { "repair", "command.mend", kDeedRepair, true }, { "regroup", "command.regroup", 5, false },
                          { "hold", "command.hold", 4, false } };

const Order& named(const std::string& name)
{
    return *std::find_if(std::begin(kOrders), std::end(kOrders) - 1, [&name](const Order& one) { return one.icon == name; });
}
// Those that the page has, in the order of contents.con.
std::vector<Order> ordersNow()
{
    std::vector<Order> all;
    for (const std::string& name : contents().list("command.orders"))
        all.push_back(named(name));
    return all;
}

Rml::String picture(const std::string& name) { return "image( \"images/order_" + name + ".png\" contain center center )"; }
Rml::String percent(double part) { return std::to_string(static_cast<int>(std::lround(100.0 * std::max(0.0, std::min(1.0, part))))) + "%"; }
// A full stop at the end of the first goes with it: there is more to come.
std::string joined(const std::string& a, const std::string& b)
{
    if (a.empty() || b.empty())
        return a.empty() ? b : a;
    return (a.back() == '.' && a.compare(0, 3, "...") != 0 ? a.substr(0, a.size() - 1) : a) + " \xC2\xB7 " + b;
}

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
    if (auto one = model.RegisterStruct<ShownSoldier>())
    {
        one.RegisterMember("name", &ShownSoldier::name);
        one.RegisterMember("icon", &ShownSoldier::icon);
        one.RegisterMember("told", &ShownSoldier::told);
        one.RegisterMember("part", &ShownSoldier::part);
        one.RegisterMember("id", &ShownSoldier::id);
        one.RegisterMember("state", &ShownSoldier::state);
        one.RegisterMember("leader", &ShownSoldier::leader);
        one.RegisterMember("seen", &ShownSoldier::seen);
        one.RegisterMember("chosen", &ShownSoldier::chosen);
    }
    model.RegisterArray<std::vector<ShownSoldier>>();
    if (auto one = model.RegisterStruct<ShownTroop>())
    {
        one.RegisterMember("number", &ShownTroop::number);
        one.RegisterMember("name", &ShownTroop::name);
        one.RegisterMember("count", &ShownTroop::count);
        one.RegisterMember("told", &ShownTroop::told);
        one.RegisterMember("metres", &ShownTroop::metres);
        one.RegisterMember("colour", &ShownTroop::colour);
        one.RegisterMember("tone", &ShownTroop::tone);
        one.RegisterMember("chosen", &ShownTroop::chosen);
        one.RegisterMember("own", &ShownTroop::own);
        one.RegisterMember("bars", &ShownTroop::bars);
        one.RegisterMember("open", &ShownTroop::open);
        one.RegisterMember("men", &ShownTroop::men);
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
    if (auto one = model.RegisterStruct<ShownNotch>())
    {
        one.RegisterMember("name", &ShownNotch::name);
        one.RegisterMember("on", &ShownNotch::on);
        one.RegisterMember("quiet", &ShownNotch::quiet);
        one.RegisterMember("off", &ShownNotch::off);
    }
    model.RegisterArray<std::vector<ShownNotch>>();
    if (auto one = model.RegisterStruct<ShownRide>())
    {
        one.RegisterMember("icon", &ShownRide::icon);
        one.RegisterMember("name", &ShownRide::name);
        one.RegisterMember("told", &ShownRide::told);
        one.RegisterMember("left", &ShownRide::left);
        one.RegisterMember("on", &ShownRide::on);
        one.RegisterMember("off", &ShownRide::off);
    }
    model.RegisterArray<std::vector<ShownRide>>();
    model.BindEventCallback("cmdRide", [this](Rml::DataModelHandle, Rml::Event&, const Rml::VariantList& told) { rideAt(told.empty() ? -1 : told[0].Get<int>(-1)); });
    if (auto one = model.RegisterStruct<ShownDial>())
    {
        one.RegisterMember("name", &ShownDial::name);
        one.RegisterMember("notches", &ShownDial::notches);
        one.RegisterMember("goes", &ShownDial::goes);
        one.RegisterMember("quiet", &ShownDial::quiet);
        one.RegisterMember("own", &ShownDial::own);
        one.RegisterMember("value", &ShownDial::value);
        one.RegisterMember("told", &ShownDial::told);
    }
    model.RegisterArray<std::vector<ShownDial>>();
    if (auto one = model.RegisterStruct<ShownTool>())
    {
        one.RegisterMember("sets", &ShownTool::sets);
        one.RegisterMember("open", &ShownTool::open);
        one.RegisterMember("dials", &ShownTool::dials);
        one.RegisterMember("rides", &ShownTool::rides);
        one.RegisterMember("cost", &ShownTool::cost);
        one.RegisterMember("hint", &ShownTool::hint);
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
        one.RegisterMember("deed", &ShownSite::deed);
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
    model.Bind("cmdRefused", &m_refused);
    model.Bind("cmdAssist", &m_assist);
    model.Bind("cmdSide1", &m_side[0]);
    model.Bind("cmdSide2", &m_side[1]);
    model.Bind("cmdTickets1", &m_tickets[0]);
    model.Bind("cmdTickets2", &m_tickets[1]);
    model.Bind("cmdSquads", &m_troops);
    model.Bind("cmdWishes", &m_wishes);
    model.Bind("cmdTools", &m_tools);
    model.Bind("cmdNarrow", &m_narrowTools);
    model.BindEventCallback("cmdDial", [this](Rml::DataModelHandle, Rml::Event&, const Rml::VariantList& told) {
        if (told.size() == 2)
            dialTo(told[0].Get<int>(-1), told[1].Get<int>(-1));
    });
    model.Bind("cmdWays", &m_ways);
    model.Bind("cmdWayShort", &m_wayShort);
    model.Bind("cmdWayTold", &m_wayTold);
    model.BindEventCallback("cmdWay", [this](Rml::DataModelHandle, Rml::Event& event, const Rml::VariantList& told) {       // 0: the last place goes, 1: all of them, 2: off it goes
        event.StopPropagation();
        const int what = told.empty() ? -1 : told[0].Get<int>();
        if (what == 2)
        {
            if (m_trace.size() > 1)
                departs();
            return;
        }
        m_game.say("close");
        if (what == 0 && !m_trace.empty())
            m_trace.pop_back();
        else
            m_trace.clear();
        fill();
    });
    model.BindEventCallback("cmdTurn", [this](Rml::DataModelHandle, Rml::Event&, const Rml::VariantList& told) {
        if (told.size() == 2)
            turnDial(m_sets, told[0].Get<int>(-1), told[1].Get<int>(0));
    });
    model.BindEventCallback("cmdScroll", [this](Rml::DataModelHandle, Rml::Event& event, const Rml::VariantList& told) {
        const float turned = event.GetParameter<float>("wheel_delta_y", 0.0f);
        if (told.empty() || turned == 0.0f)
            return;
        event.StopPropagation();
        turnDial(m_sets, told[0].Get<int>(-1), turned < 0.0f ? 1 : -1);
    });
    model.Bind("cmdOrders", &m_orders);
    model.Bind("cmdRunning", &m_running);
    model.Bind("cmdSites", &m_sites);
    model.Bind("cmdLog", &m_log);
    model.Bind("cmdHeard", &m_heard);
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
    model.Bind("cmdHasEyes", &m_hasEyes);
    model.Bind("cmdEyesKey", &m_eyesKey);
    model.Bind("cmdAsks", &m_asks);
    model.Bind("cmdReach", &m_reach);
    model.Bind("cmdReachTone", &m_reachTone);
    model.Bind("cmdEyesTold", &m_eyesTold);
    model.Bind("cmdGunner", &m_gunner);
    model.Bind("cmdFilter", &m_filter);

    const auto place = [](const Rml::VariantList& told) { return told.empty() ? -1 : told[0].Get<int>(); };
    model.BindEventCallback("cmdSquad", [this, place](Rml::DataModelHandle, Rml::Event& event, const Rml::VariantList& told) {
        const int at = place(told);
        event.StopPropagation();                // its number is in its line
        if (!m_now.commands || at < 0 || at >= static_cast<int>(m_now.squads.size()))
            return;
        m_game.say("press");
        if (goesAlong(m_now.squads[at].number))
            return;
        choose(m_now.squads[at].number, told.size() > 1 || event.GetParameter<int>("ctrl_key", 0) != 0);
    });
    model.BindEventCallback("cmdUnfold", [this, place](Rml::DataModelHandle, Rml::Event& event, const Rml::VariantList& told) {
        const int at = place(told);
        event.StopPropagation();
        if (at < 0 || at >= static_cast<int>(m_now.squads.size()))
            return;
        m_game.say("open");
        const int squad = m_now.squads[at].number;
        const auto there = std::find(m_unfolded.begin(), m_unfolded.end(), squad);
        if (there == m_unfolded.end())
            m_unfolded.push_back(squad);
        else
            m_unfolded.erase(there);
        fill();
    });
    // A soldier of the list: through his camera if there is a picture of it, else where he is on the map.
    model.BindEventCallback("cmdSoldier", [this](Rml::DataModelHandle, Rml::Event& event, const Rml::VariantList& told) {
        const int player = told.empty() ? -1 : told[0].Get<int>(-1);
        event.StopPropagation();
        for (const CommandSquad& squad : m_now.squads)
            for (const SquadMan& man : squad.soldiers)
            {
                if (man.player != player)
                    continue;
                m_game.say("press");
                if (m_now.commands && m_now.eyes && man.state != 4 && (m_eyes >= 0 || told.size() > 1))
                    eyes(player);
                else if (man.state != 4)
                    m_card.showAt(man.x, man.z);
            }
        fill();
    });
    model.BindEventCallback("cmdView", [this, place](Rml::DataModelHandle, Rml::Event&, const Rml::VariantList& told) {
        m_game.say("tab");
        views(place(told));
    });
    model.BindEventCallback("cmdAll", [this](Rml::DataModelHandle, Rml::Event&, const Rml::VariantList&) { allOrNone(); });
    model.BindEventCallback("cmdOrder", [this, place](Rml::DataModelHandle, Rml::Event&, const Rml::VariantList& told) { orderAt(place(told)); });
    model.BindEventCallback("cmdSets", [this, place](Rml::DataModelHandle, Rml::Event& event, const Rml::VariantList& told) {
        event.StopPropagation();                // the line below the arrow arms it
        setsAt(place(told));
    });
    model.BindEventCallback("cmdTool", [this, place](Rml::DataModelHandle, Rml::Event&, const Rml::VariantList& told) { toolAt(place(told)); });
    model.BindEventCallback("cmdAnswer", [this, place](Rml::DataModelHandle, Rml::Event&, const Rml::VariantList& told) {
        const int at = place(told);
        const bool yes = told.size() > 1 && told[1].Get<bool>();
        const int advice = static_cast<int>(m_now.advice.size());
        if (at < 0)
            return;
        m_game.say(yes ? "accept" : "decline");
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
        m_game.say("press");
        m_card.showAt(m_now.asks[at].x, m_now.asks[at].z);
    });
    model.BindEventCallback("cmdSite", [this, place](Rml::DataModelHandle, Rml::Event&, const Rml::VariantList& told) {
        const int at = place(told);
        if (!m_now.commands || !m_now.speaks || at < 0 || at >= static_cast<int>(m_now.posts.size()) || m_sites[at].deed.empty())
            return;
        m_game.say("press");
        const CardFlag* lost = nullptr;         // it stands at a flag that is not his any more: the flag has to come back first
        if (m_now.posts[at].cut > 0 && !m_now.posts[at].standing && !m_now.posts[at].back && m_spawn.card)
            for (const CardFlag& flag : m_spawn.card->flags)
                if (flag.told.id == m_now.posts[at].flag)
                    lost = &flag;
        if (lost)
        {
            std::vector<int> squads = chosen();
            double nearest = 1.0e9;
            if (squads.empty())                 // whoever is near and has nothing to do
                for (const CommandSquad& squad : m_now.squads)
                {
                    const double far = std::hypot(squad.x - lost->told.x, squad.z - lost->told.z) + (squad.duty.kind ? 400.0 : 0.0);
                    if (squad.there && far < nearest)
                    {
                        nearest = far;
                        squads.assign(1, squad.number);
                    }
                }
            m_unsent = !m_game.commandOrder(squads, named("attack").deed, lost->told.x, lost->told.z);
            m_said = "command.attack";
            m_sent = -1.0;
            m_next = 0.0;
            fill();
            return;
        }
        m_game.commandRepair(m_now.posts[at].number);
        m_said = "command.mend";
        m_unsent = false;
        m_sent = -1.0;
        fill();
    });
    model.BindEventCallback("cmdPost", [this](Rml::DataModelHandle, Rml::Event&, const Rml::VariantList&) {
        m_game.say("press");
        const bool sure = m_sure;
        m_sure = !m_now.mayApply && !sure;
        if (m_now.mayApply && !m_asks)
        {
            m_game.commandPost(true);
            m_asked = m_clock;
        }
        else if (sure)
            m_now.commands ? m_game.commandPost(false) : m_game.commandVote();
        m_next = 0.0;
        fill();
    });
    model.BindEventCallback("cmdAim", [this](Rml::DataModelHandle, Rml::Event& event, const Rml::VariantList&) {
        aimed(event.GetParameter<float>("mouse_x", 0.0f), event.GetParameter<float>("mouse_y", 0.0f), event.GetParameter<int>("button", 0) == 1);
    });
    model.BindEventCallback("cmdEyes", [this, place](Rml::DataModelHandle, Rml::Event&, const Rml::VariantList& told) { eyesTurn(place(told)); });
    model.BindEventCallback("cmdFilterTo", [this](Rml::DataModelHandle, Rml::Event&, const Rml::VariantList& told) {
        m_game.say("press");
        put(m_filter, Rml::String(m_game.commandFilter(told.empty() ? std::string("day") : told[0].Get<Rml::String>())), "cmdFilter");
    });
    model.BindEventCallback("cmdSpan", [this, place](Rml::DataModelHandle, Rml::Event&, const Rml::VariantList& told) { spanTo(place(told)); });
    model.BindEventCallback("cmdFold", [this](Rml::DataModelHandle, Rml::Event&, const Rml::VariantList&) {
        m_game.say("open");
        m_open = m_open.empty() ? "log" : "";
        fill();
    });
}

void CommandPage::opened()
{
    m_menu.close();
    m_order = m_tool = -1;
    m_sure = false;
    m_open.clear();
    m_next = 0.0;
    m_sent = -10.0;
    m_framed = false;
    m_rides.clear();
    m_card.chiefs(true);
    m_card.presses([this](double x, double z, bool right) { return pressed(x, z, right); });
    m_card.turns([this](float by, bool ctrl) { return wheel(by, ctrl); });
}

void CommandPage::leaves()
{
    m_menu.close();
    m_card.sweep(false, 0.0);
    m_card.ways(std::vector<CardWay>(), std::vector<CardMark>());
    m_card.roles(std::vector<CardRole>());
    m_card.chiefs(false);
    m_card.tells({});
    m_card.presses(std::function<bool(double, double, bool)>());
    m_card.turns(std::function<bool(float, bool)>());
    if (m_draws)
        m_card.draws(std::function<void(int, double, double)>());
    m_draws = m_pull = 0;
    m_trace.clear();
    m_hand.clear();
    m_card.aims(0.0);
    m_apexed = false;
    m_card.jammed(false);
    m_card.placing(false);
    m_fired.clear();
    eyes(-1);
    m_card.live(0.0);
    m_game.commandSky(false, 0.0, 0.0, 0.0, 0.0);
    m_card.people(std::vector<CardPerson>());
    m_card.rings(std::vector<CardRing>());
    m_card.rests();                         // it was framed for the flags
}

bool CommandPage::back()
{
    if (m_menu.close())
        return true;
    if (!m_trace.empty())                       // his way first, and then what would fly along it
    {
        m_trace.clear();
        fill();
        return true;
    }
    if (m_eyes >= 0)
    {
        eyes(-1);
        fill();
        return true;
    }
    if (m_order < 0 && m_tool < 0 && m_open.empty() && m_sets >= 0)
    {
        m_sets = -1;
        fill();
        return true;
    }
    if (m_order < 0 && m_tool < 0 && m_open.empty() && m_picked.empty())
        return false;
    if (m_order < 0 && m_tool < 0 && m_open.empty())
        m_picked.clear();
    else if (m_order < 0 && m_tool < 0)
        m_open.clear();
    m_order = m_tool = -1;
    fill();
    return true;
}

// The three views of the middle. The cameras begin with the one he has looked through last, of the squad that he has chosen if there is one.
void CommandPage::views(int which)
{
    if (which == 2 && !m_mayLook)
        return;
    if (which == 2)
    {
        if (m_eyes < 0)
            eyesTurn(0);
        else
            fill();
        return;
    }
    eyes(-1);
    fill();
}

int CommandPage::squadOf(int player) const
{
    for (const CommandSquad& squad : m_now.squads)
        for (const std::pair<int, std::string>& man : squad.men)
            if (man.first == player)
                return squad.number;
    return 0;
}

// He presses on a mark, which is much larger than the place that it stands for: whatever his pointer touches is meant, and by its name.
bool CommandPage::atPlace(int order, double& x, double& z) const
{
    if (!m_spawn.card || order < 0)
        return false;
    const double touches = std::max(45.0, m_card.metresOf(24.0));
    double nearest = touches, atX = x, atZ = z;
    const auto near = [&](double px, double pz) {
        const double far = std::hypot(px - x, pz - z);
        if (far >= nearest)
            return;
        nearest = far;
        atX = px;
        atZ = pz;
    };
    const MapCard& card = *m_spawn.card;
    const std::vector<Order> all = ordersNow();
    const std::string what = order >= 0 && order < static_cast<int>(all.size()) ? all[order].icon : "";
    if (what == "destroy" || what == "repair")
        for (const CardSpot& spot : card.spots)         // what the commanders have there
            if (spot.sort == 1 && spot.team && (spot.team == m_now.side) == (what == "repair"))
                near(card.eastOf(spot.x), card.northOf(spot.y));
    if (nearest == touches)
        for (const CardFlag& flag : card.flags)
            near(flag.told.x, flag.told.z);
    x = atX;
    z = atZ;
    return nearest < touches;
}

void CommandPage::allOrNone()
{
    m_game.say("press");
    const bool all = chosen().size() == m_now.squads.size();
    m_picked.clear();
    for (const CommandSquad& one : m_now.squads)
        if (!all)
            m_picked.push_back(one.number);
    fill();
}

void CommandPage::orderAt(int at)
{
    const std::vector<Order> all = ordersNow();
    if (at < 0 || at >= static_cast<int>((std::min)(all.size(), m_orders.size())) || m_orders[at].off)
        return;
    m_game.say("order");
    m_menu.close();
    m_tool = -1;
    if (all[at].placed)
        m_order = m_order == at ? -1 : at;
    else
    {
        m_order = -1;
        m_unsent = !m_game.commandOrder(chosen(), all[at].deed, 0.0, 0.0);
        m_said = all[at].name;
        m_sent = -1.0;                      // refresh() knows the time
        m_next = 0.0;
    }
    fill();
}

void CommandPage::toolAt(int at)
{
    const bool aims = at >= 0 && at < static_cast<int>(m_tools.size()) && at < static_cast<int>(m_now.assets.size()) && m_now.assets[at].aims;
    if (at < 0 || at >= static_cast<int>(m_tools.size()) || (m_tools[at].off && !aims))
        return;
    m_game.say("asset");
    const int number = m_now.assets[at].number;
    m_menu.close();
    m_order = -1;
    if (aims)                               // it flies: into its picture, or out of it
    {
        m_tool = -1;
        eyes(m_eyes == kGunner ? -1 : kGunner);
        fill();
        return;
    }
    m_apexed = false;
    m_trace.clear();
    if (m_sets != number)                       // what he sets of another one is not in the way any more
        m_sets = -1;
    if (number == CommandAsset::Scan)           // of the whole map: it needs no place, and what there is to set stands below its arrow
    {
        m_tool = m_sets = -1;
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
    m_game.say("press");
    if (by)
        nextEyes(by);
    else if (m_eyes >= 0)
        eyes(-1);
    else
    {
        const std::vector<int> picked = chosen();
        for (int pass = picked.empty() ? 1 : 0; pass < 2 && m_eyes < 0; ++pass)         // the chosen squad first, then any
            for (const CommandSquad& squad : m_now.squads)
            {
                if (m_eyes >= 0 || (!pass && squad.number != picked.front()))
                    continue;
                const auto last = m_lastMan.find(squad.number);
                for (std::size_t i = 0; i < squad.men.size(); ++i)
                    if (squad.health[i] >= 0.0 && (m_eyes < 0 || (last != m_lastMan.end() && last->second == squad.men[i].first)))
                        m_eyes = squad.men[i].first;
            }
        eyes(m_eyes);
    }
    fill();
}

// How much of the level he sees: 0 live, 1 and 2 twice and four times as much, 3 all of it
void CommandPage::spanTo(int at)
{
    const double nearest = m_now.sky > 0.0 ? m_now.sky : 250.0;
    m_game.say("press");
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
    const std::vector<Order> all = ordersNow();
    for (std::size_t i = 0; i < m_orders.size() && i < all.size(); ++i)
        if (is(all[i].icon))
            return orderAt(static_cast<int>(i)), true;
    for (std::size_t i = 0; i < m_now.assets.size(); ++i)
        if (m_now.assets[i].number < 5 && is(m_now.assets[i].name))
            return toolAt(static_cast<int>(i)), true;
    if (is("all"))
        return allOrNone(), true;
    if (is("eyes") && m_mayLook)
        return eyesTurn(0), true;
    if (is("live") && m_eyes < 0 && (m_card.isLive() || m_now.sky > 0.0))
        return spanTo(m_card.isLive() ? 3 : 0), true;
    return false;
}

bool CommandPage::takes(const std::string& key) const
{
    static const char* const kDeeds[] = { "attack", "defend", "go", "destroy", "repair", "regroup", "hold", "artillery", "drone", "scan", "crate", "vehicle", "all", "eyes", "live" };
    return m_now.commands && !key.empty() && std::any_of(std::begin(kDeeds), std::end(kDeeds), [&](const char* deed) { return m_game.commandKey(deed) == key; });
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

void CommandPage::openMenu(double x, double z)
{
    double left = 0.0, top = 0.0;
    if (!m_card.screenOf(x, z, left, top))
        return;
    m_menuAt[0] = x;
    m_menuAt[1] = z;
    m_game.say("open");
    std::string place = placeAt(x, z);
    const std::string square = m_card.squareAt(x, z);
    if (place == m_text("plan.point") && !square.empty())
        place = filled(m_text("menu.square"), "#", square);
    m_askKey.clear();
    m_menu.open(left, top, place, [this](MapMenu::Press what, int id) { menuPressed(what, id); });
    fillMenu();
}

void CommandPage::fillMenu()
{
    if (!m_menu.isOpen())
        m_askKey.clear();
    if (!m_menu.isOpen() || !m_askKey.empty())
        return;
    const std::vector<int> squads = chosen();
    std::vector<MenuWho> who;
    for (const CommandSquad& squad : m_now.squads)
    {
        MenuWho one;
        one.id = squad.number;
        one.name = std::to_string(squad.number);
        one.colour = Card::squadColour(squad.number, 0);
        one.on = std::find(squads.begin(), squads.end(), squad.number) != squads.end();
        who.push_back(one);
    }
    std::vector<MenuDeed> deeds, means;
    const std::vector<Order> all = ordersNow();
    for (std::size_t i = 0; i < all.size(); ++i)
    {
        MenuDeed one;
        one.id = static_cast<int>(i);
        one.icon = picture(all[i].icon);
        one.name = m_text(all[i].name);
        one.off = squads.empty();
        deeds.push_back(one);
    }
    for (std::size_t i = 0; i < m_tools.size() && i < m_now.assets.size(); ++i)
    {
        MenuDeed one;
        one.id = m_now.assets[i].number;
        one.icon = m_tools[i].icon;
        one.name = m_tools[i].name;
        one.told = m_tools[i].told;
        one.waits = m_tools[i].tone == 1 || m_tools[i].tone == 2;
        one.off = m_tools[i].off;
        means.push_back(one);
    }
    m_menu.fill(squads.empty() ? m_text("menu.whom") : std::string(), who, deeds, m_text("command.tools"), means);
    std::vector<MenuDeed> marks, words;
    const std::vector<std::string>& seen = contents().list("menu.marks");
    double atX = 0.0, atZ = 0.0;
    if (m_game.commandSpots(m_menuAt[0], m_menuAt[1], std::max(6.0, m_card.metresOf(24.0)), atX, atZ, false))      // whatever that is: he need not know its class
    {
        MenuDeed one;
        one.id = kWhatever;
        one.icon = picture("attack");
        one.name = m_text("mark.whatever");
        marks.push_back(one);
    }
    for (std::size_t i = 0; i < seen.size(); ++i)
    {
        MenuDeed one;
        one.id = static_cast<int>(i);
        const std::string sign = m_game.commandSign(seen[i]);
        one.icon = sign.empty() ? Rml::String("image( \"images/man.png\" contain center center )") : Rml::String("image( \"" + sign + "\" contain center center )");
        one.name = m_text("mark." + seen[i]);
        marks.push_back(one);
    }
    const std::vector<std::string>& says = contents().list("menu.words");
    for (std::size_t i = 0; i < says.size(); ++i)
    {
        MenuDeed one;
        one.id = static_cast<int>(i);
        one.name = m_text("say." + says[i]);
        for (const CommandAsset& asset : m_now.assets)      // he does not offer what he has not got
            one.off = one.off || (asset.name == says[i] && (asset.left > 0 || asset.lost || !asset.why.empty()));
        words.push_back(one);
    }
    m_menu.also(m_text("menu.marks"), marks, m_text(squads.empty() ? "menu.sayAll" : "menu.sayTo"), words);
}

// Beside the mark of a squad that wants something: what it is, yes or no.
void CommandPage::askAt(const CommandAsk& ask, double x, double z)
{
    double left = 0.0, top = 0.0;
    if (!m_card.screenOf(x, z, left, top))
        return;
    m_game.say("open");
    const std::string key = ask.key;
    m_menu.open(left, top, joined(ask.who, m_text("order." + ask.name)), [this, key](MapMenu::Press, int id) {
        m_game.say(id ? "asset" : "close");
        m_game.commandAnswer(key, id != 0);
        m_next = 0.0;
    });
    m_askKey = key;
    std::vector<MenuDeed> deeds(2);
    deeds[0].icon = picture(ask.name);
    deeds[0].name = m_text(ask.type == 0 ? "radio.fire" : "radio.send");
    deeds[0].id = 1;
    deeds[1].icon = picture("destroy");
    deeds[1].name = m_text("radio.refuse");
    m_menu.fill(std::string(), std::vector<MenuWho>(), deeds, std::string(), std::vector<MenuDeed>());
    m_menu.also(std::string(), std::vector<MenuDeed>(), std::string(), std::vector<MenuDeed>());
}

void CommandPage::menuPressed(MapMenu::Press what, int id)
{
    if (what == MapMenu::Who)
    {
        m_game.say(what == MapMenu::Order ? "order" : "asset");
        choose(id, true);
        fillMenu();
        return;
    }
    if (what == MapMenu::Mark && id == kWhatever)
    {
        double atX = 0.0, atZ = 0.0;
        m_game.say("order");
        m_game.commandSpots(m_menuAt[0], m_menuAt[1], std::max(6.0, m_card.metresOf(24.0)), atX, atZ, true);
        m_next = 0.0;
        return;
    }
    if (what == MapMenu::Mark && id < static_cast<int>(contents().list("menu.marks").size()))
    {
        m_game.say("order");
        m_game.commandMark(contents().list("menu.marks")[id], m_menuAt[0], m_menuAt[1]);
        m_next = 0.0;
        return;
    }
    if (what == MapMenu::Word && id < static_cast<int>(contents().list("menu.words").size()))
    {
        m_game.say("press");
        m_game.commandSay(contents().list("menu.words")[id], chosen());
        return;
    }
    const std::vector<Order> all = ordersNow();
    if (what == MapMenu::Order && id >= 0 && id < static_cast<int>(all.size()))
    {
        if (!all[id].placed)
            return orderAt(id);
        m_order = id;
    }
    if (what == MapMenu::Means)
        for (std::size_t i = 0; i < m_now.assets.size(); ++i)
            if (m_now.assets[i].number == id)
            {
                if (id == CommandAsset::Scan || m_now.assets[i].aims)       // it needs no place
                    return toolAt(static_cast<int>(i));
                m_order = -1;
                m_tool = id;
            }
    pressed(m_menuAt[0], m_menuAt[1], false);   // as if he had it in his hand, and pressed there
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

// The left button does it: on a squad it chooses that one, and with an order or a means in the hand it gives that. The right one puts away what is in the hand, and with
// an empty one it opens the menu of that place, as on the map of the game.
bool CommandPage::pressed(double x, double z, bool right)
{
    if (!m_now.commands)
        return false;
    if (right && !m_trace.empty())              // the last place of its way
    {
        m_game.say("close");
        m_trace.pop_back();
        fill();
        return true;
    }
    if (!right && m_menu.close())
        return true;
    if (m_tool < 0)                             // with either button: what a squad wants there
        for (const CommandAsk& ask : m_now.asks)
            if (ask.placed && std::hypot(ask.x - x, ask.z - z) < m_card.metresOf(18.0))
                return askAt(ask, ask.x, ask.z), true;
    if (right)
    {
        if (m_order < 0 && m_tool < 0)
        {
            openMenu(x, z);
            return true;
        }
        m_game.say("close");
        m_order = m_tool = -1;
        m_apexed = false;
        fill();
        return true;
    }
    const int near = troopAt(x, z);             // the squad whose mark he presses
    if (m_tool >= 0)
    {
        if (near && !m_apexed && m_trace.empty() && goesAlong(near))        // what can do so goes along with it
            return m_game.say("asset"), true;
        if (endOnWay() != route::Still)
            return stepsOn(x, z), true;
        m_game.say("asset");
        for (const CommandAsset& one : m_now.assets)
            if (one.number == m_tool)
            {
                const std::vector<int> whom = one.men ? chosen() : std::vector<int>();
                const bool cone = coneOf(one);
                if (cone && !m_apexed)          // the place first, and then which way
                {
                    m_apexed = true;
                    m_apex[0] = x;
                    m_apex[1] = z;
                    m_card.aimFrom(true, x, z);
                    fill();
                    return true;
                }
                const double right = x - m_apex[0], up = z - m_apex[1];
                const int heading = cone && std::hypot(right, up) > 3.0 ? (static_cast<int>(std::floor(57.2957795 * std::atan2(right, up) + 0.5)) + 360) % 360 : -1;
                if (const CommandRide* const ride = rideOf(one))
                    m_game.commandPick(ride->vehicle);
                m_game.commandUse(m_tool, cone ? m_apex[0] : x, cone ? m_apex[1] : z, notchesOf(one), whom.empty() ? 0 : whom[0], heading);
                m_apexed = false;
                m_said = one.title.empty() ? "order." + one.name : one.title;
                m_unsent = false;
                if (one.falls)
                    m_fired.push_back({ x, z, wideOf(one), m_clock + 25.0 });
            }
        m_tool = m_sets = -1;
        m_sent = -1.0;
        m_next = 0.0;
        fill();
        return true;
    }
    const std::vector<int> squads = chosen();
    if (m_order < 0 || squads.empty())
    {
        if (near)
        {
            m_game.say("press");
            choose(near, false);
            return true;
        }
        // One of the enemy: his side is told of him, and of what he is.
        double atX = x, atZ = z;
        const int who = m_order < 0 ? m_game.commandSpots(x, z, std::max(4.0, m_card.metresOf(16.0)), atX, atZ, true) : 0;
        if (!who)
            return false;
        m_game.say("order");
        m_said = who == 1 ? "command.spottedMan" : "command.spottedRide";
        m_unsent = false;
        m_sent = -1.0;
        fill();
        return true;
    }
    const int order = m_order;
    atPlace(order, x, z);
    m_game.say("order");
    const std::vector<Order> all = ordersNow();
    if (order < 0 || order >= static_cast<int>(all.size()))
        return false;
    sends(squads, order, x, z);
    m_order = m_game.shiftHeld() ? order : -1;  // he goes on with the same one
    m_next = 0.0;
    fill();
    return true;
}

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
    return name.empty() ? m_text("command.point") : name;
}

int CommandPage::troopAt(double x, double z) const
{
    int near = 0;
    double least = m_card.metresOf(17.0);
    for (const CommandSquad& squad : m_now.squads)
    {
        double east = squad.x, north = squad.z;
        m_card.shownAt("s" + std::to_string(squad.number), east, north);
        if (squad.there && std::hypot(east - x, north - z) < least)
        {
            least = std::hypot(east - x, north - z);
            near = squad.number;
        }
    }
    return near;
}

// With Shift it comes after what they do now, where the match knows of such orders: what one goes to, or holds.
void CommandPage::sends(const std::vector<int>& squads, int order, double x, double z)
{
    const std::vector<Order> all = ordersNow();
    const std::string& what = all[order].icon;
    const bool then = m_game.shiftHeld() && m_now.plans && (what == "attack" || what == "defend" || what == "go");
    m_unsent = !(then ? m_game.commandThen(squads, what == "defend", x, z) : m_game.commandOrder(squads, all[order].deed, x, z));
    m_said = all[order].name;
    m_sent = -1.0;
}

// A flag that is not his own is attacked, his own is held; to any other place they go.
int CommandPage::deedAt(double& x, double& z) const
{
    const std::vector<Order> all = ordersNow();
    const auto placeOf = [&all](const std::string& icon) {
        for (std::size_t i = 0; i < all.size(); ++i)
            if (all[i].icon == icon)
                return static_cast<int>(i);
        return -1;
    };
    const int attack = placeOf("attack");
    double atX = x, atZ = z;
    if (!atPlace(attack, atX, atZ) || !m_spawn.card)
        return placeOf("go");
    for (const CardFlag& flag : m_spawn.card->flags)
        if (std::hypot(flag.told.x - atX, flag.told.z - atZ) < 1.0)
        {
            x = atX;
            z = atZ;
            return flag.team == m_now.side ? placeOf("defend") : attack;
        }
    return placeOf("go");
}

// From the mark of a squad, with the button held: where he lets go it is sent. If it is one of those that he has chosen, all of them are.
void CommandPage::pulled(int phase, double x, double z)
{
    if (phase == 0)
    {
        m_pull = troopAt(x, z);
        m_pullMoves = false;
        return;
    }
    if (phase == 1)
    {
        double east = 0.0, north = 0.0;
        for (const CommandSquad& squad : m_now.squads)
            if (squad.number == m_pull)
                east = squad.x, north = squad.z;
        m_pullTo[0] = x;
        m_pullTo[1] = z;
        m_pullMoves = m_pull && std::hypot(x - east, z - north) > m_card.metresOf(24.0);
        fillMap();
        return;
    }
    const int squad = m_pull;
    const bool moved = m_pullMoves;
    m_pull = 0;
    m_pullMoves = false;
    if (!squad || !moved)
    {
        pressed(x, z, false);                   // a press after all
        return;
    }
    std::vector<int> squads = chosen();
    if (std::find(squads.begin(), squads.end(), squad) == squads.end())
        squads.assign(1, squad);
    const int order = deedAt(x, z);
    if (order < 0)
        return;
    m_game.say("order");
    sends(squads, order, x, z);
    m_next = 0.0;
    fill();
}

void CommandPage::arrows(std::vector<CardWay>& ways, std::vector<CardPerson>& marks) const
{
    std::map<int, std::pair<double, double>> last;          // where each is when all that it has been told is done
    for (const CommandSquad& squad : m_now.squads)
    {
        double x = squad.x, z = squad.z;
        std::string icon;
        goalOf(squad, x, z, icon);
        last[squad.number] = std::make_pair(x, z);
    }
    std::map<int, int> steps;
    for (const CommandNext& next : m_now.then)
    {
        if (!last.count(next.squad))
            continue;
        const int step = ++steps[next.squad];
        CardWay way;
        way.path = { last[next.squad], { next.x, next.z } };
        way.colour = Card::squadColour(next.squad, 0);
        way.from = "o" + std::to_string(next.squad) + (step > 1 ? "." + std::to_string(step - 1) : std::string());
        way.faint = true;
        ways.push_back(way);
        CardPerson mark(next.x, next.z, std::to_string(step + 1), CardPerson::Duty);
        mark.key = "o" + std::to_string(next.squad) + "." + std::to_string(step);
        mark.icon = std::string("images/order_") + (next.holds ? "defend" : "go") + ".png";
        mark.colour = way.colour;
        marks.push_back(mark);
        last[next.squad] = std::make_pair(next.x, next.z);
    }
    if (!m_pull || !m_pullMoves)
        return;
    const std::vector<int> picked = chosen();
    const bool all = std::find(picked.begin(), picked.end(), m_pull) != picked.end();
    double x = m_pullTo[0], z = m_pullTo[1];
    const int order = deedAt(x, z);
    const std::vector<Order> orders = ordersNow();
    const bool then = m_game.shiftHeld() && m_now.plans;
    for (const CommandSquad& squad : m_now.squads)
    {
        if (!squad.there || (squad.number != m_pull && (!all || std::find(picked.begin(), picked.end(), squad.number) == picked.end())))
            continue;
        CardWay way;
        way.path = { then ? last[squad.number] : std::make_pair(squad.x, squad.z), { x, z } };
        way.step = 1;
        if (squad.number == m_pull && order >= 0)
            way.label = m_text(orders[order].name) + (then ? " (" + m_text("command.after") + ")" : std::string());
        ways.push_back(way);
    }
}

// What its dial says of the way. Through the eyes of somebody there is no map to draw one on.
int CommandPage::endOnWay() const
{
    for (const CommandAsset& one : m_now.assets)
        if (m_eyes < 0 && m_tool >= 0 && one.number == m_tool && one.speed > 0.0)
        {
            const std::vector<int> stand = notchesOf(one);
            for (std::size_t i = 0; i < one.dials.size(); ++i)
                if (one.dials[i].name == "path" && stand[i] >= 0 && stand[i] < static_cast<int>(one.dials[i].notches.size()))
                {
                    return route::endOf(one.dials[i].notches[stand[i]]);     // "still": a press is the place, and a pull moves the map
                }
            return route::endOf(one.path);
        }
    return route::Still;
}

int CommandPage::endNow() const { return endOnWay(); }

// One place of the way after the other. Nothing sets out by that: only Enter, the button and a press on the last place send it.
void CommandPage::stepsOn(double x, double z)
{
    const route::Place here = landing(x, z);
    if (!m_trace.empty() && route::apart(m_trace.back(), here) < m_card.metresOf(14.0))
    {
        if (m_trace.size() > 1)
            departs();
        return;
    }
    if (m_trace.size() >= route::kPlaces)
    {
        m_game.say("refused");
        return;
    }
    m_game.say("press");
    m_trace.push_back(here);
    fill();
}

void CommandPage::wayTool()
{
    const bool traces = m_now.commands && endOnWay() != route::Still;
    const int wants = traces ? 1 : m_now.commands && m_eyes < 0 && m_tool < 0 ? 2 : 0;
    if (!traces)
    {
        m_trace.clear();
        m_hand.clear();
    }
    if (wants == m_draws)
        return;
    m_draws = wants;
    m_pull = 0;
    if (wants == 1)
        m_card.draws([this](int phase, double x, double z) { traced(phase, x, z); });
    else if (wants == 2)                        // anywhere but on a squad a pull moves the map
        m_card.draws([this](int phase, double x, double z) { pulled(phase, x, z); }, [this](double x, double z) { return troopAt(x, z) > 0; });
    else
        m_card.draws(std::function<void(int, double, double)>());
}

std::vector<route::Place> CommandPage::wayNow() const
{
    std::vector<route::Place> all = m_trace;
    all.insert(all.end(), m_hand.begin(), m_hand.end());
    return m_hand.size() > 1 ? route::plain(all) : all;
}

route::Place CommandPage::landing(double x, double z) const
{
    const double half = m_spawn.card ? 0.5 * m_spawn.card->zoom * m_spawn.card->metres - 2.0 : 0.0;
    route::Place here;
    here.x = static_cast<float>(half > 0.0 ? std::max(-half, std::min(half, x)) : x);
    here.z = static_cast<float>(half > 0.0 ? std::max(-half, std::min(half, z)) : z);
    return here;
}

void CommandPage::traced(int phase, double x, double z)
{
    const route::Place here = landing(x, z);
    if (phase == 0)
    {
        m_hand.clear();
        m_handMoves = false;
    }
    if (phase < 2)
    {
        m_handMoves = m_handMoves || phase == 1;
        if (m_hand.empty() || route::apart(m_hand.back(), here) >= m_card.metresOf(5.0))
        {
            m_hand.push_back(here);
            if (m_handMoves)
                fillTools(), fillMap();
        }
        return;
    }
    std::vector<route::Place> hand;
    hand.swap(m_hand);
    if (hand.empty() || route::apart(hand.back(), here) >= 1.0f)
        hand.push_back(here);
    if (route::lengthOf(hand) < m_card.metresOf(14.0))      // a press: the map tells it by itself, unless the hand has trembled
    {
        if (m_handMoves)
            pressed(x, z, false);
        return;
    }
    m_trace.insert(m_trace.end(), hand.begin(), hand.end());
    m_trace = route::plain(m_trace);
    fill();                                     // what he has drawn stays there until he sends it, and he can go on with it
}

bool CommandPage::departs()
{
    if (m_trace.empty() || endNow() == route::Still)
        return !m_hand.empty() || (m_tool >= 0 && endNow() != route::Still);       // Enter is not for the page either while he draws, or is about to
    for (const CommandAsset& one : m_now.assets)
        if (one.number == m_tool)
        {
            std::vector<std::pair<double, double>> way;
            for (const route::Place& place : m_trace)
                way.push_back(std::make_pair(place.x, place.z));
            m_game.say("asset");
            std::vector<int> stand = notchesOf(one);
            for (std::size_t i = 0; i < one.dials.size(); ++i)          // the server flies as its notch says
                for (std::size_t j = 0; one.dials[i].name == "path" && way.size() > 1 && j < one.dials[i].notches.size(); ++j)
                    if (route::endOf(one.dials[i].notches[j]) == endNow())
                        stand[i] = static_cast<int>(j);
            m_game.commandUse(m_tool, way[0].first, way[0].second, stand, 0, -1, way.size() > 1 ? way : std::vector<std::pair<double, double>>());
            m_said = one.title.empty() ? "order." + one.name : one.title;
            m_unsent = false;
        }
    m_trace.clear();
    m_tool = m_sets = -1;                       // it is on its way: what was set of it folds up
    m_sent = -1.0;
    m_next = 0.0;
    fill();
    return true;
}

double CommandPage::metresNow(double& speed, double& seconds) const
{
    speed = seconds = 0.0;
    for (const CommandAsset& one : m_now.assets)
        if (one.number == m_tool)
        {
            const std::vector<int> stand = notchesOf(one);
            speed = one.speed;
            seconds = one.lasts;
            for (std::size_t i = 0; i < one.dials.size(); ++i)
                if (one.dials[i].name == "duration" || one.dials[i].name == "speed")
                {
                    const double told = one.dials[i].goes() ? one.dials[i].numberAt(stand[i])
                                      : stand[i] >= 0 && stand[i] < static_cast<int>(one.dials[i].notches.size()) ? std::atof(one.dials[i].notches[stand[i]].c_str()) : 0.0;
                    double& what = one.dials[i].name == "speed" ? speed : seconds;
                    what = told > 0.0 ? told : what;
                }
        }
    return speed * seconds;
}

// "420 m, 0:19 of 0:30"
std::string CommandPage::wayTold() const
{
    double speed = 0.0, seconds = 0.0;
    metresNow(speed, seconds);
    const double metres = route::lengthOf(route::legs(wayNow(), endNow()));
    std::string told = distance(static_cast<int>(metres + 0.5));
    if (speed > 0.0)
        told = joined(told, clock(static_cast<int>(std::ceil(metres / speed))) + (seconds > 0.0 ? " / " + clock(static_cast<int>(seconds + 0.5)) : std::string()));
    return told;
}

void CommandPage::airWays(std::vector<CardWay>& ways, std::vector<CardMark>& marks) const
{
    for (const CardRing& ring : m_now.rings)
        if (m_card.shows(Card::Ways))
            Card::waysOf(ring, ways);
    const std::vector<route::Place> way = wayNow();
    const int end = endNow();
    if (way.empty() || end == route::Still)
        return;
    double speed = 0.0, seconds = 0.0;
    const double far_ = metresNow(speed, seconds);
    std::vector<route::Place> flown, never;
    route::split(route::legs(way, end), far_ > 0.0 ? static_cast<float>(far_) : 1.0e6f, flown, never);
    Card::wayOf(never, true, false, ways);
    Card::wayOf(flown, false, true, ways);
    const auto mark = [&marks](const route::Place& place, const std::string& label) {
        CardMark one;
        one.x = place.x;
        one.z = place.z;
        one.icon = "drone";
        one.label = label;
        one.air = true;
        marks.push_back(one);
    };
    for (std::size_t i = 0; i < m_trace.size(); ++i)        // the places that he has pressed: the last one sends it
    {
        CardMark one;
        one.x = m_trace[i].x;
        one.z = m_trace[i].z;
        one.icon.clear();
        one.label = std::to_string(i + 1);
        one.air = true;
        marks.push_back(one);
    }
    if (never.empty())
        mark(flown.back(), flown.size() > 1 ? wayTold() : std::string());
    else
        mark(flown.back(), filled(m_text("command.wayEnds"), "#", clock(static_cast<int>(seconds + 0.5))));
}

// What he is about to send up goes along with that squad, if it can. False: it cannot, or nothing is chosen.
bool CommandPage::goesAlong(int squad)
{
    for (const CommandAsset& one : m_now.assets)
        if (m_tool >= 0 && one.number == m_tool && one.follow > 0.0)
        {
            m_game.commandUse(m_tool, 0.0, 0.0, notchesOf(one), squad);
            m_said = one.title.empty() ? "order." + one.name : one.title;
            m_unsent = false;
            m_tool = m_sets = -1;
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
    if (const int squad = squadOf(player))
        m_lastMan[squad] = player;
    m_game.spawnLook(player == kGunner ? -1 : player);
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

// An order, or something he uses, to where the picture shows: to the squad of the man who carries the camera.
bool CommandPage::aimed(double x, double y, bool right)
{
    const Rml::Vector2i whole = m_size();
    double east = 0.0, north = 0.0;
    if (m_eyes < 0 || !m_now.commands || whole.x <= 0 || whole.y <= 0)
        return false;
    if (right)
        return pressed(0.0, 0.0, true);         // what is armed is put away
    if (m_order < 0 && m_tool < 0 && m_eyes != kGunner)
        return false;
    if (!m_game.commandPoint(x / whole.x, y / whole.y, east, north))
        return false;
    if (m_order < 0 && m_tool < 0)          // its guns go there
    {
        for (const CommandAsset& one : m_now.assets)
            if (one.aims)
            {
                m_game.say("asset");
                m_game.commandUse(one.number, east, north, std::vector<int>());
                return true;
            }
        return false;
    }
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
    if (!who.empty())
        m_livedAt = m_clock, m_lived = who;
    const bool rests = m_eyes >= 0 && who.empty() && !m_lived.empty() && m_clock >= m_livedAt && m_clock - m_livedAt < 2.2;        // where he has just died, a moment longer
    const bool flies = m_game.commandShip(m_eyes == kGunner);
    if (m_eyes == kGunner && !flies)                                    // it has left, or has been shot down
        eyes(-1);
    else if (m_eyes == kGunner)
    {
        for (const CommandAsset& one : m_now.assets)
            if (one.aims)
                who = joined(m_text(one.title.empty() ? "order." + one.name : one.title), clock(one.running));
    }
    else if (m_eyes >= 0 && !m_now.eyes)                                // the dish is gone
        eyes(-1);
    else if (rests)
        who = m_lived;
    else if (m_eyes >= 0 && who.empty())                                // he has died: the next one of his squad, and nobody has to choose again
    {
        const int squad = squadOf(m_eyes);
        int next = -1;
        for (const CommandSquad& one : m_now.squads)
            for (std::size_t i = 0; i < one.men.size(); ++i)
                if (one.health[i] > 0.0 && (next < 0 || (one.number == squad && squadOf(next) != squad)))
                    next = one.men[i].first;
        eyes(next);
        for (const CommandSquad& one : m_now.squads)
            for (std::size_t i = 0; i < one.men.size() && next >= 0; ++i)
                if (one.men[i].first == next)
                    who = std::to_string(one.number) + " " + one.name + " \xC2\xB7 " + one.men[i].second;
    }
    m_game.spawnLook(m_eyes == kGunner ? -1 : m_eyes);                                           // the game forgets him with the page, which may have been closed meanwhile
    put(m_looks, m_eyes >= 0, "cmdLooks");
    put(m_gunner, m_eyes == kGunner, "cmdGunner");
    m_record.show(m_model, m_sheet && m_eyes != kGunner ? m_eyes : -1);
    put(m_mayLook, m_now.commands && m_now.eyes, "cmdMayLook");
    put(m_hasEyes, m_now.commands && m_now.looks, "cmdHasEyes");
    put(m_eyesKey, m_now.commands ? Rml::String(m_game.commandKey("eyes")) : Rml::String(), "cmdEyesKey");
    put(m_eyesTold, Rml::String(who), "cmdEyesTold");
    put(m_filter, Rml::String(m_game.commandFilter(std::string())), "cmdFilter");
    if (m_eyes >= 0)
    {
        m_card.live(0.0);
        m_game.commandSky(false, 0.0, 0.0, 0.0, 0.0);
        put(m_skyTold, Rml::String(m_text("command.camera")), "cmdSkyTold");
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
    m_clock = now;
    if (!m_framed)
        m_framed = m_card.showFlags();
    const bool said = now - m_sent < contents().number("command.saidSeconds");
    if (m_sent < 0.0 && m_sent > -5.0)
        m_sent = now;
    if (now >= m_next || now < m_next - 2.0 * kPause || m_contacts != m_game.contactChanges())       // whom the drone has just found is there at once
    {
        m_contacts = m_game.contactChanges();
        m_next = now + kPause;
        const bool commanded = m_now.commands;
        m_now = m_game.commandScreen();
        if (commanded != m_now.commands)
            m_picked.clear(), m_order = m_tool = -1, m_sure = false;
        m_arms = said;
        fill();
        if (!(now - m_sent < contents().number("command.saidSeconds")))
            m_said.clear();
    }
    look();
    m_menu.place(m_size());
    double line = 0.0;
    const bool scans = m_game.scanLine(line);
    m_card.sweep(scans, line);
}

void CommandPage::fill()
{
    m_game.commandHolds(m_tool >= 0 ? m_tool : m_sets);
    put(m_commands, m_now.commands, "cmdCommands");
    put(m_apply, m_now.mayApply, "cmdMayApply");
    put(m_asks, m_now.mayApply && m_clock - m_asked < contents().number("command.askedSeconds") && m_clock >= m_asked, "cmdAsks");
    put(m_vote, m_now.mayVote, "cmdMayVote");
    put(m_postSure, m_sure, "cmdSure");
    put(m_speaks, m_now.speaks, "cmdSpeaks");
    put(m_logOpen, m_open == "log", "cmdLogOpen");
    put(m_loose, m_now.loose > 0, "cmdLoose");
    put(m_looseTold, Rml::String(filled(m_text(m_now.loose == 1 ? "command.looseOne" : "command.loose"), "#", std::to_string(m_now.loose))), "cmdLooseTold");
    put(m_chief, Rml::String(m_now.commands ? m_text("command.you") : m_now.commander.empty() ? m_text("command.nobody") : m_now.commander), "cmdChief");
    put(m_chiefTold, Rml::String(m_now.commands ? m_now.alive ? std::string() : m_text(m_now.lived ? "command.dead" : "command.notIn") : m_asks ? m_text("command.asked") : m_now.commander.empty() ? m_text("command.free") : m_text(m_now.bot ? "command.bot" : "command.player")), "cmdChiefTold");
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
    fillRoles();
    fillMenu();
    std::vector<ShownSaid> heard;               // what the game itself says of the match stands on the map and in the log
    const std::size_t lines = static_cast<std::size_t>(std::max(0, contents().whole("command.heard")));
    for (std::size_t i = m_spawn.written.size() > lines ? m_spawn.written.size() - lines : 0; i < m_spawn.written.size(); ++i)
        heard.push_back({ m_spawn.written[i].text, m_spawn.written[i].from });
    put(m_heard, heard, "cmdHeard");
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
        one.colour = Card::squadColour(squad.number, 0);
        one.name = squad.name;
        one.count = std::to_string(squad.standing) + " / " + std::to_string(squad.health.size());
        one.own = squad.own;
        one.chosen = std::find(picked.begin(), picked.end(), squad.number) != picked.end();
        if (squad.progress >= 0)
        {
            // Somewhere without a flag the server only has numbers for it.
            const bool bare = !squad.place.empty() && squad.place.find_first_not_of("-0123456789/") == std::string::npos;
            const std::string does = filled(m_text("command.job." + squad.job), "#", bare ? m_text("command.spot") : part(m_text, squad.place));
            one.told = joined(does, squad.progress == 0 && squad.seconds > 0 ? "~" + clock(squad.seconds) : std::string());
            one.tone = squad.progress == 2 ? 2 : squad.progress >= 3 ? 3 : 1;
            if (squad.progress >= 2)
                one.told = joined(m_text("command.progress." + std::to_string(squad.progress)), does);
        }
        else if (squad.duty.kind)
        {
            one.told = m_text("squad.order." + std::to_string(squad.duty.kind)) + (squad.duty.place.empty() ? std::string() : " " + squad.duty.place);
            one.metres = distance(squad.duty.metres);
            one.tone = squad.answer == 2 ? 2 : 1;
            if (squad.answer)
                one.told = joined(one.told, m_text(squad.answer == 2 ? "command.agreed" : "command.asked"));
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
        one.open = m_eyes >= 0 || std::find(m_unfolded.begin(), m_unfolded.end(), squad.number) != m_unfolded.end();
        for (std::size_t i = 0; one.open && i < squad.soldiers.size(); ++i)
        {
            const SquadMan& man = squad.soldiers[i];
            ShownSoldier soldier;
            soldier.id = man.player;
            soldier.name = man.name;
            soldier.icon = man.icon.empty() ? Rml::String("none") : Rml::String("image( \"") + man.icon + "\" contain center center )";
            soldier.state = man.state;
            soldier.leader = man.leader;
            soldier.told = man.state == 4 ? m_text("squad.state.4") : man.state == 0 ? m_text("command.down") : man.vehicle;
            soldier.part = man.state == 4 || man.state == 0 ? "0%" : percent(man.health);
            soldier.seen = m_now.commands && m_now.eyes && man.state != 4;
            soldier.chosen = man.player == m_eyes;
            one.men.push_back(soldier);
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
        one.icon = ask.icon.empty() ? picture(ask.name) : Rml::String("image( \"") + ask.icon + "\" contain center center )";
        std::string wished;
        for (const CommandAsset& asset : ask.wish.empty() ? std::vector<CommandAsset>() : m_now.assets)
            for (const CommandRide& ride : asset.rides)
                wished = ride.vehicle == ask.wish ? ride.name : wished;
        one.name = joined(wished.empty() ? m_text(ask.title.empty() ? "order." + ask.name : ask.title) : wished, ask.place);
        one.told = joined(ask.who, filled(m_text("radio.ago"), "#", std::to_string(ask.seconds)));
        one.yes = m_text(ask.type == 0 ? "radio.fire" : "radio.send");
        one.placed = ask.placed;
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
        const int count = asset.dials[i].places(), his = mine != m_notches.end() && i < mine->second.size() ? mine->second[i] : -1;
        all.push_back(his >= 0 && his < count ? his : asset.dials[i].start);
    }
    return all;
}

// How what he is about to use looks: all around, one way, ...
std::string CommandPage::searchOf(const CommandAsset& asset) const
{
    const std::vector<int> stand = notchesOf(asset);
    for (std::size_t i = 0; i < asset.dials.size(); ++i)
        if (asset.dials[i].name == "mode" && stand[i] >= 0 && stand[i] < static_cast<int>(asset.dials[i].notches.size()))
            return asset.dials[i].notches[stand[i]];
    return std::string();
}

void CommandPage::turnDial(int number, int dial, int by)
{
    for (const CommandAsset& one : m_now.assets)
    {
        if (one.number != number || dial < 0 || dial >= static_cast<int>(one.dials.size()) || !by)
            continue;
        const CommandDial& set = one.dials[dial];
        std::vector<int> all = notchesOf(one);
        int to = all[dial] + by;                // of notches: the next one
        if (set.goes())
        {
            const double value = set.numberAt(all[dial]);
            int guns = 1;                       // as many shells for each of them
            for (const CommandPost& post : m_now.posts)
                if (set.name == "shells" && one.number == CommandAsset::Artillery && post.name == "guns" && post.total > 1)
                    guns = post.total;
            // What is wide or high goes in steps of about a tenth: a few turns of the wheel from one end to the other.
            const int step = set.name == "radius" || set.name == "height" ? std::max(1, static_cast<int>(0.09 * value / set.step + 0.5)) : 1;
            to = guns > 1 ? set.placeOf(guns * (std::floor(value / guns + 0.5) + by)) : set.placeOf(value) + by * step;
            if (guns == 1 && all[dial] < 0 && std::fabs(set.numberAt(set.placeOf(value)) - value) > 0.01 && (set.numberAt(to) - value) * by <= 0.0)
                to += by;                       // its own stands between two of its steps
        }
        to = std::max(0, std::min(set.places() - 1, to));
        if (to == all[dial])
            return;
        all[dial] = to;
        m_notches[one.number] = all;
        if (!set.goes())
            m_game.say("press");
    }
    fill();
}

bool CommandPage::wheel(float by, bool ctrl)
{
    if (ctrl || m_tool < 0 || !m_now.commands)
        return false;
    for (const CommandAsset& one : m_now.assets)
        for (std::size_t i = 0; one.number == m_tool && i < one.dials.size(); ++i)
            if (one.dials[i].name == "radius" && one.dials[i].goes())
            {
                turnDial(m_tool, static_cast<int>(i), by > 0.0f ? 1 : -1);
                return true;
            }
    return false;
}

void CommandPage::dialTo(int dial, int notch)
{
    for (const CommandAsset& one : m_now.assets)
        if (one.number == m_sets && dial >= 0 && dial < static_cast<int>(one.dials.size()) && notch >= 0 && notch < static_cast<int>(one.dials[dial].notches.size()))
        {
            std::vector<int> all = notchesOf(one);
            all[dial] = notch;
            m_notches[one.number] = all;
            m_game.say("press");
        }
    fill();
}

// What is set of one, and what that costs.
void CommandPage::dialsOf(const CommandAsset& asset, std::vector<ShownDial>& dials, std::string& cost) const
{
    const std::vector<int> stand = notchesOf(asset);
    double seconds = asset.wait, least = asset.lasts > 0.0 ? asset.lasts + 15.0 : 5.0, before = 0.0;
    for (std::size_t i = 0; i < asset.dials.size(); ++i)
    {
        ShownDial dial;
        const std::string key = "dial." + asset.dials[i].name + (asset.name == "drone" && asset.dials[i].name == "targets" ? ".look" : ""), name = m_text(key);
        dial.name = name == key ? asset.dials[i].name : name;
        dial.goes = asset.dials[i].goes();
        dial.quiet = contents().lists("command.quiet", asset.dials[i].name) || contents().lists("command.quiet", asset.name + ":" + asset.dials[i].name) || (asset.dials[i].name == "pace" && searchOf(asset) == "steady");     // that one has no beam
        if (dial.goes)
        {
            const CommandDial& set = asset.dials[i];
            const double number = set.numberAt(stand[i]) * (set.name == "radius" && coneOf(asset) ? kConeReach : 1.0);
            char text[24];
            std::snprintf(text, sizeof(text), set.step < 1.0 || std::fabs(number - std::floor(number + 0.5)) > 0.04 ? "%.1f" : "%.0f", number);
            dial.value = text;
            const std::size_t point = dial.value.find('.');
            if (point != Rml::String::npos)
                dial.value.replace(point, 1, m_text("squad.comma"));
            dial.value += set.name == "radius" || set.name == "height" ? " m" : set.name == "duration" || set.name == "rhythm" ? " s" : set.name == "pace" ? " %" : "";
            dial.own = stand[i] < 0;
            if (number <= 0.0)
                dial.value = m_text("dial.own");
        }
        for (std::size_t j = 0; j < asset.dials[i].notches.size(); ++j)
        {
            ShownNotch notch;
            const std::string word = "notch." + asset.dials[i].notches[j], said = m_text(word);
            const std::string own = "notch." + asset.dials[i].name + "." + asset.dials[i].notches[j], exact = m_text(own);        // "tight" says more than half
            notch.name = exact != own ? exact : said == word ? asset.dials[i].notches[j] : said;
            const std::string& told = asset.dials[i].notches[j];
            if (!told.empty() && std::isdigit(static_cast<unsigned char>(told[0])))
                notch.name += asset.dials[i].name == "radius" || asset.dials[i].name == "height" ? " m" : asset.dials[i].name == "duration" ? " s" : "";
            notch.on = static_cast<int>(j) == stand[i];
            const std::string about = "notch.about." + told, does = notch.on ? m_text(about) : about;           // what the chosen one does, where a word does not say it
            dial.told = does != about ? Rml::String(does) : dial.told;
            notch.quiet = !notch.on && contents().lists("command.quiet", asset.dials[i].name + "/" + told);
            notch.off = asset.dials[i].name == "count" && asset.charges >= 0 && std::atoi(told.c_str()) > asset.charges;       // so many do not fall now
            dial.notches.push_back(notch);
        }
        seconds *= asset.dials[i].costAt(stand[i]);
        if (asset.dials[i].name == "duration")
        {
            const double lasts = asset.dials[i].goes() ? asset.dials[i].numberAt(stand[i]) : std::atof(asset.dials[i].notches[stand[i]].c_str());
            least = asset.lasts > 0.0 ? lasts + 15.0 : least;
            before = asset.runsFirst ? lasts : 0.0;
        }
        dials.push_back(dial);
    }
    cost = filled(m_text("command.cost"), "#", clock(static_cast<int>(before + std::max(least, seconds) + 0.5)));
    if (asset.follow > 0.0)
        cost = joined(cost, filled(m_text("command.costAlong"), "#", clock(static_cast<int>(before + std::max(least, seconds * asset.follow) + 0.5))));
}

// In a few words, for the line of what he has in his hand: how far and how long, and whatever he has changed.
std::string CommandPage::summaryOf(const CommandAsset& asset, const std::vector<ShownDial>& dials) const
{
    const std::vector<int> stand = notchesOf(asset);
    std::string told;
    for (std::size_t i = 0; i < dials.size() && i < asset.dials.size(); ++i)
    {
        const std::string& name = asset.dials[i].name;
        const bool always = asset.dials[i].goes() && (name == "radius" || name == "duration" || name == "shells" || name == "places");
        if (!always && stand[i] == asset.dials[i].start)
            continue;
        std::string value = dials[i].value;
        for (const ShownNotch& notch : dials[i].notches)
            value = notch.on ? notch.name : value;
        told = joined(told, name == "shells" || name == "places" ? filled(m_text("sum." + name), "#", value) : value);
    }
    return told;
}

// A vehicle out of the list: it is in his hand at once, where it can be had.
void CommandPage::rideAt(int at)
{
    for (const CommandAsset& asset : m_now.assets)
        if (asset.number == CommandAsset::Vehicle && at >= 0 && at < static_cast<int>(asset.rides.size()))
        {
            m_game.say("press");
            m_ride = asset.rides[at].vehicle;
            const bool ready = !asset.lost && !asset.away && asset.left <= 0 && asset.why.empty();
            if (ready && asset.rides[at].why.empty())
            {
                m_order = -1;
                m_apexed = false;
                m_trace.clear();
                m_tool = asset.number;
            }
            else if (m_tool == asset.number)
                m_tool = -1;
        }
    fill();
}

const CommandRide* CommandPage::rideOf(const CommandAsset& asset) const
{
    const CommandRide* first = 0;
    for (const CommandRide& one : asset.rides)
        if (one.vehicle == m_ride && one.why != "empty")           // there will be none of it any more: what he had chosen gives way to another one
            return &one;
        else if (!first || (!first->why.empty() && one.why.empty()))
            first = &one;
    return first;
}

std::string CommandPage::toldOf(const CommandRide& ride) const
{
    return ride.why == "cooldown" ? filled(m_text("command.in"), "#", clock(ride.left)) : ride.why.empty() ? m_text("command.ready") : m_text("ride." + ride.why);
}

// Its settings unfold below it, and those of another one fold up. Nothing is armed by that.
void CommandPage::setsAt(int at)
{
    if (at < 0 || at >= static_cast<int>(m_now.assets.size()) || (m_now.assets[at].dials.empty() && m_now.assets[at].rides.empty()))
        return;
    m_game.say("press");
    m_sets = m_sets == m_now.assets[at].number ? -1 : m_now.assets[at].number;
    fill();
}

// What he does next with what he has in his hand.
const char* CommandPage::pressText() const
{
    if (m_tool == CommandAsset::Scan)
        return "command.pressScan";
    if (m_apexed)
        return "command.pressTurn";
    if (endNow() != route::Still)
        return "command.pressWay";
    if (m_eyes >= 0)
        return "command.pressImage";
    for (const CommandAsset& one : m_now.assets)
        for (const CommandDial& dial : one.dials)
            if (one.number == m_tool && dial.name == "radius" && dial.goes())
                return "command.pressWheel";
    return "command.press";
}

void CommandPage::fillTools()
{
    std::vector<ShownTool> tools, orders, running;
    for (const CommandAsset& asset : m_now.assets)
    {
        ShownTool one;
        one.icon = asset.icon.empty() ? picture(asset.name) : Rml::String("image( \"") + asset.icon + "\" contain center center )";
        one.name = m_text(asset.title.empty() ? "order." + asset.name : asset.title);
        one.armed = m_tool == asset.number;
        one.key = m_now.commands && asset.number < 5 ? m_game.commandKey(asset.name) : std::string();       // those of a mod have none
        const bool runs = asset.running > 0;
        one.armed = one.armed || (asset.aims && m_eyes == kGunner);
        one.tone = asset.cut && asset.back > 0 ? 2 : asset.lost || asset.why == "empty" ? 3 : runs ? 1 : asset.away || asset.left > 0 || !asset.why.empty() ? 2 : 0;
        one.off = one.tone != 0 && !asset.aims;
        one.told = asset.aims ? filled(m_text(one.armed ? "command.aiming" : "command.aims"), "#", clock(asset.running)) : asset.cut && asset.back > 0 ? filled(m_text("command.back"), "#", clock(asset.back)) : asset.lost ? m_text(asset.cut ? "command.cut" : asset.number < 5 ? "command.lost." + asset.name : "command.lost.own") : !asset.why.empty() ? asset.why == "busy" ? filled(m_text("command.why.busy"), "#", clock(asset.left)) : m_text("command.why." + asset.why) : runs ? filled(m_text("command.runs"), "#", clock(asset.running))
                 : asset.away ? m_text(!m_now.alive ? m_now.lived ? "command.dead" : "command.notIn" : m_now.reach.post > 0 && !m_now.reach.stands ? "command.noPost" : "command.away")
                 : asset.left > 0 ? filled(m_text("command.in"), "#", clock(asset.left)) : m_text(!one.armed ? "command.ready" : asset.number == CommandAsset::Scan ? "command.again" : "command.where");
        if (asset.left > 0 && asset.damage > 0 && !asset.away)
            one.told = joined(one.told, m_text("command.slower"));
        if (asset.charges > 0)
            one.told = joined(one.told, filled(m_text("command.charges"), "#", std::to_string(asset.charges)));
        std::vector<ShownDial> dials;
        std::string cost;
        one.sets = !asset.dials.empty() || !asset.rides.empty();
        one.open = one.sets && m_sets == asset.number;
        if (one.open || (one.armed && one.sets))
            dialsOf(asset, dials, cost);
        const CommandRide* const falls = rideOf(asset);
        const std::string set = joined(one.armed && falls ? falls->name : std::string(), one.armed ? summaryOf(asset, dials) : std::string());
        if (falls && one.tone == 0 && !falls->why.empty())          // the asset is ready, but not the one that he has chosen
        {
            one.told = joined(falls->name, toldOf(*falls));
            one.tone = falls->why == "empty" ? 3 : 2;
            one.off = true;
        }
        else if (falls && one.tone == 0 && !one.armed && asset.rides.size() > 1)
            one.told = joined(falls->name, one.told);
        for (const CommandRide& ride : one.open ? asset.rides : std::vector<CommandRide>())
        {
            ShownRide shown;
            shown.icon = ride.icon.empty() ? picture(asset.name) : Rml::String("image( \"") + ride.icon + "\" contain center center )";
            shown.name = ride.name;
            shown.told = ride.why == "cooldown" && ride.left < asset.left ? filled(m_text("command.in"), "#", clock(asset.left)) : ride.why.empty() && asset.left > 0
                       ? filled(m_text("command.in"), "#", clock(asset.left)) : toldOf(ride);         // nothing falls before the asset itself is ready
            shown.left = ride.remain > 0 ? filled(m_text("ride.left"), "#", std::to_string(ride.remain)) : std::string();
            shown.on = falls == &ride || (falls && falls->vehicle == ride.vehicle);
            shown.off = !ride.why.empty();
            one.rides.push_back(shown);
        }
        one.hint = one.open && !asset.hint.empty() ? m_text(asset.hint) : std::string();
        if (!set.empty())
            one.told = set;
        else if (one.armed && !asset.hint.empty())
            one.told = m_text(asset.hint);
        else if (one.armed && asset.speed > 0.0 && endOnWay() != route::Still)
            one.told = m_text(asset.follow > 0.0 ? "command.whereAll" : "command.whereWay");
        else if (one.armed && asset.follow > 0.0)
            one.told = m_text("command.whereOrSquad");
        one.part = asset.lost || !asset.why.empty() ? "0%" : asset.left <= 0 || runs ? "100%" : percent(asset.whole > 0 ? 1.0 - static_cast<double>(asset.left) / asset.whole : 0.0);
        if (one.open)
        {
            one.dials.swap(dials);
            one.cost = asset.dials.empty() ? std::string() : cost;
        }
        tools.push_back(one);
    }
    const bool some = !chosen().empty() || m_eyes >= 0;                 // through a camera it goes to the squad of that man
    const std::vector<Order> all = m_now.commands ? ordersNow() : std::vector<Order>();
    for (std::size_t i = 0; i < all.size(); ++i)
    {
        ShownTool one;
        one.icon = picture(all[i].icon);
        one.name = m_text(all[i].name);
        one.armed = m_order == static_cast<int>(i);
        one.off = !some;
        one.key = m_game.commandKey(all[i].icon);
        orders.push_back(one);
    }
    for (const CardRing& ring : m_now.rings)
    {
        if (ring.tone == "foe" || ring.tone == "radar")
            continue;                           // he does not know for how long; and that of a vehicle is no asset
        ShownTool one;
        one.icon = picture(ring.tone);
        one.name = m_text("order." + ring.tone);
        one.told = filled(m_text("command.runs"), "#", clock(ring.seconds));
        if (!ring.what.empty())
            one.told = joined(m_text("notch." + ring.what), one.told);
        if (ring.room > 0)
            one.told = joined(filled(m_text("command.room"), "#", std::to_string(ring.room)), one.told);
        if (ring.squad > 0)
            one.told = joined(one.told, filled(m_text(ring.room > 0 ? "command.forSquad" : "command.along"), "#", std::to_string(ring.squad)));
        running.push_back(one);
    }
    put(m_narrowTools, tools.size() > 6, "cmdNarrow");
    put(m_tools, tools, "cmdTools");
    put(m_orders, orders, "cmdOrders");
    put(m_running, running, "cmdRunning");
    put(m_arms, m_order >= 0 || m_tool >= 0, "cmdArms");
    const FieldMessage* const last = m_now.log.empty() ? 0 : &m_now.log.back();        // why the server has not done it
    const bool refused = m_order < 0 && m_tool < 0 && last && last->who == "\x1fradio.refused" && last->seconds < 6;
    put(m_refused, refused || (m_unsent && !m_said.empty()), "cmdRefused");
    put(m_hint, Rml::String(refused ? joined(spoken(m_text, last->who), spoken(m_text, last->says)) : !wayNow().empty() ? filled(m_text("command.pressWayOn"), "#", wayTold()) : m_order >= 0 || m_tool >= 0 ? m_text(pressText()) : !m_said.empty() ? m_unsent ? m_text("command.unsent") : filled(m_text("command.sent"), "#", m_text(m_said))
                            : !m_now.commands ? std::string() : m_eyes >= 0 ? m_text(m_eyes == kGunner ? "command.pressGunner" : "command.pressPicture") : some ? m_text("command.pressRight")
                            : m_text("command.chooseSquad")), "cmdHint");
    double wide = 0.0;
    bool cone = false;
    for (const CommandAsset& asset : m_now.assets)
        if (asset.number == m_tool)
        {
            wide = wideOf(asset);
            cone = coneOf(asset);
        }
    wayTool();
    const bool ways_ = m_draws == 1 && !m_trace.empty();
    put(m_ways, ways_, "cmdWays");
    put(m_wayShort, m_trace.size() < 2, "cmdWayShort");
    put(m_wayTold, ways_ ? Rml::String(filled(m_text(m_trace.size() == 1 ? "command.waySteps1" : "command.waySteps"), "#", std::to_string(m_trace.size())) + "  \xC2\xB7  " + wayTold()) : Rml::String(), "cmdWayTold");
    if (m_draws == 1)                           // a cone looks along its way: about as far to either side as half of its reach
    {
        wide = cone ? 0.5 * wide : wide;
        cone = m_apexed = false;
    }
    if (!m_apexed)
        m_card.aimFrom(false);
    m_card.aims(m_eyes < 0 ? wide : 0.0, cone);
    m_card.placing(m_eyes < 0 && (m_tool >= 0 || m_order >= 0));
    // What can go along with a squad holds on to the one that he points at, and says so before he presses.
    double x = 0.0, z = 0.0;
    int squad = 0;
    for (const CommandAsset& asset : m_now.assets)
        if (asset.number == m_tool && asset.follow > 0.0 && m_eyes < 0 && m_trace.empty() && !m_apexed && m_card.pointer(x, z))
            squad = troopAt(x, z);
    std::string whom;
    for (const CommandSquad& one : m_now.squads)
        if (squad && one.number == squad)
            whom = filled(m_text("command.goesWith"), "#", std::to_string(squad) + " " + one.name);
    m_card.snaps(squad ? "s" + std::to_string(squad) : std::string(), whom);
    // With nothing in his hand a ring goes about the one of the enemy whom a press would tell his side of.
    double atX = 0.0, atZ = 0.0;
    const bool points = m_now.commands && m_eyes < 0 && m_tool < 0 && m_order < 0 && m_card.pointer(x, z) && !troopAt(x, z) && !m_menu.isOpen()
                     && m_game.commandSpots(x, z, std::max(4.0, m_card.metresOf(16.0)), atX, atZ, false) != 0;
    m_card.rounds(points, atX, atZ);
}

double CommandPage::wideOf(const CommandAsset& asset) const
{
    const std::vector<int> stand = notchesOf(asset);
    double wide = asset.radius;
    for (std::size_t i = 0; i < asset.dials.size() && i < stand.size(); ++i)
        if (asset.dials[i].name == "radius" && asset.dials[i].goes())
            wide = asset.dials[i].numberAt(stand[i]) > 0.0 ? asset.dials[i].numberAt(stand[i]) : wide;
        else if (asset.dials[i].name == "radius")
        {
            const std::string& told = asset.dials[i].notches[stand[i]];
            const bool times = told.size() > 1 && told[0] == 'x';
            const double number = std::atof(told.c_str() + (times ? 1 : 0));
            wide = times && number > 0.0 ? number * asset.radius : number > 0.0 ? number : wide;
        }
    if (coneOf(asset))
        wide *= kConeReach;
    return wide;
}

void CommandPage::fillSites()
{
    std::vector<ShownSite> sites;
    for (const CommandPost& post : m_now.posts)
    {
        ShownSite one;
        one.name = m_text("command.post." + post.name);
        one.tone = !post.standing && post.back > 0 ? 1 : !post.standing ? 2 : post.health < 60 || post.standing < post.total ? 1 : 0;
        std::string flag;                       // that it hangs on, and that is not his now
        if (post.cut && m_spawn.card)
            for (const CardFlag& known : m_spawn.card->flags)
                if (known.told.id == post.flag)
                    flag = known.name;
        const bool cut = !post.standing && post.cut;
        one.told = cut && post.back > 0 ? filled(m_text("command.back"), "#", clock(post.back)) : cut ? joined(m_text("command.cut"), flag) : !post.standing ? m_text("command.gone") : std::to_string(post.health) + " %";
        if (post.total > 1 && !cut)
            one.told = joined(one.told, std::to_string(post.standing) + " / " + std::to_string(post.total));
        if (!post.who.empty())
            one.told = joined(one.told, post.who);
        else if (one.tone && m_now.commands && m_now.speaks && !(cut && post.back > 0))      // nothing to do but wait
            one.deed = cut ? flag.empty() ? std::string() : m_text("command.takeBack") : m_text("command.repair");
        sites.push_back(one);
    }
    put(m_sites, sites, "cmdSites");

    const CommandScreen::Near& reach = m_now.reach;
    std::string told;
    if (reach.post > 0 && !reach.stands)
        told = m_text("command.reach.gone");
    else if (reach.post > 0 && reach.metres < 0)
        told = m_text(m_now.lived ? "command.reach.dead" : "command.reach.notIn");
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

// Who of his is there, who is on the way, and how many of the others have been seen: beside what the map says of a flag that he has pressed.
std::vector<std::pair<std::string, std::string>> CommandPage::atFlag(int flag) const
{
    std::vector<std::pair<std::string, std::string>> facts;
    const MapCard* const card = m_spawn.card.get();
    if (!card || flag < 0 || flag >= static_cast<int>(card->flags.size()))
        return facts;
    const double x = card->flags[flag].told.x, z = card->flags[flag].told.z, around = std::max(80.0, card->flags[flag].told.radius * 2.0);
    std::string here, comes;
    for (const CommandSquad& squad : m_now.squads)
    {
        const bool there = squad.there && std::hypot(squad.x - x, squad.z - z) < around;
        std::string& words = there ? here : comes;
        if (there || (squad.duty.kind && std::hypot(squad.duty.x - x, squad.duty.z - z) < around))
            words += (words.empty() ? "" : ", ") + std::to_string(squad.number);
    }
    const int seen = static_cast<int>(std::count_if(m_now.people.begin(), m_now.people.end(), [&](const CardPerson& one) {
        return (one.kind == CardPerson::Enemy || one.kind == CardPerson::EnemyRide) && std::hypot(one.x - x, one.z - z) < around;
    }));
    facts.push_back({ m_text("command.here"), here.empty() ? "\xE2\x80\x93" : here });
    facts.push_back({ m_text("command.comes"), comes.empty() ? "\xE2\x80\x93" : comes });
    facts.push_back({ m_text("command.seen"), std::to_string(seen) });
    return facts;
}

// Where a squad is going, and what for: what it has been told, or what its bots have set out to do. False: nowhere in particular.
// The screen of the original commander had a button for each class and each kind of vehicle. How many there are is of those whom the map shows; the men aboard are not told apart.
void CommandPage::fillRoles()
{
    static const char* const kKinds[] = { "tank", "apc", "helicopter", "jeep", "jet", "antiair", "boat" };            // VehicleHudCompTemplate::getVehicleType
    std::map<std::string, int> count;
    for (const CardPerson& one : m_now.people)
    {
        if (one.role.empty())
            continue;
        ++count[one.role];
        if (one.kind == CardPerson::Ride || one.kind == CardPerson::Empty)
            m_rides.emplace(one.role, one.icon);
    }
    const std::vector<std::string>& offers = contents().list("chief.seeks");
    const auto offered = [&offers](const char* what) { return std::find(offers.begin(), offers.end(), what) != offers.end(); };
    std::vector<CardRole> all;
    if (m_now.commands && offered("classes"))
        for (const SpawnClass& one : m_spawn.classes)
            if (!one.icon.empty() && std::none_of(all.begin(), all.end(), [&](const CardRole& other) { return other.id == one.icon; }))
                all.push_back({ one.icon, one.name, one.icon, count[one.icon], false });
    if (m_now.commands && offered("vehicles"))
        for (const auto& one : m_rides)
            all.push_back({ one.first, m_text(std::string("kind.") + kKinds[one.first.back() - '0'] + ".many"), one.second, count[one.first], true });
    m_card.roles(all);
}

bool CommandPage::goalOf(const CommandSquad& squad, double& x, double& z, std::string& icon) const
{
    static const char* const kOfOrder[] = { "go", "attack", "defend", "repair", "destroy", "destroy", "attack" };           // 4 to 10
    static const std::pair<const char*, const char*> kOfJob[] = { { "move", "go" }, { "take", "attack" }, { "hold", "defend" }, { "destroy", "destroy" }, { "repair", "repair" },
                                                                  { "transport", "vehicle" }, { "follow", "follow" } };
    if (squad.duty.kind >= 4 && squad.duty.kind <= 10)
    {
        x = squad.duty.x;
        z = squad.duty.z;
        icon = kOfOrder[squad.duty.kind - 4];
        return true;
    }
    for (const auto& job : kOfJob)
        if (squad.job == job.first && m_spawn.card && !squad.place.empty())
            for (const CardFlag& flag : m_spawn.card->flags)
                if (flag.name == squad.place)
                {
                    x = flag.told.x;
                    z = flag.told.z;
                    icon = job.second;
                    return true;
                }
    return false;
}

// Every squad has a colour of its own, in the list and here: the badge with its number is its leader, the small marks of that colour are its men, and a line of it
// goes to the place where it is sent. What it does there hangs above that place, so that the names of the flags can be read.
void CommandPage::fillMap()
{
    std::vector<CardPerson> people = m_now.people;
    const std::vector<int> picked = chosen();
    const auto his = [&picked](int squad) { return std::find(picked.begin(), picked.end(), squad) != picked.end(); };
    std::vector<int> leaders;
    for (const CommandSquad& squad : m_now.squads)
        if (squad.there && !squad.men.empty())
            leaders.push_back(squad.men[0].first);
    std::map<int, std::string> roles;           // of whom the badge of his squad stands for below
    for (CardPerson& person : people)
    {
        if (person.player != CardStand::kNobody)
            roles[person.player] = person.role;
        const bool ours = person.kind == CardPerson::Ally || person.kind == CardPerson::Own || person.kind == CardPerson::Ride;
        person.lit = person.squad && his(person.squad);
        if (ours && person.squad)
            person.colour = Card::squadColour(person.squad, 0);
    }
    // Those of a squad that he has chosen are always there.
    people.erase(std::remove_if(people.begin(), people.end(), [&](const CardPerson& one) {
        const bool foot = one.kind == CardPerson::Ally || one.kind == CardPerson::Own;
        if (one.kind == CardPerson::Empty)
            return !m_card.shows(Card::Rides) && !m_card.seeks(one.role);
        return (foot && std::find(leaders.begin(), leaders.end(), one.player) != leaders.end())
            || (!one.lit && !m_card.seeks(one.role) && !m_card.shows(one.kind == CardPerson::Enemy || one.kind == CardPerson::EnemyRide ? Card::Enemies : one.kind == CardPerson::Ride ? Card::Rides : Card::Soldiers));
    }), people.end());
    const bool orders = m_card.shows(Card::Orders);
    std::vector<CardWay> ways;
    std::vector<CardPerson> goals;
    for (std::size_t i = 0; i < m_now.squads.size(); ++i)
    {
        const CommandSquad& squad = m_now.squads[i];
        const std::string colour = Card::squadColour(squad.number, 0);
        if (squad.there)
        {
            CardPerson one(squad.x, squad.z, std::to_string(squad.number), his(squad.number) ? CardPerson::TroopChosen : CardPerson::Troop);
            one.tone = i < m_troops.size() ? m_troops[i].tone : 0;
            one.colour = colour;
            one.key = "s" + std::to_string(squad.number);
            one.player = squad.men.empty() ? CardStand::kNobody : squad.men[0].first;       // its leader
            one.role = roles.count(one.player) ? roles[one.player] : std::string();
            one.turns = one.player != CardStand::kNobody;
            people.push_back(one);
        }
        double x = 0.0, z = 0.0;
        std::string icon;
        if (!(his(squad.number) || orders) || !goalOf(squad, x, z, icon))
            continue;
        if (squad.there && std::hypot(x - squad.x, z - squad.z) < contents().number("command.arrived"))
            continue;                           // its leader is there: his own mark says so
        CardPerson goal(x, z, std::to_string(squad.number), CardPerson::Duty);
        goal.key = "o" + std::to_string(squad.number);
        goal.icon = "images/order_" + icon + ".png";
        goal.colour = colour;
        goal.lit = his(squad.number);
        for (const CardPerson& before : goals)
            goal.beside += std::hypot(before.x - x, before.z - z) < 40.0;
        goals.push_back(goal);
        if (squad.there && std::hypot(x - squad.x, z - squad.z) > 25.0)
        {
            CardWay way;                        // from where it is to what it does
            way.path = { { squad.x, squad.z }, { x, z } };
            way.from = "s" + std::to_string(squad.number);
            way.colour = colour;
            way.lit = his(squad.number);
            ways.push_back(way);
        }
    }
    arrows(ways, goals);
    people.insert(people.begin(), goals.begin(), goals.end());         // below those who stand there
    people.insert(people.end(), m_spawn.falls.begin(), m_spawn.falls.end());
    std::vector<CardMark> marks;
    airWays(ways, marks);
    m_card.ways(ways, marks);
    m_card.tells(atFlag(m_card.pickedFlag()));
    for (const CommandAsk& ask : m_now.asks)
    {
        if (!ask.placed)
            continue;
        people.push_back({ ask.x, ask.z, std::string(), CardPerson::Wish });
        people.back().icon = ask.icon.empty() ? "images/order_" + ask.name + ".png" : ask.icon;
        people.back().key = "ask " + ask.key;
        people.back().word = ask.squads.empty() ? std::string() : std::to_string(ask.squads[0]);
    }
    if (m_now.there)
    {
        people.push_back({ m_now.x, m_now.z, std::string(), CardPerson::Himself });
        people.back().player = CardStand::kSelf;
        people.back().turns = true;
    }
    std::vector<CardRing> rings = m_now.rings;
    m_fired.erase(std::remove_if(m_fired.begin(), m_fired.end(), [this](const Fired& one) { return m_clock > one.until || one.until - m_clock > 60.0; }), m_fired.end());
    for (const Fired& one : m_fired)
    {
        CardRing ring;
        ring.x = one.x;
        ring.z = one.z;
        ring.metres = std::max(12.0, one.metres);
        ring.tone = "fire";
        ring.key = std::to_string(static_cast<long>(one.x)) + "/" + std::to_string(static_cast<long>(one.z));
        rings.push_back(ring);
    }
    for (CardRing& ring : rings)
    {
        if (ring.tone == "fire")
        {
            ring.label = m_text("command.falls");
            continue;
        }
        if (ring.tone == "radar")               // of a vehicle: a circle, and no words
            continue;
        ring.label = ring.tone == "foe" || ring.tone == "jam" ? jamCalled(m_text, ring) : joined(m_text("order." + ring.tone), clock(ring.seconds));
        if (ring.room > 0)
            ring.label = joined(ring.label, filled(m_text("command.room"), "#", std::to_string(ring.room)));
        if (ring.squad > 0)
            ring.label = joined(ring.label, filled(m_text(ring.room > 0 ? "command.forSquad" : "command.along"), "#", std::to_string(ring.squad)));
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
