// [CHOSEN, not recovered] See ModernMenuRules.h and docs/match-rules.md.
#if defined(BF2_MODERN_MENU_UI)              // Menu/Modern/ModernMenu.cmake; nothing in the engine's own objects
#include "ModernMenuRules.h"
#include "ModernMenuWords.h"

#include "ModernMenuCard.h"

#include "../../Game/Pages/PageContents.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>

namespace modernmenu {

using namespace dice::hfe::matchrules;
using dice::hfe::pages::contents;

namespace {

const char kAsset[] = "asset.";             // before the name of what a commander has: no rule, but a switch like one

// The lines of the weather, one below the other: which, for how long, which one then, and so on. -1: it is none of them.
int weatherLine(const std::string& name)
{
    for (int i = 0; i < 6; ++i)
        if (name == offer(weatherAt(i)).name)
            return 2 * i;
        else if (weatherFor(i) != RuleCount && name == offer(weatherFor(i)).name)
            return 2 * i + 1;
    return -1;
}

bool isAsset(const std::string& name) { return name.compare(0, sizeof kAsset - 1, kAsset) == 0; }

// "15", or "10-90/5": from 10 to 90, by 5.
void take(std::vector<int>& all, const std::string& word)
{
    int from = 0, to = 0, by = 1;
    if (std::sscanf(word.c_str(), "%9d-%9d/%9d", &from, &to, &by) < 2 || by < 1 || (to - from) / by > 1000)
        return all.push_back(std::atoi(word.c_str()));
    for (int value = from; value <= to; value += by)
        all.push_back(value);
}

std::vector<std::string> namesIn(const std::string& list)
{
    std::vector<std::string> names;
    for (std::size_t from = 0; from < list.size();)
    {
        const std::size_t end = std::min(list.find(',', from), list.size());
        names.push_back(list.substr(from, end - from));
        from = end + 1;
    }
    return names;
}

std::string word(const Rml::VariantList& with, size_t place)
{
    return place < with.size() ? with[place].Get<Rml::String>() : std::string();
}

bool same(const ShownRule& a, const ShownRule& b)
{
    return a.name == b.name && a.title == b.title && a.value == b.value && a.advice == b.advice && a.fill == b.fill && a.rail == b.rail
        && a.choice == b.choice && a.toggle == b.toggle && a.on == b.on && a.first == b.first && a.last == b.last && a.met == b.met && a.off == b.off
        && a.own == b.own && a.does == b.does;
}

bool same(const ShownTab& a, const ShownTab& b) { return a.name == b.name && a.label == b.label && a.chosen == b.chosen; }

bool same(const ShownMatch& a, const ShownMatch& b) { return a.name == b.name && a.note == b.note && a.chosen == b.chosen; }

template <class T> bool differs(const std::vector<T>& a, const std::vector<T>& b)
{
    return a.size() != b.size() || !std::equal(a.begin(), a.end(), b.begin(), [](const T& one, const T& other) { return same(one, other); });
}

} // anonymous namespace

Rules::Rules(GameSetup& setup, Matches& matches, Text text) : m_setup(setup), m_matches(matches), m_text(std::move(text)) {}

void Rules::bind(Rml::DataModelConstructor& model, std::function<void(bool click)> changed)
{
    if (auto rule = model.RegisterStruct<ShownRule>())
    {
        rule.RegisterMember("name", &ShownRule::name);
        rule.RegisterMember("title", &ShownRule::title);
        rule.RegisterMember("value", &ShownRule::value);
        rule.RegisterMember("advice", &ShownRule::advice);
        rule.RegisterMember("fill", &ShownRule::fill);
        rule.RegisterMember("rail", &ShownRule::rail);
        rule.RegisterMember("choice", &ShownRule::choice);
        rule.RegisterMember("does", &ShownRule::does);
        rule.RegisterMember("toggle", &ShownRule::toggle);
        rule.RegisterMember("on", &ShownRule::on);
        rule.RegisterMember("first", &ShownRule::first);
        rule.RegisterMember("last", &ShownRule::last);
        rule.RegisterMember("met", &ShownRule::met);
        rule.RegisterMember("own", &ShownRule::own);
        rule.RegisterMember("off", &ShownRule::off);
    }
    model.RegisterArray<std::vector<ShownRule>>();
    if (auto match = model.RegisterStruct<ShownMatch>())
    {
        match.RegisterMember("name", &ShownMatch::name);
        match.RegisterMember("label", &ShownMatch::label);
        match.RegisterMember("note", &ShownMatch::note);
        match.RegisterMember("chosen", &ShownMatch::chosen);
        match.RegisterMember("asks", &ShownMatch::asks);
    }
    model.RegisterArray<std::vector<ShownMatch>>();
    if (auto tab = model.RegisterStruct<ShownTab>())
    {
        tab.RegisterMember("name", &ShownTab::name);
        tab.RegisterMember("label", &ShownTab::label);
        tab.RegisterMember("chosen", &ShownTab::chosen);
    }
    model.RegisterArray<std::vector<ShownTab>>();
    model.Bind("ruleTab", &m_tab);
    model.Bind("ruleTabs", &m_tabs);
    model.Bind("rules", &m_rows);
    model.Bind("rulesLacking", &m_lacking);
    model.Bind("lackTold", &m_lackTold);
    model.Bind("lackOpen", &m_lackOpen);
    model.Bind("ownBots", &m_own);
    model.Bind("advisedBots", &m_met);
    model.Bind("savedMatches", &m_saved);
    model.Bind("matchName", &m_name);
    model.Bind("configName", &m_config);
    model.Bind("configOpens", &m_opens);
    model.Bind("configNames", &m_names);
    model.Bind("configDiffers", &m_differs);
    model.Bind("configKept", &m_kept);

    const auto on = [&](const char* name, std::function<void(const Rml::VariantList&)> action) {
        model.BindEventCallback(name, [action, changed](Rml::DataModelHandle, Rml::Event&, const Rml::VariantList& with) {
            action(with);
            changed(true);
        });
    };
    on("ruleShow", [this](const Rml::VariantList& with) { showTab(word(with, 0)); });
    on("ruleLacking", [this](const Rml::VariantList&) {
        m_lackOpen = !m_lackOpen;
        m_model.DirtyVariable("lackOpen");
    });
    on("ruleStep", [this](const Rml::VariantList& with) {
        const std::string name = word(with, 0);
        const std::vector<int> all = values(name);
        if (all.empty())
            return;
        const int by = std::atoi(word(with, 1).c_str()), from = current(name);
        // One that is not offered lies between two of a scale. Those of a choice stand in the order that one looks for them.
        auto at = std::find(all.begin(), all.end(), from);
        const bool offered = at != all.end();
        if (!offered)
            at = std::find_if(all.begin(), all.end(), [from](int one) { return one > from; });
        const int next = static_cast<int>(at - all.begin()) + (by > 0 && !offered ? 0 : by);
        set(name, all[std::max(0, std::min(static_cast<int>(all.size()) - 1, next))]);
    });
    on("ruleBack", [this](const Rml::VariantList& with) { leave(word(with, 0)); });
    on("ruleSwitch", [this](const Rml::VariantList& with) {
        const std::string name = word(with, 0);
        if (!isAsset(name))
            return set(name, current(name) ? 0 : 1);
        std::vector<std::string> without = namesIn(m_setup.without);
        const std::string id = name.substr(sizeof kAsset - 1);
        const auto there = std::find(without.begin(), without.end(), id);
        if (there == without.end())
            without.push_back(id);
        else
            without.erase(there);
        m_setup.without.clear();
        for (const std::string& one : without)
            m_setup.without += (m_setup.without.empty() ? "" : ",") + one;
        m_changed = true;
    });
    model.BindEventCallback("ruleRail", [this, changed](Rml::DataModelHandle, Rml::Event& event, const Rml::VariantList& with) {
        const std::string name = word(with, 0);
        const std::vector<int> all = values(name);
        Rml::Element* const rail = event.GetCurrentElement();
        const float width = rail ? rail->GetBox().GetSize().x : 0.0f;
        if (width <= 0.0f || all.empty())
            return;
        const float x = event.GetParameter<float>("mouse_x", 0.0f) - rail->GetAbsoluteOffset(Rml::BoxArea::Content).x;
        set(name, all[static_cast<size_t>(std::max(0.0f, std::min(1.0f, x / width)) * (all.size() - 1) + 0.5f)]);
        changed(false);
    });
    on("botsAdvised", [this](const Rml::VariantList&) {
        for (const char* one : { "count", "share", "level1", "level2", "range" })
            if (advised(one) != -2)
                set(one, advised(one));
    });
    on("botsOfMap", [this](const Rml::VariantList&) {
        takeBots(m_setup, GameSetup());
        keepBots(m_matches, m_setup, m_setup.map);
        m_changed = true;
    });
    on("botsEverywhere", [this](const Rml::VariantList&) {
        m_matches.maps.clear();
        keepBots(m_matches, m_setup, "*");
        recallBots(m_matches, m_setup);
        for (GameSetup& one : m_matches.list)
            takeBots(one, m_setup);
        m_changed = true;
    });
    on("matchPick", [this](const Rml::VariantList& with) {
        pick(word(with, 0));
        m_opens = false;
        m_model.DirtyVariable("configOpens");
    });
    on("configOpen", [this](const Rml::VariantList&) {
        m_opens = !m_opens;
        m_dropping.clear();
        name(false);
        m_model.DirtyVariable("configOpens");
    });
    on("configAs", [this](const Rml::VariantList&) { name(!m_names); });
    on("configBack", [this](const Rml::VariantList&) { pick(m_matches.config); });
    on("matchSave", [this](const Rml::VariantList& with) {
        if (word(with, 0) == "again")           // under the name that it has
            m_name = m_matches.config;
        save();
    });
    // Two presses: what is gone is gone.
    on("matchDrop", [this](const Rml::VariantList& with) {
        const std::string name = word(with, 0);
        if (m_dropping != name)
        {
            m_dropping = name;
            return;
        }
        dropMatch(m_matches, name);
        m_dropping.clear();
        m_changed = true;
    });
}

void Rules::save()
{
    const std::string name = plainName(m_name);
    if (name.empty())
        return;
    keepMatch(m_matches, m_setup, name);
    m_matches.config = name;
    m_changed = true;
    this->name(false);
}

void Rules::name(bool on)
{
    m_names = on;
    m_name.clear();
    m_types = on;
    m_opens = m_opens && !on;
    for (const char* const one : { "configNames", "configOpens", "matchName" })
        m_model.DirtyVariable(one);
}

bool Rules::back()
{
    if (!m_opens && !m_names)
        return false;
    m_opens = false;
    name(false);
    return true;
}

void Rules::showTab(const std::string& tab)
{
    m_turns = m_turns || m_tab != tab;
    m_tab = tab;
    m_model.DirtyVariable("ruleTab");
}

bool Rules::changed()
{
    const bool was = m_changed;
    m_changed = false;
    return was;
}

std::vector<int> Rules::values(const std::string& name) const
{
    std::vector<int> all;
    if (name == "count")
        for (int i = 1; i <= contents().whole("match.mostBots"); ++i)
            all.push_back(i);
    if (name == "count")
        return all;
    const int rule = ruleNamed(name);
    for (const std::string& one : contents().list("match." + name + ".values"))
        if (rule < 0 || one.find('-', 1) != std::string::npos)
            take(all, one);
        else
            all.push_back(valueOf(static_cast<Rule>(rule), one));
    if (all.empty())
        all = { 0, 1 };
    if (name == "rounds" && m_matches.edited >= 0)              // the next map of the list would never come
        all.erase(std::remove(all.begin(), all.end(), 0), all.end());
    return all;
}

int Rules::start(const std::string& name) const
{
    const Defaults none, &mod = m_card ? m_card->defaults : none;
    if (name == "count")
        return mod.bots;
    if (name == "minutes")
        return 0;
    if (name == "tickets")
        return 100;
    if (name == "downTime")
        return m_downTime;
    if (name == "startDelay")
        return m_setup.bots ? 0 : m_startDelay;                 // ServerGameLogic waits for people alone
    const int rule = ruleNamed(name);
    return rule < 0 ? contents().whole("match." + name + ".start") : ofMod(static_cast<Rule>(rule), mod);
}

bool Rules::chosen(const std::string& name) const
{
    if (name == "count")
        return m_setup.botCount >= 0;
    if (name == "minutes" || name == "tickets")
        return current(name) != start(name);
    const int rule = ruleNamed(name);
    return rule < 0 ? m_setup.rules.own.count(name) != 0 : m_setup.rules.chosen[rule];
}

int Rules::current(const std::string& name) const
{
    if (name == "count")
        return m_setup.botCount >= 0 ? m_setup.botCount : start(name);
    if (name == "minutes")
        return m_setup.minutes;
    if (name == "tickets")
        return m_setup.tickets;
    if (!chosen(name))
        return start(name);
    const int rule = ruleNamed(name);
    return rule < 0 ? m_setup.rules.own.find(name)->second : m_setup.rules.value[rule];
}

std::string Rules::told(const std::string& name, int value) const
{
    if (name == "count" || name == "level1" || name == "level2" || name == "downTime" || name == "startDelay")
        if (value < 0)
            return m_text("rule.default");
    if (name == "count")
        return std::to_string(value);
    if (name == "minutes")
        return value ? std::to_string(value) + " min" : m_text("menu.noLimit");
    if (name == "tickets")
    {
        const std::string own[] = { m_card ? Card::ticketsOf(*m_card, 0, value) : std::string(), m_card ? Card::ticketsOf(*m_card, 1, value) : std::string() };
        return own[0].empty() || own[1].empty() ? std::to_string(value) + " %" : own[0] == own[1] ? own[0] : own[0] + " / " + own[1];
    }
    if (name == "share")
    {
        const int bots = m_setup.botCount;
        const int first = bots < 0 ? value : static_cast<int>(std::floor(bots * value / 100.0 + 0.5));
        const std::string unit = bots < 0 ? " %" : "";
        return std::to_string(first) + unit + " / " + std::to_string((bots < 0 ? 100 : bots) - first) + unit;
    }
    if (name == "level1" || name == "level2")
        return m_text("level." + std::to_string(value));
    if (name == "rounds")
        return value ? std::to_string(value) : m_text("rule.noEnd");
    if (name == "idleLeader")
        return value ? value % 60 ? std::to_string(value) + " s" : std::to_string(value / 60) + " min" : m_text("rule.never");
    if (name == "waves" || name == "marks")
        return value ? std::to_string(value) + " s" : m_text("rule." + name + "0");
    if (name == "botGuns" || name == "botDrones" || name == "botScans" || name == "botMen")
        return value < 0 ? m_text("rule.never") : !value ? m_text("rule.whenReady")
             : filled(m_text("rule.every"), "#", value < 120 || value % 60 ? std::to_string(value) + " s" : std::to_string(value / 60) + " min");
    if (weatherLine(name) >= 0 && weatherLine(name) % 2 == 0 && name != "weather")
        return m_text(!value ? "rule.weatherNone" : value == dice::hfe::matchrules::AllAnew ? "rule.weatherAnew" : "rule.weather" + std::to_string(value));
    if (weatherLine(name) >= 0 && weatherLine(name) % 2)
        return value ? filled(m_text(value < 0 ? "rule.untilTickets" : "rule.forMinutes"), "#", std::to_string(std::abs(value))) : m_text("rule.toTheEnd");
    if (name == "commandRange")
        return value ? std::to_string(value) + " m" : m_text("rule.commandRange0");
    if (name == "killerView")
        return !value ? m_text("rule.never") : value == UntilBack ? m_text("rule.untilBack") : std::to_string(value) + " s";
    if (name == "spawnTime" || name == "downTime" || name == "startDelay")
        return std::to_string(value) + " s";
    if (name == "range" || name == "regenSpeed" || name == "vehicleDelay")
        return "\xC3\x97 " + std::to_string(value / 100) + (value % 100 ? "." + std::to_string(value % 100 / 10) + (value % 10 ? std::to_string(value % 10) : "") : "");
    const std::string key = "rule." + name + std::to_string(value), text = m_text(key);
    return text != key || ruleNamed(name) >= 0 ? text : std::to_string(value);          // of the mod's own rules it need not write each
}

// Each line of the weather goes with those before it: nothing is asked about what comes after the end of the round, or beside what the map has in mind.
bool Rules::weatherGoes(const std::string& name) const
{
    const int line = weatherLine(name);
    if (line > 0 && current("weather") < FirstWeather)
        return false;
    for (int i = 1; i < line; ++i)
    {
        const int value = current(offer(i % 2 ? weatherFor(i / 2) : weatherAt(i / 2)).name);
        if (i % 2 ? value == 0 : value < FirstWeather)
            return false;
    }
    return true;
}

int Rules::advised(const std::string& name) const
{
    if (!m_card)
        return -2;
    return name == "count" ? m_advice.count : name == "share" ? m_advice.share : name == "range" ? m_advice.range
         : name == "level1" || name == "level2" ? m_advice.level : -2;
}

void Rules::leave(const std::string& name)
{
    const int rule = ruleNamed(name);
    if (name == "count")
        m_setup.botCount = -1;
    else if (name == "minutes" || name == "tickets")
        (name == "minutes" ? m_setup.minutes : m_setup.tickets) = start(name);
    else if (rule < 0)
        m_setup.rules.own.erase(name);
    else
        m_setup.rules.leave(static_cast<Rule>(rule));
    if (name == "count" || (rule >= 0 && ofBots(static_cast<Rule>(rule))))
        keepBots(m_matches, m_setup, m_setup.map);
    m_changed = true;
}

void Rules::set(const std::string& name, int value)
{
    if (current(name) == value)
        return;
    if (value == start(name))
        return leave(name);
    const int rule = ruleNamed(name);
    if (name == "count")
        m_setup.botCount = value;
    else if (name == "minutes" || name == "tickets")
        (name == "minutes" ? m_setup.minutes : m_setup.tickets) = value;
    else if (rule < 0)
        m_setup.rules.own[name] = value;
    else
        m_setup.rules.choose(static_cast<Rule>(rule), value);
    if (name == "count" || (rule >= 0 && ofBots(static_cast<Rule>(rule))))
        keepBots(m_matches, m_setup, m_setup.map);      // of this map, from now on
    m_changed = true;
}

// Everything of it but the map; the size is the nearest one that the map has.
void Rules::pick(const std::string& name)
{
    m_matches.config = name;                    // none: that of the mod
    m_setup = configured(m_matches, m_setup);
    keepBots(m_matches, m_setup, m_setup.map);
    m_changed = true;
}

// Above the tabs: which configuration these rules are, and whether they are still what was saved.
void Rules::showConfig()
{
    bool known = m_matches.config.empty();
    for (const GameSetup& one : m_matches.saved)
        known = known || one.map == m_matches.config;
    if (!known)
        m_matches.config.clear();
    const Rml::String config = m_matches.config.empty() ? m_text("config.mod") : m_matches.config;
    const bool differs = !(configured(m_matches, m_setup) == m_setup), kept = !m_matches.config.empty();
    if (config != m_config)
        m_config = config, m_model.DirtyVariable("configName");
    if (differs != m_differs)
        m_differs = differs, m_model.DirtyVariable("configDiffers");
    if (kept != m_kept)
        m_kept = kept, m_model.DirtyVariable("configKept");
}

void Rules::row(std::vector<ShownRule>& rows, const std::string& name, const std::string& title)
{
    const std::vector<int> all = values(name);
    if (all.size() < 2)
        return;
    const int rule = ruleNamed(name);
    ShownRule one;
    one.name = name;
    one.title = title.empty() ? m_text("rule." + name) : title;
    if (rule >= 0 && m_card && !isThere(static_cast<Rule>(rule), m_card->defaults))
    {
        one.off = true;
        one.does = filled(filled(m_text("rule.lacks"), "#1", offer(static_cast<Rule>(rule)).line), "#2", offer(static_cast<Rule>(rule)).file);
        m_lacking.push_back(one);
        return;
    }
    const int is = current(name);
    const bool own = chosen(name);
    one.toggle = all.size() == 2 && all[0] == 0 && all[1] == 1;
    one.choice = !one.toggle && contents().lists("match.words", name);
    one.rail = !one.toggle && !one.choice;
    one.on = one.toggle && is != 0;
    if (!one.toggle)
        one.value = told(name, is);
    const auto there = std::find(all.begin(), all.end(), is);
    const int at = static_cast<int>((there != all.end() ? there : std::lower_bound(all.begin(), all.end(), is)) - all.begin());
    one.fill = std::to_string(100.0 * std::min(at, static_cast<int>(all.size()) - 1) / (all.size() - 1)) + "%";
    one.first = is == all.front();
    one.last = is == all.back();
    one.own = own;
    const std::string does = "rule." + name + std::to_string(is) + ".about";       // what this very choice does
    one.does = m_text(does) != does ? m_text(does) : std::string();
    if (one.does.empty() && is && m_text("rule." + name + "#.about") != "rule." + name + "#.about")         // and any of the others
        one.does = filled(m_text("rule." + name + "#.about"), "#", told(name, is));
    // Below its name: what its name does not say, or what it is by itself, unless that is what one reads beside it; and what suits this map.
    const std::string about = "rule." + name + ".about";
    if (m_text(about) != about)
        one.advice = m_text(about);
    if (own)
        one.advice += (one.advice.empty() ? "" : "  \xC2\xB7  ") + m_text("rule.byDefault") + " " + (one.toggle ? m_text(start(name) ? "rule.on" : "rule.off") : told(name, start(name)));
    else if (one.advice.empty() && (one.rail || (rule >= 0 && *offer(static_cast<Rule>(rule)).line)))
        one.advice = m_text(rule >= 0 && *offer(static_cast<Rule>(rule)).line ? "rule.asMod" : "rule.isDefault");
    one.met = true;
    if (advised(name) != -2)
    {
        one.met = is == advised(name);
        const std::string advice = m_text("rule.advised") + " " + told(name, advised(name));
        one.advice += one.advice.empty() ? advice : "  \xC2\xB7  " + advice;
    }
    rows.push_back(one);
}

// Which sides have on this map what it takes: 1 and 2 added up.
static int sidesWith(const MapCard& card, const std::string& post)
{
    if (post == "vehicle")
        return (card.drops.of(1).empty() ? 0 : 1) + (card.drops.of(2).empty() ? 0 : 2);
    const std::string kind = post == "satellite" ? "radar" : post == "guns" ? "artillery" : post;
    if (kind == post && post != "uav")          // something of the mod: the card does not know it
        return 3;
    int sides = 0;
    for (const CardVehicle& one : card.vehicles)
        if (one.sort == Asset && one.kind == kind && (one.team == 1 || one.team == 2))
            sides |= one.team;
    return sides;
}

void Rules::assetRow(std::vector<ShownRule>& rows, const AssetOffer& asset, const std::string (&names)[2])
{
    const std::vector<std::string> without = namesIn(m_setup.without);
    ShownRule one;
    one.name = kAsset + asset.id;
    one.title = m_text(asset.name);
    one.does = asset.about.empty() ? std::string() : m_text(asset.about);
    one.toggle = one.met = true;
    one.on = std::find(without.begin(), without.end(), asset.id) == without.end();
    one.own = !one.on;
    const int sides = asset.post.empty() || !m_card ? 3 : sidesWith(*m_card, asset.post);
    if (sides != 3)                             // what is ticked here would not come, or for one of them alone
    {
        one.off = !sides;
        one.on = one.on && sides;
        one.does = sides ? filled(m_text("rule.assetSide"), "#", names[sides - 1]) : m_text("rule.assetNone");
    }
    rows.push_back(one);
}

void Rules::show(const MapCard* card, const std::string (&names)[2], int downTime, int startDelay, const std::vector<AssetOffer>& assets, bool editing)
{
    m_card = card;
    m_downTime = downTime;
    m_startDelay = startDelay;
    std::vector<ShownTab> tabs;
    for (const std::string& name : contents().list("match.tabs"))
        if ((name != "bots" || m_setup.bots) && (name != "list" || !editing))          // the bots of a match without any, the list within itself
            tabs.push_back({ name, m_text("rule.tab." + name), false });
    if (!tabs.empty() && std::none_of(tabs.begin(), tabs.end(), [this](const ShownTab& one) { return one.name == m_tab; }))
        showTab(tabs[0].name);
    for (ShownTab& one : tabs)
        one.chosen = one.name == m_tab;
    if (differs(m_tabs, tabs))
    {
        m_tabs.swap(tabs);
        m_model.DirtyVariable("ruleTabs");
    }
    for (int t = 0; t < 2; ++t)
        m_side[t] = names[t].empty() ? m_text("rule.side") + " " + std::to_string(t + 1) : names[t];
    m_advice = adviceFor(card ? groundOf(*card) : Ground());

    // Of each tab contents.con has the lines. Some go with others: the skill of the original bots is one for both sides, and they have a commander of
    // their own; alone with bots nobody waits for a leader; a realistic match has no marks and no other view; and nothing is said of a weather that does not come.
    std::vector<ShownRule> rows, before;
    before.swap(m_lacking);
    for (const std::string& name : contents().list("match." + m_tab))
    {
        const bool ofPlay = name == "freeCamera" || name == "killerView" || name == "killerPanel" || name == "damageNumbers";
        if ((ofPlay && m_setup.rules[Realistic]) || (name == "idleLeader" && !m_setup.open) || (name == "regenSpeed" && current("regen") == NoHealing)
            || ((name == "commander" || name == "waves" || name.compare(0, 3, "bot") == 0) && m_card && isThere(Brain, m_card->defaults) && (asOriginal() || !m_setup.bots))
            || (name.compare(0, 3, "bot") == 0 && !current("commander"))
            || (weatherLine(name) > 0 && !weatherGoes(name)))
            continue;
        if (name == "share")
            row(rows, name, m_side[0] + " / " + m_side[1]);
        else if (name == "level" && asOriginal())
            row(rows, "level1", m_text("rule.level"));
        else if (name == "level")
            for (int t = 0; t < 2; ++t)
                row(rows, t ? "level2" : "level1", m_text("rule.level") + " " + m_side[t]);
        else if (name == "assets")
            for (const AssetOffer& asset : assets)
                assetRow(rows, asset, names);
        else
            row(rows, name);
    }
    if (differs(before, m_lacking))
    {
        m_model.DirtyVariable("rulesLacking");
        const std::string count = std::to_string(m_lacking.size());
        m_lackTold = m_lacking.empty() ? std::string() : filled(m_text(m_lacking.size() == 1 ? "rule.lacking1" : "rule.lacking"), "#", count);
        m_model.DirtyVariable("lackTold");
    }
    if (differs(m_rows, rows))
    {
        m_rows.swap(rows);
        m_model.DirtyVariable("rules");
    }

    bool met = m_card != 0;
    for (const char* one : { "count", "share", "level1", "level2", "range" })
        met = met && current(one) == advised(one);
    if (met != m_met)
    {
        m_met = met;
        m_model.DirtyVariable("advisedBots");
    }
    if (ownBots(m_setup) != m_own)
    {
        m_own = !m_own;
        m_model.DirtyVariable("ownBots");
    }

    showConfig();
    std::vector<ShownMatch> saved;
    ShownMatch ofMod;
    ofMod.label = m_text("config.mod");
    ofMod.note = m_text("config.modNote");
    ofMod.chosen = m_matches.config.empty();
    saved.push_back(ofMod);
    for (const GameSetup& one : m_matches.saved)
    {
        ShownMatch shown;
        shown.name = shown.label = one.map;
        shown.asks = m_dropping == one.map;
        shown.note = m_text(one.open || ofSolo(one.mode) ? "mode." + one.mode : "mode.solo") + ", " + std::to_string(one.size)
                   + (one.bots && one.botCount >= 0 ? ", " + std::to_string(one.botCount) + " " + m_text("menu.botsShort") : std::string())
                   + (one.rules[Vehicles] != EveryVehicle ? ", " + m_text("rule.vehicles" + std::to_string(one.rules[Vehicles])) : std::string());
        shown.chosen = m_matches.config == one.map;
        saved.push_back(shown);
    }
    if (differs(m_saved, saved))
    {
        m_saved.swap(saved);
        m_model.DirtyVariable("savedMatches");
    }
}

} // namespace modernmenu

#endif // BF2_MODERN_MENU_UI
