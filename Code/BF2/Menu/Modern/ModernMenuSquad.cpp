// [CHOSEN, not recovered] See ModernMenuSquad.h and docs/squads.md.
#if defined(BF2_MODERN_MENU_UI)              // Menu/Modern/ModernMenu.cmake; nothing in the engine's own objects
#include "ModernMenuSquad.h"
#include "ModernMenuWords.h"

#include "../../Game/Squads/SquadRules.h"

#include <algorithm>
#include <cmath>

namespace modernmenu {
namespace {

using dice::hfe::squads::State;

bool operator==(const ShownMan& a, const ShownMan& b)
{
    return a.player == b.player && a.number == b.number && a.name == b.name && a.tag == b.tag && a.icon == b.icon && a.about == b.about && a.told == b.told
        && a.metres == b.metres && a.health == b.health && a.state == b.state && a.chosen == b.chosen && a.self == b.self && a.talks == b.talks && a.muted == b.muted;
}
bool operator==(const ListedMate& a, const ListedMate& b)
{
    return a.player == b.player && a.state == b.state && a.name == b.name && a.icon == b.icon && a.told == b.told && a.deed == b.deed && a.leader == b.leader
        && a.self == b.self && a.off == b.off;
}
bool operator==(const ShownDeed& a, const ShownDeed& b)
{
    return a.id == b.id && a.name == b.name && a.off == b.off && a.strong == b.strong && a.danger == b.danger;
}
bool operator==(const ShownFactOf& a, const ShownFactOf& b) { return a.name == b.name && a.value == b.value && a.part == b.part && a.state == b.state; }
bool operator==(const ShownDuty& a, const ShownDuty& b) { return a.from == b.from && a.name == b.name && a.told == b.told && a.asks == b.asks; }

template <class T> bool sameAs(const std::vector<T>& a, const std::vector<T>& b)
{
    bool all = a.size() == b.size();
    for (std::size_t i = 0; all && i < a.size(); ++i)
        all = a[i] == b[i];
    return all;
}

bool operator==(const ListedSquad& a, const ListedSquad& b)
{
    return a.id == b.id && a.number == b.number && a.name == b.name && a.full == b.full && a.deed == b.deed && a.own == b.own && a.locked == b.locked
        && a.open == b.open && a.off == b.off && a.leaves == b.leaves && sameAs(a.men, b.men);
}

Rml::String image(const std::string& file) { return file.empty() ? Rml::String("none") : "image( \"" + file + "\" contain center center )"; }
Rml::String percent(double part) { return std::to_string(static_cast<int>(std::lround(100.0 * std::max(0.0, std::min(1.0, part))))) + "%"; }

std::string joined(const std::string& a, const std::string& b) { return a.empty() ? b : b.empty() ? a : a + " \xC2\xB7 " + b; }

// "Name leader (#)" with the seconds that are left.
std::string withNumber(std::string text, int number)
{
    const std::size_t at = text.find('#');
    return at == std::string::npos ? text : text.replace(at, 1, std::to_string(number));
}

const double kPause = 0.2;                      // seconds between two looks at the match
const double kAsked = 30.0;                     // until somebody who has been asked can be asked again

} // anonymous namespace

template <class T> void SquadPage::put(std::vector<T>& where, std::vector<T>& with, const char* name)
{
    if (sameAs(where, with))
        return;
    where.swap(with);
    m_model.DirtyVariable(name);
}

void SquadPage::bind(Rml::DataModelConstructor& model)
{
    if (auto one = model.RegisterStruct<ShownMan>())
    {
        one.RegisterMember("player", &ShownMan::player);
        one.RegisterMember("number", &ShownMan::number);
        one.RegisterMember("name", &ShownMan::name);
        one.RegisterMember("tag", &ShownMan::tag);
        one.RegisterMember("icon", &ShownMan::icon);
        one.RegisterMember("about", &ShownMan::about);
        one.RegisterMember("told", &ShownMan::told);
        one.RegisterMember("metres", &ShownMan::metres);
        one.RegisterMember("health", &ShownMan::health);
        one.RegisterMember("state", &ShownMan::state);
        one.RegisterMember("chosen", &ShownMan::chosen);
        one.RegisterMember("self", &ShownMan::self);
        one.RegisterMember("talks", &ShownMan::talks);
        one.RegisterMember("muted", &ShownMan::muted);
    }
    model.RegisterArray<std::vector<ShownMan>>();
    if (auto one = model.RegisterStruct<ShownDeed>())
    {
        one.RegisterMember("id", &ShownDeed::id);
        one.RegisterMember("name", &ShownDeed::name);
        one.RegisterMember("off", &ShownDeed::off);
        one.RegisterMember("strong", &ShownDeed::strong);
        one.RegisterMember("danger", &ShownDeed::danger);
    }
    model.RegisterArray<std::vector<ShownDeed>>();
    if (auto one = model.RegisterStruct<ShownFactOf>())
    {
        one.RegisterMember("name", &ShownFactOf::name);
        one.RegisterMember("value", &ShownFactOf::value);
        one.RegisterMember("part", &ShownFactOf::part);
        one.RegisterMember("bar", &ShownFactOf::bar);
        one.RegisterMember("state", &ShownFactOf::state);
    }
    model.RegisterArray<std::vector<ShownFactOf>>();
    if (auto one = model.RegisterStruct<ListedMate>())
    {
        one.RegisterMember("player", &ListedMate::player);
        one.RegisterMember("state", &ListedMate::state);
        one.RegisterMember("name", &ListedMate::name);
        one.RegisterMember("icon", &ListedMate::icon);
        one.RegisterMember("told", &ListedMate::told);
        one.RegisterMember("deed", &ListedMate::deed);
        one.RegisterMember("leader", &ListedMate::leader);
        one.RegisterMember("self", &ListedMate::self);
        one.RegisterMember("off", &ListedMate::off);
    }
    model.RegisterArray<std::vector<ListedMate>>();
    if (auto one = model.RegisterStruct<ListedSquad>())
    {
        one.RegisterMember("id", &ListedSquad::id);
        one.RegisterMember("number", &ListedSquad::number);
        one.RegisterMember("name", &ListedSquad::name);
        one.RegisterMember("full", &ListedSquad::full);
        one.RegisterMember("deed", &ListedSquad::deed);
        one.RegisterMember("own", &ListedSquad::own);
        one.RegisterMember("locked", &ListedSquad::locked);
        one.RegisterMember("open", &ListedSquad::open);
        one.RegisterMember("off", &ListedSquad::off);
        one.RegisterMember("leaves", &ListedSquad::leaves);
        one.RegisterMember("men", &ListedSquad::men);
    }
    model.RegisterArray<std::vector<ListedSquad>>();
    if (auto one = model.RegisterStruct<ShownDuty>())
    {
        one.RegisterMember("from", &ShownDuty::from);
        one.RegisterMember("name", &ShownDuty::name);
        one.RegisterMember("told", &ShownDuty::told);
        one.RegisterMember("asks", &ShownDuty::asks);
    }
    model.RegisterArray<std::vector<ShownDuty>>();

    model.Bind("squadNumber", &m_number);
    model.Bind("squadName", &m_name);
    model.Bind("squadFull", &m_full);
    model.Bind("squadLock", &m_lock);
    model.Bind("squadLocked", &m_locked);
    model.Bind("squadSide1", &m_sides[0]);
    model.Bind("squadSide2", &m_sides[1]);
    model.Bind("squadTickets1", &m_tickets[0]);
    model.Bind("squadTickets2", &m_tickets[1]);
    model.Bind("squadless", &m_squadless);
    model.Bind("squadLeads", &m_leads);
    model.Bind("squadLists", &m_lists);
    model.Bind("squadNone", &m_none);
    model.Bind("squadUnfolds", &m_unfolds);
    model.Bind("squadLives", &m_lives);
    model.Bind("squadLive", &m_live);
    model.Bind("squadHasMan", &m_hasMan);
    model.Bind("squadTitle", &m_title);
    model.Bind("squadManName", &m_manName);
    model.Bind("squadManIcon", &m_manIcon);
    model.Bind("squadHint", &m_hint);
    model.Bind("squadMen", &m_men);
    model.Bind("squadDeeds", &m_deeds);
    model.Bind("squadFacts", &m_facts);
    model.Bind("squadAll", &m_squads);
    model.Bind("squadListHint", &m_listHint);
    model.Bind("squadMayCreate", &m_mayCreate);
    model.Bind("squadDuties", &m_duties);

    model.BindEventCallback("squadChoose", [this](Rml::DataModelHandle, Rml::Event&, const Rml::VariantList& told) {
        m_man = told.empty() ? -1 : told[0].Get<int>();
        m_game.sound("buttonPress");
        m_sure = false;
        fill();
    });
    model.BindEventCallback("squadView", [this](Rml::DataModelHandle, Rml::Event&, const Rml::VariantList& told) {
        if (m_none)
            return;
        m_game.sound("buttonPress");
        turn(!told.empty() && told[0].Get<bool>());
    });
    model.BindEventCallback("squadUnfold", [this](Rml::DataModelHandle, Rml::Event&, const Rml::VariantList& told) {
        const int id = told.empty() ? 0 : told[0].Get<int>();
        m_game.sound("buttonPress");
        if (!m_open.erase(id))
            m_open.insert(id);
        fill();
    });
    model.BindEventCallback("squadUnfoldAll", [this](Rml::DataModelHandle, Rml::Event&, const Rml::VariantList&) {
        m_game.sound("buttonPress");
        const bool folds = std::all_of(m_squads.begin(), m_squads.end(), [](const ListedSquad& one) { return one.open; });
        m_open.clear();
        for (const ListedSquad& one : m_squads)
            if (!folds)
                m_open.insert(one.id);
        fill();
    });
    model.BindEventCallback("squadEnter", [this](Rml::DataModelHandle, Rml::Event& event, const Rml::VariantList& told) {
        event.StopPropagation();                // the line itself unfolds
        enter(told.empty() ? -1 : told[0].Get<int>());
    });
    model.BindEventCallback("squadCall", [this](Rml::DataModelHandle, Rml::Event& event, const Rml::VariantList& told) {
        event.StopPropagation();
        call(told.empty() ? -1 : told[0].Get<int>());
    });
    model.BindEventCallback("squadLock", [this](Rml::DataModelHandle, Rml::Event&, const Rml::VariantList&) {
        if (!m_now.leads)
            return;
        m_game.sound("buttonPress");
        m_game.spawnLock(!m_now.locked);
        m_next = 0.0;
    });
    model.BindEventCallback("squadDeed", [this](Rml::DataModelHandle, Rml::Event&, const Rml::VariantList& told) { deed(told.empty() ? std::string() : told[0].Get<Rml::String>()); });
    model.BindEventCallback("squadCreate", [this](Rml::DataModelHandle, Rml::Event&, const Rml::VariantList&) {
        if (!m_spawn.mayJoin || !m_spawn.mayCreate)
            return;
        m_game.sound("buttonPress");
        m_game.spawnSquad(0);
        m_next = 0.0;
    });
    model.BindEventCallback("squadAnswer", [this](Rml::DataModelHandle, Rml::Event&, const Rml::VariantList& told) {
        m_game.sound("buttonPress");
        m_game.squadAnswer(!told.empty() && told[0].Get<bool>());
        m_next = 0.0;
    });
    model.BindEventCallback("pageTab", [this](Rml::DataModelHandle, Rml::Event&, const Rml::VariantList& told) {
        m_game.sound("buttonPress");
        m_game.pageTab(told.empty() ? 0 : told[0].Get<int>());
    });
}

const SquadMan* SquadPage::man() const
{
    for (const SquadMan& one : m_now.men)
        if (one.player == m_man)
            return &one;
    return !m_now.squadless && !m_now.commands && m_now.self.player >= 0 && m_now.self.player == m_man ? &m_now.self : nullptr;
}

void SquadPage::opened()
{
    m_open.clear();
    m_asked.clear();
    m_all = false;
    m_had = -1;
    m_sure = m_watches = false;
    m_next = 0.0;
    m_man = -1;
}

void SquadPage::leaves()
{
    m_game.spawnLook(-1);
    m_card.people(std::vector<CardPerson>());
    m_card.air(std::vector<CardRing>());
    m_card.jammed(false);
}

bool SquadPage::back()
{
    if (m_watches)
    {
        m_watches = false;
        fill();
        return true;
    }
    return false;
}

void SquadPage::turn(bool all)
{
    m_all = all;
    m_sure = m_watches = false;
    fill();
}

// Who is dead looks through a mate who is there, and the leader through the men of his squad: the server holds to that, too.
void SquadPage::look()
{
    const SquadMan* const one = man();
    const bool there = one && one != &m_now.self && one->state != static_cast<int>(State::Away) && one->state != static_cast<int>(State::Down);
    const bool looks = (!m_now.alive || (m_now.leads && m_watches)) && !m_now.squadless && there && m_now.views;
    m_game.spawnLook(looks ? one->player : -1);
    put(m_live, looks, "squadLive");
    m_watches = m_watches && looks;
}

void SquadPage::refresh(const SpawnScreen& spawn, double now)
{
    m_spawn = spawn;
    m_at = now;
    if (now >= m_next || now < m_next - 2.0 * kPause)
    {
        m_next = now + kPause;
        m_now = m_game.squadScreen();
        if (m_had >= 0 && m_now.number && m_now.number != m_had)            // he has just got into one: there it is
            m_all = false;
        m_had = m_now.number;
        if (!man())                             // who needs something first, or nobody
            m_man = m_now.men.empty() ? -1 : m_now.men[0].player, m_sure = false;
        fill();
    }
    look();
}

std::string SquadPage::distance(int metres) const
{
    if (metres < 0)
        return std::string();
    if (metres < 1000)
        return std::to_string(metres) + " m";
    return std::to_string(metres / 1000) + m_text("squad.comma") + std::to_string(metres % 1000 / 100) + " km";
}

std::string SquadPage::told(const SquadMan& man) const
{
    if (man.state == static_cast<int>(State::Fine))
        return man.vehicle.empty() ? std::string() : man.vehicle;
    if (man.state == static_cast<int>(State::Down) && man.left >= 0)
        return withNumber(m_text("squad.downFor"), man.left);
    if (man.state == static_cast<int>(State::Asks) && man.asks)
        return m_text("squad.asks." + std::to_string(man.asks));
    return m_text("squad.state." + std::to_string(man.state));
}

void SquadPage::fill()
{
    const bool none = m_now.squadless || m_now.commands;                    // all that he can look at is the list
    put(m_squadless, m_now.squadless, "squadless");
    put(m_none, none, "squadNone");
    put(m_lists, none || m_all, "squadLists");
    put(m_leads, m_now.leads, "squadLeads");
    put(m_locked, m_now.locked, "squadLocked");
    put(m_lives, m_now.alive && !m_watches, "squadLives");
    put(m_number, Rml::String(m_now.number ? std::to_string(m_now.number) : std::string()), "squadNumber");
    put(m_name, Rml::String(m_now.name), "squadName");
    put(m_full, Rml::String(std::to_string(m_now.men.size() + 1) + " / 6"), "squadFull");
    put(m_lock, Rml::String(m_text(m_now.locked ? "squad.shut" : "squad.anybody")), "squadLock");
    static const char* const kSides[] = { "squadSide1", "squadSide2" };
    static const char* const kTickets[] = { "squadTickets1", "squadTickets2" };
    for (int side = 0; side < 2; ++side)
    {
        put(m_sides[side], Rml::String(m_spawn.team[side].empty() ? std::string() : m_card.teamName(m_spawn.team[side])), kSides[side]);
        put(m_tickets[side], Rml::String(m_spawn.card ? Card::ticketsOf(*m_spawn.card, side, 100) : std::string()), kTickets[side]);
    }
    fillMen();
    fillDeeds();
    const SquadMan* const one = m_lists ? nullptr : man();
    m_record.show(m_model, one && m_sheet && (m_now.leads || one == &m_now.self) ? m_man : -1);
    fillSquads();
    fillDuties();
    fillMap();
}

// The numbers go with the players and not with the places in the list: whoever needs help goes up, and keeps his.
static std::map<int, int> numbersOf(const std::vector<SquadMan>& men)
{
    std::map<int, int> numbers;
    for (const SquadMan& one : men)
        numbers[one.player] = 0;
    int number = 0;
    for (std::pair<const int, int>& one : numbers)
        one.second = ++number;
    return numbers;
}

void SquadPage::fillMen()
{
    std::vector<ShownMan> men;
    const std::map<int, int> numbers = numbersOf(m_now.men);
    const auto add = [&](const SquadMan& one, bool self) {
        ShownMan shown;
        shown.player = one.player;
        shown.number = self ? std::string() : std::to_string(numbers.at(one.player));
        shown.name = one.name;
        shown.tag = self ? m_text(one.leader ? "squad.youLead" : "squad.you") : one.leader ? m_text("squad.leads") : std::string();
        shown.icon = image(one.icon);
        shown.about = joined(one.kind, one.weapon);
        shown.told = told(one);
        shown.metres = self ? std::string() : distance(one.metres);
        shown.health = percent(one.health);
        shown.state = one.state;
        shown.chosen = one.player == m_man;
        shown.self = self;
        shown.talks = one.talks;
        shown.muted = one.muted;
        men.push_back(shown);
    };
    if (!m_none && m_now.self.player >= 0)
        add(m_now.self, true);
    if (!m_none)
        for (const SquadMan& one : m_now.men)
            add(one, false);
    put(m_men, men, "squadMen");
}

void SquadPage::fillDeeds()
{
    std::vector<ShownDeed> deeds;
    std::vector<ShownFactOf> facts;
    const SquadMan* const one = m_lists ? nullptr : man();
    const bool self = one == &m_now.self;
    put(m_hasMan, one != nullptr, "squadHasMan");
    if (one)
    {
        if (m_now.leads && !self && m_now.speaks && (!one->bot || m_now.botsLead))
            deeds.push_back({ "name", m_now.untilNamed > 0 ? withNumber(m_text("squad.nameIn"), m_now.untilNamed) : m_text("squad.name"), m_now.untilNamed > 0, false, false });
        if (m_now.leads && !self)
            deeds.push_back({ "remove", m_text(m_sure ? "squad.sure" : "squad.remove"), false, false, true });
        if (one->leader && !self && m_now.idle)
            deeds.push_back({ "take", m_now.untilNamed > 0 ? withNumber(m_text("squad.takeIn"), m_now.untilNamed) : m_text("squad.take"), m_now.untilNamed > 0, true, false });
        if (one->leader && !self && !m_now.alive)
        {
            bool open = false;
            for (const SpawnPlace& place : m_spawn.places)
                open = open || (place.leader && place.open);
            if (open || m_now.untilSpawn > 0)
                deeds.push_back({ "spawn", m_now.untilSpawn > 0 ? withNumber(m_text("squad.spawnIn"), m_now.untilSpawn) : m_text("squad.spawn"), m_now.untilSpawn > 0, true, false });
        }
        if ((m_now.leads || self) && m_game.recordServed())
            deeds.push_back({ "sheet", m_text("record.sheet"), false, m_sheet, false });
        if (m_now.leads && !self && m_now.alive && m_now.views)
            deeds.push_back({ "watch", m_text("command.eyes"), one->state == static_cast<int>(State::Away) || one->state == static_cast<int>(State::Down), m_watches, false });
        if (!one->bot && !self && m_now.voices)
            deeds.push_back({ "mute", m_text(one->muted ? "squad.unmute" : "squad.mute"), false, false, false });

        const bool there = one->state != static_cast<int>(State::Away);
        facts.push_back({ m_text("squad.health"), !there || one->state == static_cast<int>(State::Down) ? Rml::String(told(*one)) : percent(one->health),
                          there ? percent(one->health) : Rml::String("0%"), one->state, true });
        facts.push_back({ m_text("squad.kind"), one->kind.empty() ? "-" : one->kind, "0%", 3, false });
        if (there)
        {
            if (!one->vehicle.empty() || !one->weapon.empty())
                facts.push_back({ m_text(one->vehicle.empty() ? "squad.weapon" : "squad.vehicle"), one->vehicle.empty() ? one->weapon : one->vehicle, "0%", 3, false });
            if (one->metres >= 0)
                facts.push_back({ m_text("squad.far"), distance(one->metres), "0%", 3, false });
        }
    }
    put(m_manName, one ? Rml::String(one->name) : Rml::String(), "squadManName");
    put(m_manIcon, one ? image(one->icon) : Rml::String("none"), "squadManIcon");
    put(m_deeds, deeds, "squadDeeds");
    put(m_facts, facts, "squadFacts");
    put(m_hint, Rml::String(m_lists ? std::string() : m_now.men.empty() ? m_text("squad.alone") : one && !self && m_now.alive && !m_now.leads ? m_text("squad.eyesLater") : std::string()),
        "squadHint");
}

// Every squad of his side, his own with them, and whoever has none.
void SquadPage::fillSquads()
{
    std::vector<ListedSquad> squads;
    const auto add = [&](const SquadOther& other, bool own) {
        ListedSquad shown;
        shown.id = other.id;
        shown.number = other.id ? std::to_string(other.id) : std::string();
        shown.name = other.id ? other.name : m_text("squad.none");
        shown.full = other.id ? std::to_string(other.men.size()) + " / 6" : std::to_string(other.men.size());
        shown.own = own;
        shown.locked = other.asks;
        shown.open = m_open.count(other.id) != 0;
        shown.leaves = own;
        if (own)
            shown.deed = m_text("squad.leave");
        else if (other.id && other.open && !m_now.commands)
            shown.deed = m_text(other.asks ? "squad.askRow" : "squad.join"), shown.off = !m_spawn.mayJoin;
        if (shown.open)
            for (const SquadMan& one : other.men)
            {
                ListedMate mate;
                mate.player = one.player;
                mate.state = one.state;
                mate.name = one.name;
                mate.icon = image(one.icon);
                mate.self = one.player == m_now.self.player;
                mate.told = mate.self ? m_text("squad.you") : one.state == static_cast<int>(State::Down) ? m_text("squad.state.0") : joined(one.kind, one.bot ? m_text("squad.bot") : std::string());
                mate.leader = one.leader;
                mate.off = m_asked.count(one.player) && m_at - m_asked[one.player] < kAsked;
                mate.deed = one.calls ? m_text(mate.off ? "squad.asked" : "squad.ask") : std::string();
                shown.men.push_back(mate);
            }
        squads.push_back(shown);
    };
    SquadOther own;
    own.id = m_now.number;
    own.name = m_now.name;
    own.asks = m_now.locked;
    own.men = m_now.men;
    if (m_now.self.player >= 0)
        own.men.insert(own.men.begin(), m_now.self);
    std::stable_sort(own.men.begin(), own.men.end(), [](const SquadMan& a, const SquadMan& b) { return a.leader && !b.leader; });
    bool there = !own.id;                       // it stands at its number
    for (const SquadOther& other : m_now.others)
    {
        if (!there && (!other.id || other.id > own.id))
            add(own, there = true);
        add(other, false);
    }
    if (!there)
        add(own, true);

    bool unfolded = !squads.empty(), any = false;
    for (const ListedSquad& one : squads)
        unfolded = unfolded && one.open, any = any || one.id;
    put(m_unfolds, Rml::String(m_text(unfolded ? "squad.fold" : "squad.unfold")), "squadUnfolds");
    put(m_mayCreate, m_now.squadless && m_spawn.mayJoin && m_spawn.mayCreate, "squadMayCreate");
    put(m_title, Rml::String(m_text(any ? "squad.list" : "squad.noSquads")), "squadTitle");
    put(m_listHint, Rml::String(m_now.commands ? m_text("squad.commandsHint") : !m_spawn.mayJoin && !m_now.leads ? m_text("squad.onceAlive") : m_now.leads ? m_text("squad.askHint")
                                : m_now.squadless ? m_text("squad.noneHint") : std::string()), "squadListHint");
    put(m_squads, squads, "squadAll");
}

void SquadPage::fillDuties()
{
    std::vector<ShownDuty> duties;
    const auto duty = [this, &duties](const SquadDuty& order, const char* from) {
        if (!order.kind)
            return;
        ShownDuty shown;
        shown.from = m_text(from);
        shown.name = joined(m_text("squad.order." + std::to_string(order.kind)), order.place);
        shown.told = joined(distance(order.metres), order.asks || std::string(from) != "squad.fromCommander" ? std::string() : m_text("squad.accepted"));
        shown.asks = order.asks;
        duties.push_back(shown);
    };
    if (m_now.leads)
        duty(m_now.fromCommander, "squad.fromCommander");
    duty(m_now.fromLeader, "squad.fromLeader");
    put(m_duties, duties, "squadDuties");
}

void SquadPage::fillMap()
{
    std::vector<CardPerson> people;
    if (m_lists)                                // all of his side; the squads that are unfolded stand out
    {
        people = m_spawn.people;
        for (CardPerson& one : people)
            one.lit = one.squad && m_open.count(one.squad) != 0;
    }
    else
    {
        const std::map<int, int> numbers = numbersOf(m_now.men);
        for (const SquadMan& one : m_now.men)
        {
            if (one.state == static_cast<int>(State::Away))
                continue;
            people.push_back({ one.x, one.z, std::to_string(numbers.at(one.player)), one.player == m_man ? CardPerson::Chosen : one.state <= 1 ? CardPerson::Hurt : CardPerson::Mate });
            people.back().key = "p" + std::to_string(one.player);
            people.back().player = one.player;
            people.back().turns = one.state > 0;        // who lies there looks nowhere
        }
    }
    if (m_now.alive)
    {
        people.push_back({ m_now.x, m_now.z, std::string(), CardPerson::Himself });
        people.back().player = CardStand::kSelf;
        people.back().turns = true;
    }
    for (const SquadDuty* const order : { &m_now.fromLeader, &m_now.fromCommander })
        if (order->kind && (order == &m_now.fromLeader || m_now.leads))
            people.push_back({ order->x, order->z, m_text("squad.order." + std::to_string(order->kind)), CardPerson::Order });
    m_card.side(m_now.side);
    if (m_spawn.jammed)
        people.clear();
    m_card.people(people);
    m_card.air(m_spawn.air);
    m_card.jammed(m_spawn.jammed);
}

void SquadPage::deed(const std::string& id)
{
    const SquadMan* const one = man();
    if (!one)
        return;
    for (const ShownDeed& shown : m_deeds)
        if (shown.id == id && shown.off)
            return;
    m_game.sound("buttonPress");
    const bool sure = m_sure;
    m_sure = id == "remove" && !sure;
    if (id == "name")
        m_game.squadLead(one->player);
    else if (id == "take")
        m_game.squadTake();
    else if (id == "remove" && sure)
        m_game.squadRemove(one->player);
    else if (id == "sheet")
        m_sheet = !m_sheet;
    else if (id == "watch")
        m_watches = !m_watches;
    else if (id == "mute")
        m_game.squadMute(one->player, !one->muted);
    else if (id == "spawn")
        for (const SpawnPlace& place : m_spawn.places)
            if (place.leader && place.open)
            {
                m_game.spawnAt(place.group);
                if (!m_spawn.asked)
                    m_game.spawnNow(true);
                break;
            }
    m_next = 0.0;
    fill();
}

void SquadPage::enter(int squad)                // -1: his own, to leave it
{
    squad = squad < 0 ? m_now.number : squad;
    for (const ListedSquad& one : m_squads)
        if (one.id == squad && !one.off && !one.deed.empty())
        {
            m_game.sound("buttonPress");
            m_game.spawnSquad(one.own ? -1 : squad);
            m_next = 0.0;
            return;
        }
}

void SquadPage::call(int player)
{
    for (const ListedSquad& squad : m_squads)
        for (const ListedMate& one : squad.men)
            if (one.player == player && !one.off && !one.deed.empty())
            {
                m_game.sound("buttonPress");
                m_game.squadInvite(player);
                m_asked[player] = m_at;
                m_next = 0.0;
                return;
            }
}

} // namespace modernmenu
#endif
