// [CHOSEN, not recovered] See ModernMenuRules.h and docs/match-rules.md.
#if defined(BF2_MODERN_MENU_UI)              // Menu/Modern/ModernMenu.cmake; nothing in the engine's own objects
#include "ModernMenuRules.h"
#include "ModernMenuWords.h"

#include "ModernMenuCard.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>

namespace modernmenu {

using namespace dice::hfe::matchrules;

namespace {

const int kMostBots = 63;                   // and the player

int ruleNamed(const std::string& name)
{
    for (int i = 0; i < RuleCount; ++i)
        if (name == offer(static_cast<Rule>(i)).name)
            return i;
    return -1;
}

std::string word(const Rml::VariantList& with, size_t place)
{
    return place < with.size() ? with[place].Get<Rml::String>() : std::string();
}

bool same(const ShownRule& a, const ShownRule& b)
{
    return a.name == b.name && a.title == b.title && a.value == b.value && a.advice == b.advice && a.fill == b.fill && a.rail == b.rail
        && a.choice == b.choice && a.toggle == b.toggle && a.on == b.on && a.first == b.first && a.last == b.last && a.met == b.met;
}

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
    model.Bind("ruleTab", &m_tab);
    model.Bind("rules", &m_rows);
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
    on("ruleStep", [this](const Rml::VariantList& with) {
        const std::string name = word(with, 0);
        const int* const now = place(name);
        const std::vector<int> all = values(name);
        if (!now || all.empty())
            return;
        const int by = std::atoi(word(with, 1).c_str()), from = current(name);
        const auto at = std::lower_bound(all.begin(), all.end(), from);
        const int next = static_cast<int>(at - all.begin()) + (by > 0 && (at == all.end() || *at != from) ? 0 : by);
        set(name, all[std::max(0, std::min(static_cast<int>(all.size()) - 1, next))]);
    });
    on("ruleBack", [this](const Rml::VariantList& with) { set(word(with, 0), standard(word(with, 0))); });
    on("ruleSwitch", [this](const Rml::VariantList& with) {
        const std::string name = word(with, 0);
        if (const int* const now = place(name))
            set(name, *now ? 0 : 1);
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

int* Rules::place(const std::string& name)
{
    if (name == "count")
        return &m_setup.botCount;
    if (name == "minutes")
        return &m_setup.minutes;
    if (name == "tickets")
        return &m_setup.tickets;
    const int rule = ruleNamed(name);
    return rule < 0 ? 0 : &m_setup.rules.value[rule];
}

// From the lowest.
std::vector<int> Rules::values(const std::string& name) const
{
    std::vector<int> all;
    if (name == "count")
    {
        all.push_back(-1);
        for (int i = 1; i <= kMostBots; ++i)
            all.push_back(i);
    }
    else if (name == "minutes")
        all = { 0, 10, 15, 20, 25, 30, 40, 45, 60, 90, 120 };
    else if (name == "tickets")
        for (int i = 10; i <= 400; i += i < 200 ? 5 : 10)
            all.push_back(i);
    else if (ruleNamed(name) >= 0)
    {
        all = offer(static_cast<Rule>(ruleNamed(name))).values;
        if (name == "rounds" && m_matches.edited >= 0)          // the next map of the list would never come
            all.erase(std::remove(all.begin(), all.end(), 0), all.end());
    }
    // The place of what the map or the server has by itself is that of its number. Without one it is the first place.
    if (!all.empty() && all[0] < 0 && !unchosen(name).empty() && (name == "count" || name == "downTime" || name == "startDelay"))
        all.erase(all.begin());
    return all;
}

int Rules::current(const std::string& name) const
{
    const int* const now = const_cast<Rules*>(this)->place(name);
    if (!now)
        return 0;
    const std::string known = *now < 0 && (name == "count" || name == "downTime" || name == "startDelay") ? unchosen(name) : std::string();
    return known.empty() ? *now : std::atoi(known.c_str());
}

int Rules::standard(const std::string& name) const
{
    const int rule = ruleNamed(name);
    return rule >= 0 ? offer(static_cast<Rule>(rule)).standard : name == "count" ? -1 : name == "tickets" ? 100 : 0;
}

std::string Rules::unchosen(const std::string& name) const
{
    if (name == "downTime" || name == "startDelay")
    {
        const int seconds = name == "downTime" ? m_downTime : m_setup.bots ? 0 : m_startDelay;      // ServerGameLogic waits for people alone
        return seconds < 0 ? std::string() : std::to_string(seconds) + " s";
    }
    if (!m_card)
        return std::string();
    const Defaults& map = m_card->defaults;
    if (name == "regen")                        // its soldiers and vehicles have it, each its own
        return m_text("rule.ofMod");
    if (name == "count")
        return map.bots < 0 ? std::string() : std::to_string(map.bots);
    if (name == "brain")
        return m_text("rule.brain" + std::to_string(map.brain));
    if (name == "level1" || name == "level2")
    {
        const int level = map.level[name == "level2"];
        return level < 0 ? std::string() : m_text("level." + std::to_string(level));
    }
    return std::string();
}

std::string Rules::told(const std::string& name, int value) const
{
    // Where the first place means "as the mod or the server has it": what that is, by itself beside a rail, else with these words.
    const bool none = value == standard(name) && (value < 0 || name == "brain" || name == "regen");
    if (none)
    {
        const std::string known = unchosen(name);
        const bool number = name == "count" || name == "downTime" || name == "startDelay";
        return known.empty() ? m_text("rule.default") : number ? known : m_text("rule.default") + " (" + known + ")";
    }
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
        return value ? std::to_string(value / 60) + " min" : m_text("rule.never");
    if (name == "waves")
        return value ? std::to_string(value) + " s" : m_text("rule.waves0");
    if (name == "commandRange")
        return value ? std::to_string(value) + " m" : m_text("rule.commandRange0");
    if (name == "killerView")
        return !value ? m_text("rule.never") : value == UntilBack ? m_text("rule.untilBack") : std::to_string(value) + " s";
    if (name == "spawnTime" || name == "downTime" || name == "startDelay")
        return std::to_string(value) + " s";
    if (name == "range" || name == "regenSpeed" || name == "vehicleDelay")
        return "\xC3\x97 " + std::to_string(value / 100) + (value % 100 ? "." + std::to_string(value % 100 / 10) + (value % 10 ? std::to_string(value % 10) : "") : "");
    return m_text("rule." + name + std::to_string(value));
}

int Rules::advised(const std::string& name) const
{
    if (!m_card)
        return -2;
    return name == "count" ? m_advice.count : name == "share" ? m_advice.share : name == "range" ? m_advice.range
         : name == "level1" || name == "level2" ? m_advice.level : -2;
}

void Rules::set(const std::string& name, int value)
{
    int* const now = place(name);
    if (!now || *now == value)
        return;
    *now = value;
    const int rule = ruleNamed(name);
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
    const int* const now = place(name);
    if (!now || all.size() < 2)
        return;
    ShownRule one;
    one.name = name;
    one.title = title.empty() ? m_text("rule." + name) : title;
    one.toggle = all.size() == 2 && all[0] == 0 && all[1] == 1;
    one.choice = name == "level1" || name == "level2" || name == "brain" || name == "regen" || name == "vehicles" || name == "rounds"
              || name == "weather" || name == "kits" || name == "unlocks" || name == "commander" || name == "mateCameras";
    one.rail = !one.toggle && !one.choice;
    one.on = one.toggle && *now != 0;
    if (!one.toggle)
        one.value = told(name, *now);
    const int is = current(name), at = static_cast<int>(std::lower_bound(all.begin(), all.end(), is) - all.begin());
    one.fill = std::to_string(100.0 * std::min(at, static_cast<int>(all.size()) - 1) / (all.size() - 1)) + "%";
    one.first = is <= all.front();
    one.last = is >= all.back();
    // Below its name: what it is by itself, unless that is what one reads beside it, and what suits this map.
    const bool plain = *now == standard(name);
    one.own = !plain && !one.toggle;
    const std::string does = "rule." + name + std::to_string(all.size() == 2 ? (*now != all[0] ? 1 : 0) : *now) + ".about";       // what this very choice does
    one.does = m_text(does) != does ? m_text(does) : std::string();
    if (one.does.empty() && *now && m_text("rule." + name + "#.about") != "rule." + name + "#.about")         // and any of the others
        one.does = filled(m_text("rule." + name + "#.about"), "#", told(name, *now));
    const std::string about = "rule." + name + ".about";        // what its name does not say
    if (m_text(about) != about)
        one.advice = m_text(about);
    else if (plain)
        one.advice = one.rail && *now < 0 ? m_text("rule.isDefault") : std::string();
    else if (!one.toggle)
    {
        const std::string known = standard(name) < 0 || name == "brain" || name == "regen" ? unchosen(name) : told(name, standard(name));
        one.advice = known.empty() ? std::string() : m_text("rule.byDefault") + " " + known;
    }
    one.met = true;
    if (advised(name) != -2)
    {
        one.met = *now == advised(name) || (plain && unchosen(name) == told(name, advised(name)));
        const std::string advice = m_text("rule.advised") + " " + told(name, advised(name));
        one.advice += one.advice.empty() ? advice : "  \xC2\xB7  " + advice;
    }
    rows.push_back(one);
}

void Rules::show(const MapCard* card, const std::string (&names)[2], int downTime, int startDelay)
{
    m_card = card;
    m_downTime = downTime;
    m_startDelay = startDelay;
    if (m_tab == "bots" && !m_setup.bots)
        showTab("match");                       // that tab is there with bots alone
    for (int t = 0; t < 2; ++t)
        m_side[t] = names[t].empty() ? m_text("rule.side") + " " + std::to_string(t + 1) : names[t];
    m_advice = adviceFor(card ? groundOf(*card) : Ground());

    std::vector<ShownRule> rows;
    if (m_tab == "match")
    {
        for (const char* one : { "rounds", "tickets", "minutes", "spawnTime", "downTime", "waitFrom", "vehicles", "weather", "unlocks" })
            row(rows, one);
    }
    else if (m_tab == "bots" && m_setup.bots)
    {
        row(rows, "count");
        row(rows, "share", m_side[0] + " / " + m_side[1]);
        if (m_setup.rules[Brain] == OriginalBots)       // they have one skill for both sides
            row(rows, "level1", m_text("rule.level"));
        else
            for (int t = 0; t < 2; ++t)
                row(rows, t ? "level2" : "level1", m_text("rule.level") + " " + m_side[t]);
        row(rows, "range");
        row(rows, "brain");
        row(rows, "waves");
    }
    else if (m_tab == "rules")
    {
        for (const char* one : { "kits", "startDelay", "vehicleDelay", "regen", "regenSpeed", "hurtSoldiers", "hurtVehicles", "blastSoldiers",
                                 "blastVehicles", "mines", "damageNumbers", "killerView", "freeCamera", "realistic", "idleLeader" })
            if ((std::string(one) != "idleLeader" || m_setup.open)      // alone with bots nobody waits for a leader
                && ((std::string(one) != "freeCamera" && std::string(one) != "killerView" && std::string(one) != "damageNumbers") || !m_setup.rules[Realistic])      // which has none
                && (std::string(one) != "regenSpeed" || m_setup.rules[Regen] != NoHealing))
                row(rows, one);
    }
    else if (m_tab == "command")
    {
        if (m_setup.bots && m_setup.rules[Brain] != OriginalBots)       // those have a commander of their own
            row(rows, "commander");
        for (const char* one : { "commandRange", "lostFlag", "mateCameras", "jammer", "paradrop", "plans" })
            row(rows, one);
    }
    if (differs(m_rows, rows))
    {
        m_rows.swap(rows);
        m_model.DirtyVariable("rules");
    }

    bool met = m_card != 0;
    for (const char* one : { "count", "share", "level1", "level2", "range" })
        met = met && (*place(one) == advised(one) || (*place(one) == standard(one) && unchosen(one) == told(one, advised(one))));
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
