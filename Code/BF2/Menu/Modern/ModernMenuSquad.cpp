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
    return a.name == b.name && a.icon == b.icon && a.about == b.about && a.told == b.told && a.metres == b.metres && a.health == b.health && a.state == b.state
        && a.chosen == b.chosen && a.leader == b.leader && a.talks == b.talks && a.muted == b.muted;
}
bool operator==(const ShownDeed& a, const ShownDeed& b)
{
    return a.id == b.id && a.name == b.name && a.off == b.off && a.strong == b.strong && a.danger == b.danger;
}
bool operator==(const ShownFactOf& a, const ShownFactOf& b) { return a.name == b.name && a.value == b.value && a.part == b.part && a.state == b.state; }
bool operator==(const ShownFold& a, const ShownFold& b) { return a.id == b.id && a.name == b.name && a.told == b.told; }
bool operator==(const ShownRow& a, const ShownRow& b)
{
    return a.name == b.name && a.told == b.told && a.deed == b.deed && a.off == b.off && a.chosen == b.chosen;
}
bool operator==(const ShownDuty& a, const ShownDuty& b) { return a.from == b.from && a.name == b.name && a.told == b.told && a.asks == b.asks; }

template <class T> bool sameAs(const std::vector<T>& a, const std::vector<T>& b)
{
    bool all = a.size() == b.size();
    for (std::size_t i = 0; all && i < a.size(); ++i)
        all = a[i] == b[i];
    return all;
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
        one.RegisterMember("name", &ShownMan::name);
        one.RegisterMember("icon", &ShownMan::icon);
        one.RegisterMember("about", &ShownMan::about);
        one.RegisterMember("told", &ShownMan::told);
        one.RegisterMember("metres", &ShownMan::metres);
        one.RegisterMember("health", &ShownMan::health);
        one.RegisterMember("state", &ShownMan::state);
        one.RegisterMember("chosen", &ShownMan::chosen);
        one.RegisterMember("leader", &ShownMan::leader);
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
    if (auto one = model.RegisterStruct<ShownFold>())
    {
        one.RegisterMember("id", &ShownFold::id);
        one.RegisterMember("name", &ShownFold::name);
        one.RegisterMember("told", &ShownFold::told);
    }
    model.RegisterArray<std::vector<ShownFold>>();
    if (auto one = model.RegisterStruct<ShownRow>())
    {
        one.RegisterMember("name", &ShownRow::name);
        one.RegisterMember("told", &ShownRow::told);
        one.RegisterMember("deed", &ShownRow::deed);
        one.RegisterMember("off", &ShownRow::off);
        one.RegisterMember("chosen", &ShownRow::chosen);
    }
    model.RegisterArray<std::vector<ShownRow>>();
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
    model.Bind("squadChief", &m_chief);
    model.Bind("squadSide1", &m_sides[0]);
    model.Bind("squadSide2", &m_sides[1]);
    model.Bind("squadTickets1", &m_tickets[0]);
    model.Bind("squadTickets2", &m_tickets[1]);
    model.Bind("squadless", &m_squadless);
    model.Bind("squadLeads", &m_leads);
    model.Bind("squadUnfolded", &m_unfolded);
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
    model.Bind("squadFolds", &m_folds);
    model.Bind("squadRows", &m_rows);
    model.Bind("squadInside", &m_inside);
    model.Bind("squadInsideName", &m_insideName);
    model.Bind("squadJoinText", &m_join);
    model.Bind("squadMayJoin", &m_mayJoin);
    model.Bind("squadMayCreate", &m_mayCreate);
    model.Bind("squadDuties", &m_duties);

    model.BindEventCallback("squadChoose", [this](Rml::DataModelHandle, Rml::Event&, const Rml::VariantList& told) {
        const int place = told.empty() ? -1 : told[0].Get<int>();
        if (place < 0 || place >= static_cast<int>(m_now.men.size()))
            return;
        m_game.sound("buttonPress");
        m_man = m_now.men[place].player;
        m_sure = false;
        fill();
    });
    model.BindEventCallback("squadOpen", [this](Rml::DataModelHandle, Rml::Event&, const Rml::VariantList& told) {
        const std::string id = told.empty() ? std::string() : told[0].Get<Rml::String>();
        m_game.sound("buttonPress");
        if (id == "leave" || id == "lock")
        {
            id == "leave" ? m_game.spawnSquad(-1) : m_game.spawnLock(!m_now.locked);
            m_next = 0.0;
            return;
        }
        m_open = id;
        m_asked.clear();
        fill();
    });
    model.BindEventCallback("squadDeed", [this](Rml::DataModelHandle, Rml::Event&, const Rml::VariantList& told) { deed(told.empty() ? std::string() : told[0].Get<Rml::String>()); });
    model.BindEventCallback("squadRow", [this](Rml::DataModelHandle, Rml::Event&, const Rml::VariantList& told) { row(told.empty() ? -1 : told[0].Get<int>()); });
    model.BindEventCallback("squadJoin", [this](Rml::DataModelHandle, Rml::Event&, const Rml::VariantList&) { join(); });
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
    return nullptr;
}

void SquadPage::opened()
{
    m_open.clear();
    m_asked.clear();
    m_sure = m_watches = false;
    m_next = 0.0;
    m_man = -1;
}

void SquadPage::leaves()
{
    m_game.spawnLook(-1);
    m_card.people(std::vector<CardPerson>());
}

bool SquadPage::back()
{
    if (m_watches)
    {
        m_watches = false;
        fill();
        return true;
    }
    if (m_open.empty())
        return false;
    m_open.clear();
    fill();
    return true;
}

// Who is dead looks through a mate who is there, and the leader through the men of his squad: the server holds to that, too.
void SquadPage::look()
{
    const SquadMan* const one = man();
    const bool there = one && one->state != static_cast<int>(State::Away) && one->state != static_cast<int>(State::Down);
    const bool looks = (!m_now.alive || (m_now.leads && m_watches)) && !m_now.squadless && there && m_now.views;
    m_game.spawnLook(looks ? one->player : -1);
    put(m_live, looks, "squadLive");
    m_watches = m_watches && looks;
}

void SquadPage::refresh(const SpawnScreen& spawn, double now)
{
    m_spawn = spawn;
    if (now >= m_next || now < m_next - 2.0 * kPause)
    {
        m_next = now + kPause;
        m_now = m_game.squadScreen();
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
    put(m_squadless, m_now.squadless, "squadless");
    put(m_leads, m_now.leads, "squadLeads");
    put(m_lives, m_now.alive && !m_watches, "squadLives");
    put(m_number, Rml::String(m_now.number ? std::to_string(m_now.number) : std::string()), "squadNumber");
    put(m_name, Rml::String(m_now.squadless ? m_text("squad.none") : m_now.commands ? m_text("squad.commands") : m_now.name), "squadName");
    put(m_chief, Rml::String(m_now.squadless || m_now.commands ? std::string() : m_now.leads ? m_text("squad.youLead") : m_now.leader.empty() ? std::string() : m_text("squad.ledBy") + " " + m_now.leader),
        "squadChief");
    static const char* const kSides[] = { "squadSide1", "squadSide2" };
    static const char* const kTickets[] = { "squadTickets1", "squadTickets2" };
    for (int side = 0; side < 2; ++side)
    {
        put(m_sides[side], Rml::String(m_spawn.team[side].empty() ? std::string() : m_card.teamName(m_spawn.team[side])), kSides[side]);
        put(m_tickets[side], Rml::String(m_spawn.card ? Card::ticketsOf(*m_spawn.card, side, 100) : std::string()), kTickets[side]);
    }
    fillMen();
    fillDeeds();
    m_record.show(m_model, m_now.squadless || !m_hasMan || !m_now.leads || !m_sheet ? -1 : m_man);
    fillRows();
    fillDuties();
    fillMap();
}

void SquadPage::fillMen()
{
    std::vector<ShownMan> men;
    for (const SquadMan& one : m_now.men)
    {
        ShownMan shown;
        shown.name = one.name;
        shown.icon = image(one.icon);
        shown.about = joined(one.kind, one.weapon);
        shown.told = told(one);
        shown.metres = distance(one.metres);
        shown.health = percent(one.health);
        shown.state = one.state;
        shown.chosen = one.player == m_man;
        shown.leader = one.leader;
        shown.talks = one.talks;
        shown.muted = one.muted;
        men.push_back(shown);
    }
    put(m_men, men, "squadMen");

    std::vector<ShownFold> folds;
    if (!m_now.squadless && !m_now.commands)
    {
        if (m_now.leads)
        {
            folds.push_back({ "invite", m_text("squad.invite"), m_now.free.empty() ? std::string("0") : std::to_string(m_now.free.size()) });
            folds.push_back({ "lock", m_text(m_now.locked ? "spawn.unlock" : "spawn.lock"), "" });
        }
        folds.push_back({ "others", m_text("squad.others"), std::to_string(m_now.others.size()) });
        folds.push_back({ "leave", m_text("spawn.leaveSquad"), "" });
    }
    put(m_folds, folds, "squadFolds");
}

void SquadPage::fillDeeds()
{
    std::vector<ShownDeed> deeds;
    std::vector<ShownFactOf> facts;
    const SquadMan* const one = m_now.squadless ? nullptr : man();
    put(m_hasMan, one != nullptr, "squadHasMan");
    if (one)
    {
        if (m_now.leads && !one->bot && m_now.speaks)
            deeds.push_back({ "name", m_now.untilNamed > 0 ? withNumber(m_text("squad.nameIn"), m_now.untilNamed) : m_text("squad.name"), m_now.untilNamed > 0, false, false });
        if (m_now.leads)
            deeds.push_back({ "remove", m_text(m_sure ? "squad.sure" : "squad.remove"), false, false, true });
        if (one->leader && m_now.idle)
            deeds.push_back({ "take", m_now.untilNamed > 0 ? withNumber(m_text("squad.takeIn"), m_now.untilNamed) : m_text("squad.take"), m_now.untilNamed > 0, true, false });
        if (one->leader && !m_now.alive)
        {
            bool open = false;
            for (const SpawnPlace& place : m_spawn.places)
                open = open || (place.leader && place.open);
            if (open || m_now.untilSpawn > 0)
                deeds.push_back({ "spawn", m_now.untilSpawn > 0 ? withNumber(m_text("squad.spawnIn"), m_now.untilSpawn) : m_text("squad.spawn"), m_now.untilSpawn > 0, true, false });
        }
        if (m_now.leads && m_game.recordServed())
            deeds.push_back({ "sheet", m_text("record.sheet"), false, m_sheet, false });
        if (m_now.leads && m_now.alive && m_now.views)
            deeds.push_back({ "watch", m_text("command.eyes"), one->state == static_cast<int>(State::Away) || one->state == static_cast<int>(State::Down), m_watches, false });
        if (!one->bot && m_now.voices)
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
    put(m_hint, Rml::String(!one ? m_now.squadless || m_now.commands ? std::string() : m_text("squad.alone") : m_now.alive ? m_text("squad.eyesLater") : std::string()), "squadHint");
}

void SquadPage::fillRows()
{
    std::vector<ShownRow> rows, inside;
    std::string title, insideName, joinText;
    bool mayJoin = false;
    if (m_now.squadless)
    {
        bool known = false;
        for (const SquadOther& other : m_now.others)
            known = known || other.id == m_other;
        if (!known)
            m_other = m_now.others.empty() ? 0 : m_now.others[0].id;
        for (const SquadOther& other : m_now.others)
        {
            const std::string full = std::to_string(other.men.size()) + " / 6";
            rows.push_back({ std::to_string(other.id) + "  " + other.name, joined(other.asks ? m_text("spawn.onRequest") : std::string(), full), "", !other.open, other.id == m_other });
            if (other.id != m_other)
                continue;
            insideName = std::to_string(other.id) + "  " + other.name;
            for (const SquadMan& one : other.men)
                inside.push_back({ one.name, joined(one.kind, one.leader ? m_text("squad.leads") : one.bot ? m_text("squad.bot") : std::string()), "", false, one.leader });
            mayJoin = other.open && m_spawn.mayJoin;
        {
            const bool leads = m_now.yields && other.open && !other.men.empty() && std::all_of(other.men.begin(), other.men.end(), [](const SquadMan& one) { return one.bot; });
            joinText = leads ? filled(m_text("squad.joinLead"), "#", other.name)
                     : m_text(!other.open ? "squad.full" : other.asks ? "squad.askJoin" : "squad.join") + (other.open ? " " + other.name : std::string());
        }
        }
        title = m_text(!m_spawn.mayJoin ? "squad.onceAlive" : rows.empty() ? "squad.noSquads" : "squad.toJoin");
    }
    else if (m_open == "invite")
    {
        for (const SquadMan& one : m_now.free)
        {
            const bool asked = std::find(m_asked.begin(), m_asked.end(), one.player) != m_asked.end();
            rows.push_back({ one.name, joined(one.kind, one.bot ? m_text("squad.bot") : std::string()), m_text(asked ? "squad.asked" : "squad.ask"), asked, false });
        }
        title = m_text(rows.empty() ? "squad.nobodyFree" : "squad.free");
    }
    else if (m_open == "others")
    {
        for (const SquadOther& other : m_now.others)
        {
            const std::string full = std::to_string(other.men.size()) + " / 6";
            rows.push_back({ std::to_string(other.id) + "  " + other.name, joined(other.asks ? m_text("spawn.onRequest") : std::string(), full),
                             !other.open ? std::string() : m_text(other.asks ? "squad.askRow" : "squad.join"), !other.open || !m_spawn.mayJoin, false });
        }
        title = m_text(rows.empty() ? "squad.noSquads" : m_spawn.mayJoin ? "squad.toJoin" : "squad.onceAlive");
    }
    put(m_unfolded, !m_now.squadless && !m_open.empty(), "squadUnfolded");
    put(m_insideName, Rml::String(insideName), "squadInsideName");
    put(m_join, Rml::String(joinText), "squadJoinText");
    put(m_mayJoin, mayJoin, "squadMayJoin");
    put(m_mayCreate, m_now.squadless && m_spawn.mayJoin && m_spawn.mayCreate, "squadMayCreate");
    put(m_inside, inside, "squadInside");
    put(m_title, Rml::String(title), "squadTitle");
    put(m_rows, rows, "squadRows");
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
    int number = 0;
    for (const SquadMan& one : m_now.men)
    {
        ++number;
        if (one.state != static_cast<int>(State::Away))
            people.push_back({ one.x, one.z, std::to_string(number), one.player == m_man ? CardPerson::Chosen : one.state <= 1 ? CardPerson::Hurt : CardPerson::Mate });
    }
    if (m_now.alive)
        people.push_back({ m_now.x, m_now.z, std::string(), CardPerson::Himself });
    for (const SquadDuty* const order : { &m_now.fromLeader, &m_now.fromCommander })
        if (order->kind && (order == &m_now.fromLeader || m_now.leads))
            people.push_back({ order->x, order->z, m_text("squad.order." + std::to_string(order->kind)), CardPerson::Order });
    m_card.side(m_now.side);
    m_card.people(people);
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

void SquadPage::row(int place)
{
    if (place < 0 || place >= static_cast<int>(m_rows.size()))
        return;
    if (m_now.squadless)
    {
        m_game.sound("buttonPress");
        m_other = m_now.others[place].id;
        fill();
    }
    else if (m_open == "invite" && place < static_cast<int>(m_now.free.size()) && !m_rows[place].off)
    {
        m_game.sound("buttonPress");
        m_game.squadInvite(m_now.free[place].player);
        m_asked.push_back(m_now.free[place].player);
        fill();
    }
    else if (m_open == "others" && place < static_cast<int>(m_now.others.size()) && !m_rows[place].off)
    {
        m_game.sound("buttonPress");
        m_game.spawnSquad(m_now.others[place].id);
        m_open.clear();                         // back to his squad: the new one, or the old one while its leader is asked
        m_next = 0.0;
        fill();
    }
}

void SquadPage::join()
{
    if (!m_mayJoin)
        return;
    m_game.sound("buttonPress");
    m_game.spawnSquad(m_other);
    m_next = 0.0;
}

} // namespace modernmenu
#endif
