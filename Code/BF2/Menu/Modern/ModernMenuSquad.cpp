// [CHOSEN, not recovered] See ModernMenuSquad.h and docs/squads.md.
#if defined(BF2_MODERN_MENU_UI)              // Menu/Modern/ModernMenu.cmake; nothing in the engine's own objects
#include "ModernMenuSquad.h"
#include "ModernMenuWords.h"

#include "../../Game/Orders/OrderWheel.h"
#include "../../Game/Pages/PageContents.h"
#include "../../Game/Squads/SquadRules.h"

#include <algorithm>
#include <cmath>

namespace modernmenu {
namespace {

const int kGaveUp = 3;                          // command::ProgressAbandoned; after it comes ProgressRefused

using dice::hfe::squads::State;
using dice::hfe::pages::contents;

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
bool operator==(const ShownDuty& a, const ShownDuty& b)
{
    return a.from == b.from && a.name == b.name && a.told == b.told && a.asks == b.asks && a.x == b.x && a.z == b.z;
}

template <class T> bool sameAs(const std::vector<T>& a, const std::vector<T>& b)
{
    bool all = a.size() == b.size();
    for (std::size_t i = 0; all && i < a.size(); ++i)
        all = a[i] == b[i];
    return all;
}

bool operator==(const ListedSquad& a, const ListedSquad& b)
{
    return a.id == b.id && a.number == b.number && a.name == b.name && a.full == b.full && a.colour == b.colour && a.deed == b.deed && a.own == b.own && a.locked == b.locked
        && a.open == b.open && a.off == b.off && a.leaves == b.leaves && sameAs(a.men, b.men);
}

Rml::String image(const std::string& file) { return file.empty() ? Rml::String("none") : "image( \"" + file + "\" contain center center )"; }
Rml::String percent(double part) { return std::to_string(static_cast<int>(std::lround(100.0 * std::max(0.0, std::min(1.0, part))))) + "%"; }

std::string joined(const std::string& a, const std::string& b) { return a.empty() ? b : b.empty() ? a : a + " \xC2\xB7 " + b; }

// "Name leader (#)" with the seconds that are left.
std::string withWord(std::string text, const std::string& word)
{
    const std::size_t at = text.find('#');
    return at == std::string::npos ? text : text.replace(at, 1, word);
}
std::string withNumber(std::string text, int number)
{
    const std::size_t at = text.find('#');
    return at == std::string::npos ? text : text.replace(at, 1, std::to_string(number));
}

const double kPause = 0.2;                      // seconds between two looks at the match
const double kAsked = 30.0;                     // until somebody who has been asked can be asked again

} // anonymous namespace

static std::map<int, int> numbersOf(const std::vector<SquadMan>& men);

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
        one.RegisterMember("colour", &ListedSquad::colour);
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
    model.Bind("squadMayTake", &m_mayTake);
    model.Bind("squadTakeTold", &m_takeTold);
    model.BindEventCallback("squadTakeLead", [this](Rml::DataModelHandle, Rml::Event& event, const Rml::VariantList&) {
        event.StopPropagation();
        if (m_now.untilNamed > 0)
            return;
        m_game.say("press");
        m_game.squadTake();
        m_next = 0.0;
    });
    model.BindEventCallback("squadStays", [this](Rml::DataModelHandle, Rml::Event& event, const Rml::VariantList&) {
        event.StopPropagation();
        m_game.say("decline");
        m_game.squadStays();
        m_next = 0.0;
    });
    model.BindEventCallback("squadNobody", [this](Rml::DataModelHandle, Rml::Event& event, const Rml::VariantList&) {
        event.StopPropagation();
        m_game.say("press");
        m_man = -1;
        m_watches = m_sheet = false;
        fill();
    });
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
    model.Bind("squadMayOrder", &m_mayOrder);
    model.Bind("squadArms", &m_arms);
    model.Bind("squadOrders", &m_orders);
    model.Bind("squadColumn", &m_column);
    model.Bind("squadWhom", &m_whom);
    model.Bind("squadOrderHint", &m_orderHint);
    const auto place = [](const Rml::VariantList& told) { return told.empty() ? -1 : told[0].Get<int>(); };
    model.BindEventCallback("squadOrder", [this, place](Rml::DataModelHandle, Rml::Event&, const Rml::VariantList& told) {
        const int at = place(told);
        if (at >= 0 && at < static_cast<int>(m_orders.size()))
            orderAt(m_orders[at].id);
    });
    m_asking.bind(model, [this](int id) { askAt(id); }, [this](int what) {
        m_game.say(what == 2 ? "press" : what == 1 ? "accept" : "decline");
        if (what == 2)
        {
            m_card.goesWith(std::string());
            m_card.showAt(m_now.fromCommander.x, m_now.fromCommander.z);
            return;
        }
        m_game.squadAnswer(what == 1);
        m_next = 0.0;
    }, [this] { fill(); });
    model.BindEventCallback("squadTo", [this, place](Rml::DataModelHandle, Rml::Event&, const Rml::VariantList& told) {
        const int at = place(told);
        if (at >= 0 && at < static_cast<int>(m_whom.size()))
            whom(m_whom[at].id);
    });

    model.BindEventCallback("squadChoose", [this](Rml::DataModelHandle, Rml::Event&, const Rml::VariantList& told) {
        const int player = told.empty() ? -1 : told[0].Get<int>();
        // Whom a leader presses in his list is the one whom he tells what comes next; once more, and it is for all of them again.
        const bool his = m_now.leads && m_now.botsLead && player >= 0 && player != m_now.self.player, again = his && player == m_man && m_to.size() == 1 && m_to.count(player);
        m_to.clear();
        if (his && !again)
            m_to.insert(player);
        m_man = player;
        m_game.say("press");
        m_sure = false;
        fill();
    });
    model.BindEventCallback("squadView", [this](Rml::DataModelHandle, Rml::Event&, const Rml::VariantList& told) {
        if (m_none)
            return;
        m_game.say("tab");
        turn(!told.empty() && told[0].Get<bool>());
    });
    model.BindEventCallback("squadUnfold", [this](Rml::DataModelHandle, Rml::Event&, const Rml::VariantList& told) {
        const int id = told.empty() ? 0 : told[0].Get<int>();
        m_game.say("open");
        if (!m_open.erase(id))
            m_open.insert(id);
        fill();
    });
    model.BindEventCallback("squadUnfoldAll", [this](Rml::DataModelHandle, Rml::Event&, const Rml::VariantList&) {
        m_game.say("open");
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
        m_game.say("press");
        m_game.spawnLock(!m_now.locked);
        m_next = 0.0;
    });
    model.BindEventCallback("squadDeed", [this](Rml::DataModelHandle, Rml::Event&, const Rml::VariantList& told) { deed(told.empty() ? std::string() : told[0].Get<Rml::String>()); });
    model.BindEventCallback("squadCreate", [this](Rml::DataModelHandle, Rml::Event&, const Rml::VariantList&) {
        if (!m_spawn.mayJoin || !m_spawn.mayCreate)
            return;
        m_game.say("press");
        m_game.spawnSquad(0);
        m_next = 0.0;
    });
    model.BindEventCallback("squadGoTo", [this](Rml::DataModelHandle, Rml::Event&, const Rml::VariantList& told) {      // to where that order is
        const int at = told.empty() ? -1 : told[0].Get<int>();
        if (at < 0 || at >= static_cast<int>(m_duties.size()))
            return;
        m_game.say("press");
        m_card.goesWith(std::string());
        m_card.showAt(m_duties[at].x, m_duties[at].z);
    });
    model.BindEventCallback("squadAnswer", [this](Rml::DataModelHandle, Rml::Event&, const Rml::VariantList& told) {
        m_game.say(!told.empty() && told[0].Get<bool>() ? "accept" : "decline");
        m_game.squadAnswer(!told.empty() && told[0].Get<bool>());
        m_next = 0.0;
    });
    model.BindEventCallback("pageTab", [this](Rml::DataModelHandle, Rml::Event&, const Rml::VariantList& told) {
        m_game.say("tab");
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
    m_order = m_ask = -1;
    m_to.clear();
    m_said.clear();
    m_framed = false;
    m_menu.close();
    m_card.presses([this](double x, double z, bool right) { return pressed(x, z, right); });
    m_card.turns([this](float by, bool ctrl) { return wheel(by, ctrl); });
}

// What he has in his hand to ask for; null: nothing.
const SquadMeans* SquadPage::inHand() const
{
    for (std::size_t i = 0; m_ask >= 0 && i < m_now.means.size(); ++i)
        if (AskColumn::idOf(m_now.means[i], i) == m_ask)
            return &m_now.means[i];
    return nullptr;
}

bool SquadPage::wheel(float by, bool ctrl)
{
    const SquadMeans* const one = inHand();
    if (ctrl || !one || !m_asking.wheel(*one, by))
        return false;
    fill();
    return true;
}

void SquadPage::leaves()
{
    m_menu.close();
    m_card.placing(false);
    m_card.presses(std::function<bool(double, double, bool)>());
    m_game.spawnLook(-1);
    m_card.tagged(std::string(), std::string());
    m_card.people(std::vector<CardPerson>());
    m_card.air(std::vector<CardRing>());
    m_card.jammed(false);
    m_card.goesWith(std::string());
    m_card.rests();                         // it was framed for the flags
}

std::string SquadPage::held() const
{
    const SquadMeans* const asked = m_ask >= 0 ? inHand() : nullptr;
    return m_order >= 0 && m_order < dice::hfe::orders::kDeeds ? dice::hfe::orders::nameOf(static_cast<dice::hfe::orders::Deed>(m_order)) : asked ? asked->kind : std::string();
}

bool SquadPage::back()
{
    if (m_menu.close())
        return true;
    if (m_order >= 0 || m_ask >= 0)
    {
        m_order = m_ask = -1;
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

// Who is dead looks through a mate who is there, and the leader through the men of his squad, or everybody where the mod says so: the server holds to that, too.
void SquadPage::look()
{
    const SquadMan* const one = man();
    // One sees him fall and lie there, and the place for a moment longer once he is dead (kMourns of SpawnCamera.cpp).
    const bool lives = one && one != &m_now.self && one->state != static_cast<int>(State::Away);
    if (lives)
        m_livedAt = m_at, m_lived = one->player;
    const bool there = lives || (one && one->player == m_lived && m_at >= m_livedAt && m_at - m_livedAt < 2.2);
    if (!there && one && one->player == m_lived)        // he waits to come back now: the next one who lives, and nobody has to choose again
    {
        m_lived = -1;
        for (const SquadMan& next : m_now.men)
            if (next.state != static_cast<int>(State::Away) && next.player != one->player)
            {
                m_man = next.player;
                m_sure = false;
                fill();
                return look();
            }
    }
    const bool looks = (!m_now.alive || ((m_now.leads || m_now.viewsAlive) && m_watches)) && !m_now.squadless && there && m_now.views && !m_now.blind;
    m_game.spawnLook(looks ? one->player : -1);
    put(m_live, looks, "squadLive");
    m_watches = m_watches && looks;
}

// Whoever looks through a man sees on the map where that is: it goes there, close by, and along with him, until he pulls it somewhere else.
void SquadPage::focus()
{
    const SquadMan* const one = m_live ? man() : nullptr;
    const std::string mark = one ? markOf(*one) : std::string();        // another one when he gets in or out
    if (mark != m_focused)
    {
        m_focused = mark;
        m_card.goesWith(mark);
    }
}

void SquadPage::refresh(const SpawnScreen& spawn, double now)
{
    m_spawn = spawn;
    m_at = now;
    if (!m_framed)                              // the part of the level that is played for, as for a commander
        m_framed = m_card.showFlags();
    if (now >= m_next || now < m_next - 2.0 * kPause || m_contacts != m_game.contactChanges())       // whom the drone has just found is there at once
    {
        m_contacts = m_game.contactChanges();
        m_next = now + kPause;
        m_now = m_game.squadScreen();
        if (m_had >= 0 && m_now.number && m_now.number != m_had)            // he has just got into one: there it is
            m_all = false;
        m_had = m_now.number;
        if (!man())                             // who waits to come back looks through somebody at once; in the match the map has the room until he presses on a man
            m_man = m_now.men.empty() || m_now.alive ? -1 : m_now.men[0].player, m_sure = false;
        fill();
    }
    look();
    focus();
    m_menu.place(m_size());
}

// ---- the orders of a leader

namespace {

namespace orders = dice::hfe::orders;

Rml::String pictureOf(const std::string& name) { return "image( \"images/order_" + name + ".png\" contain center center )"; }
std::string clock(int seconds) { return std::to_string(seconds / 60) + (seconds % 60 < 10 ? ":0" : ":") + std::to_string(seconds % 60); }
// These are about him, or about what each of them does where he stands: no place on the map is asked for.
bool needsPlace(orders::Deed deed) { return deed == orders::Attack || deed == orders::Cover || deed == orders::Go || deed == orders::Destroy; }

} // anonymous namespace

void SquadPage::fillOrders()
{
    const bool may = mayOrder() && !m_lists;
    put(m_mayOrder, m_now.leads && !m_lists, "squadMayOrder");
    if (!may)
        m_order = m_ask = -1;
    std::vector<MenuWho> who;
    std::set<int> there;
    const std::map<int, int> numbers = numbersOf(m_now.men);
    MenuWho all;
    all.id = -1;
    all.name = m_text("squad.whole");
    all.colour = "#6fe08b";
    who.push_back(all);
    for (const SquadMan& man : m_now.men)
        if (man.bot || m_now.botsLead)              // a player goes by the order of his squad, where the server does not know one for him alone
        {
            MenuWho one;
            one.id = man.player;
            one.name = std::to_string(numbers.at(man.player)) + "  " + man.name;
            one.colour = man.state == static_cast<int>(State::Down) ? "#ff5a4f" : man.state == static_cast<int>(State::Hurt) ? "#ffb454" : "#6fe08b";
            one.on = m_to.count(man.player) != 0;
            there.insert(man.player);
            who.push_back(one);
        }
    for (auto one = m_to.begin(); one != m_to.end();)
        one = there.count(*one) ? std::next(one) : m_to.erase(one);
    who[0].on = m_to.empty();
    std::vector<MenuDeed> deeds, asks;
    for (const std::string& name : contents().list("wheel.orders"))
        for (int i = 0; i < orders::kDeeds; ++i)
            if (name == orders::nameOf(static_cast<orders::Deed>(i)))
            {
                MenuDeed one;
                one.id = i;
                one.icon = pictureOf(name);
                one.name = m_text("order." + name);
                one.off = !may;
                one.on = may && m_order == i;
                deeds.push_back(one);
            }
    const bool chief = !m_spawn.commander.empty();
    for (std::size_t i = 0; i < m_now.means.size(); ++i)        // for the menu on the map: his column says more
    {
        const SquadMeans& known = m_now.means[i];
        MenuDeed one;
        one.id = AskColumn::idOf(known, i);
        one.icon = known.icon.empty() ? pictureOf(known.kind) : "image( \"" + known.icon + "\" contain center center )";
        one.name = m_text(known.name);
        one.off = !may || !chief || known.gone;
        one.on = may && m_ask == one.id;
        one.waits = known.seconds > 0;
        one.told = one.waits ? clock(known.seconds) : std::string();
        asks.push_back(one);
    }
    put(m_arms, m_order >= 0 || m_ask >= 0, "squadArms");
    m_card.placing(m_arms);
    bool cone = false;
    const SquadMeans* const asked = m_arms ? inHand() : nullptr;
    const double wide = asked && asked->placed ? m_asking.wide(*asked, cone) : 0.0;
    m_card.aims(wide, false);                   // the commander turns a cone; here it is how far it goes
    const bool said = !m_said.empty() && m_at - m_sent < contents().number("command.saidSeconds") && m_at >= m_sent;
    put(m_orderHint, !may ? Rml::String(m_text("squad.orderAlive")) : m_arms ? Rml::String(m_text("command.press")) : said ? m_said : Rml::String(m_text("squad.orderHint")), "squadOrderHint");
    if (m_menu.isOpen())
        m_menu.fill(std::string(), who, deeds, chief ? withWord(m_text("squad.askChief"), m_spawn.commander) : m_text("squad.noChief"), asks);
    if (!same(m_whom, who))
        m_whom.swap(who), m_model.DirtyVariable("squadWhom");
    if (!same(m_orders, deeds))
        m_orders.swap(deeds), m_model.DirtyVariable("squadOrders");
}

std::string SquadPage::placeAt(double x, double z) const
{
    double nearest = std::max(45.0, m_card.metresOf(24.0));
    std::string name = m_card.squareAt(x, z);
    if (m_spawn.card)
        for (const CardFlag& flag : m_spawn.card->flags)
            if (std::hypot(flag.told.x - x, flag.told.z - z) < nearest)
            {
                nearest = std::hypot(flag.told.x - x, flag.told.z - z);
                name = flag.name;
            }
    return name;
}

void SquadPage::whom(int player)
{
    m_game.say("press");
    if (player < 0)
        m_to.clear();
    else if (!m_to.erase(player))
        m_to.insert(player);
    fill();
}

void SquadPage::orderAt(int deed)
{
    if (!mayOrder() || deed < 0 || deed >= orders::kDeeds)
        return;
    m_game.say("order");
    m_ask = -1;
    if (needsPlace(static_cast<orders::Deed>(deed)))
        m_order = m_order == deed ? -1 : deed;
    else
    {
        m_order = -1;
        send(deed, -1, m_now.x, m_now.z);
    }
    fill();
}

void SquadPage::askAt(int means)
{
    if (!mayOrder())
        return;
    m_game.say("asset");
    m_order = -1;
    const std::size_t own = means >= kOwnMeans ? static_cast<std::size_t>(means - kOwnMeans) : m_now.means.size();
    if (own < m_now.means.size() && !m_now.means[own].placed)       // a scan is everywhere
    {
        m_ask = -1;
        send(-1, means, m_now.x, m_now.z);
    }
    else
        m_ask = m_ask == means ? -1 : means;
    fill();
}

bool SquadPage::pressed(int virtualKey)
{
    const int id = m_asking.pressed(virtualKey);
    if (id >= 0)
        askAt(id);
    return id != -1;
}

void SquadPage::send(int deed, int means, double x, double z)
{
    for (std::size_t i = 0; means >= 0 && i < m_now.means.size(); ++i)          // how he would like to have it goes before the request
        if (AskColumn::idOf(m_now.means[i], i) == means)
            m_game.squadSet(m_now.means[i].id.empty() ? m_now.means[i].kind : m_now.means[i].id, m_asking.set(m_now.means[i]));
    if (means >= kOwnMeans)
    {
        const std::size_t at = static_cast<std::size_t>(means - kOwnMeans);
        if (at >= m_now.means.size())
            return;
        m_game.squadAskFor(m_now.means[at].id.empty() ? m_now.means[at].kind : m_now.means[at].id, x, z);
        m_said = joined(withWord(m_text("squad.asked2"), m_text(m_now.means[at].name)), m_now.means[at].placed ? placeAt(x, z) : std::string());
        m_sent = m_at;
        m_next = 0.0;
        return;
    }
    if (!m_game.squadOrder(deed, means, x, z, std::vector<int>(m_to.begin(), m_to.end())))
        return;
    const std::string what = m_text(std::string("order.") + (means >= 0 ? orders::nameOf(static_cast<orders::Means>(means)) : orders::nameOf(static_cast<orders::Deed>(deed))));
    const bool there = means >= 0 || needsPlace(static_cast<orders::Deed>(deed));
    m_said = joined(withWord(m_text(means >= 0 ? "squad.asked2" : "squad.sent"), what), there ? placeAt(x, z) : std::string());
    m_sent = m_at;
    m_next = 0.0;
}

void SquadPage::openMenu(double x, double z)
{
    double left = 0.0, top = 0.0;
    if (!m_card.screenOf(x, z, left, top))
        return;
    m_menuAt[0] = x;
    m_menuAt[1] = z;
    m_game.say("open");
    const std::string place = placeAt(x, z);
    m_menu.open(left, top, place == m_card.squareAt(x, z) ? withWord(m_text("menu.square"), place) : place, [this](MapMenu::Press what, int id) { menuPressed(what, id); });
    fillOrders();
}

void SquadPage::menuPressed(MapMenu::Press what, int id)
{
    if (what == MapMenu::Who)
        return whom(id);
    m_game.say(what == MapMenu::Order ? "order" : "asset");
    send(what == MapMenu::Order ? id : -1, what == MapMenu::Means ? id : -1, m_menuAt[0], m_menuAt[1]);
    fill();
}

// As on the page of the commander: the left button gives what he has in his hand, the right one puts it away, and with an empty hand it opens the menu of that place.
bool SquadPage::pressed(double x, double z, bool right)
{
    if (!right && m_menu.close())
        return true;
    if (!mayOrder() || m_lists)
        return false;
    if (right && m_order < 0 && m_ask < 0)
    {
        openMenu(x, z);
        return true;
    }
    if (m_order < 0 && m_ask < 0)
        return false;
    m_game.say(right ? "close" : m_ask >= 0 ? "asset" : "order");
    if (!right)
        send(m_order, m_ask, x, z);
    m_order = m_ask = -1;
    fill();
    return true;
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
    if (man.state == static_cast<int>(State::Fine) || man.state == static_cast<int>(State::Hurt))
    {
        // What a bot is at, and above all what has become of an order: it is seen that he has got it.
        if (!man.job.empty() && man.progress >= kGaveUp)
        {
            if (man.why == "leader")                // whoever leads now has not told him anything yet
                return m_now.leads ? m_text("squad.yours") : std::string();
            const std::string why = man.why.empty() ? std::string() : m_text("radio.why." + man.why);
            return joined(m_text("squad.gaveUp"), why.compare(0, 10, "radio.why.") == 0 ? std::string() : why);
        }
        if (!man.job.empty() && (man.told || man.vehicle.empty()))
            return joined(withWord(m_text("command.job." + man.job), !man.place.empty() && man.place[0] == '@' ? m_text(man.place.substr(1)) : man.place), man.away > 15 ? distance(man.away) : std::string());
        if (man.state == static_cast<int>(State::Fine))
            return man.vehicle;
    }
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
    put(m_column, m_now.leads && m_lives && !m_lists, "squadColumn");
    fillMen();
    fillDeeds();
    const SquadMan* const one = m_lists ? nullptr : man();
    m_record.show(m_model, one && m_sheet && (m_now.leads || one == &m_now.self) ? m_man : -1);
    fillSquads();
    fillDuties();
    fillMap();
    fillOrders();
    m_asking.fill(m_now, m_spawn.commander, distance(m_now.fromCommander.metres), m_column && !m_hasMan, mayOrder() && !m_lists, m_ask);
    // The lead of a squad that a bot has: it is there to be taken, and he need not look for it.
    const bool may = !m_now.squadless && !m_now.commands && !m_now.leads && m_now.idle && !m_lists && !m_now.stays;
    put(m_mayTake, may, "squadMayTake");
    put(m_takeTold, Rml::String(m_now.untilNamed > 0 ? withNumber(m_text("squad.takeIn"), m_now.untilNamed) : m_text("squad.take")), "squadTakeTold");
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
        if (m_now.leads && !self && one->told)
            deeds.push_back({ "free", m_text("squad.free"), false, true, false });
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
        if ((m_now.leads || m_now.viewsAlive) && !self && m_now.alive && m_now.views)
            deeds.push_back({ "watch", m_text("command.eyes"), m_now.blind || one->state == static_cast<int>(State::Away), m_watches, false });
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
    const bool blind = one && !self && m_now.blind && (m_now.leads || m_now.viewsAlive || !m_now.alive);
    put(m_hint, Rml::String(m_lists ? std::string() : blind ? m_text("squad.blind") : m_now.men.empty() ? m_text("squad.alone") : one && !self && m_now.alive && !m_now.leads && !m_now.viewsAlive ? m_text("squad.eyesLater") : std::string()),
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
        shown.colour = Card::squadColour(other.id, m_now.number);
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
                                : m_now.squadless ? m_text(m_spawn.mayCreate ? "squad.noneHint" : "squad.nineHint") : std::string()), "squadListHint");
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
        shown.x = order.x;
        shown.z = order.z;
        duties.push_back(shown);
    };
    if (m_now.fromCommander.kind && !(m_column && !m_hasMan))       // else his column has it
        duty(m_now.fromCommander, "squad.fromCommander");
    if (m_now.mine.kind)
    {
        ShownDuty shown;
        shown.from = m_text("squad.forYou");
        shown.name = joined(m_text("squad.mine." + m_now.mine.job), m_now.mine.place);
        shown.told = distance(m_now.mine.metres);
        shown.x = m_now.mine.x;
        shown.z = m_now.mine.z;
        duties.push_back(shown);
    }
    duty(m_now.fromLeader, "squad.fromLeader");
    if (!m_now.fromLeader.kind && !m_now.fromCommander.kind)
        duty(m_now.mission, "squad.mission");
    put(m_duties, duties, "squadDuties");
}

void SquadPage::fillMap()
{
    // All of his side, whom they have seen of the other one, and what falls out of the sky: what the small map of the game shows him as well.
    std::vector<CardPerson> people = m_spawn.enemies, side = m_spawn.people;
    side.erase(std::remove_if(side.begin(), side.end(), [this](const CardPerson& one) { return !m_lists && one.kind == CardPerson::Own; }), side.end());
    for (CardPerson& one : side)
    {
        one.lit = m_lists && one.squad && m_open.count(one.squad) != 0;
        if (one.squad)
            one.colour = Card::squadColour(one.squad, m_now.number);
    }
    people.insert(people.end(), side.begin(), side.end());
    people.insert(people.end(), m_spawn.falls.begin(), m_spawn.falls.end());
    if (!m_lists)
    {
        const std::map<int, int> numbers = numbersOf(m_now.men);
        for (const SquadMan& one : m_now.men)
        {
            if (one.state == static_cast<int>(State::Away))
                continue;
            const std::string mark = markOf(one);
            if (mark[0] == 'v')                 // the vehicle is where he is: his number stands beside it, and no mark of his own lies over it
            {
                for (CardPerson& ride : people)
                    if (ride.id == mark)
                    {
                        ride.word += (ride.word.empty() ? "" : " ") + (one.leader ? std::to_string(m_now.number) : std::to_string(numbers.at(one.player)));
                        ride.colour = Card::colourOf(CardPerson::Own);
                        ride.lit = ride.lit || one.player == m_man || m_to.count(one.player) != 0;
                    }
                continue;
            }
            // The leader has the badge with the number of the squad, the others are arrows with the number that they have in the list. Who lies there is told apart.
            people.push_back({ one.x, one.z, one.state == 0 ? "+" : std::string(), one.state == 0 ? CardPerson::Hurt : CardPerson::Own });
            people.back().key = people.back().id = "p" + std::to_string(one.player);
            people.back().name = one.name;
            people.back().health = one.health;
            people.back().squad = m_now.number;
            people.back().leader = one.leader;
            people.back().word = one.leader ? std::string() : std::to_string(numbers.at(one.player));
            people.back().lit = one.player == m_man || m_to.count(one.player) != 0;
            people.back().player = one.player;
            people.back().turns = one.state > 0;        // who lies there looks nowhere
        }
    }
    if (m_now.alive || m_now.flies)
    {
        people.push_back({ m_now.x, m_now.z, std::string(), CardPerson::Himself });
        people.back().key = "self";
        people.back().player = CardStand::kSelf;
        people.back().turns = true;
    }
    // Where the squad has been sent, by its leader and by the commander: what for hangs above the place, and a line goes there.
    static const char* const kOfOrder[] = { "go", "attack", "defend", "repair", "destroy", "destroy", "attack" };           // 4 to 10
    std::vector<CardWay> ways;
    std::vector<CardRing> air = m_spawn.air;
    for (const SquadAsk& one : m_now.asks)
    {
        CardRing ring;
        ring.x = one.x;
        ring.z = one.z;
        ring.metres = one.name == "drone" ? 100.0 : 25.0;
        ring.tone = "asked";
        ring.what = one.name;
        ring.key = one.name;
        ring.label = m_text(one.title.empty() ? "order." + one.name : one.title) + " \xC2\xB7 " + withNumber(m_text("squad.askedFor"), one.seconds);
        air.push_back(ring);
    }
    double from[2] = { m_now.x, m_now.z };
    std::string who = m_now.alive ? "self" : std::string();
    for (const SquadMan& one : m_now.men)
        if (one.leader && one.state != static_cast<int>(State::Away))
        {
            from[0] = one.x;
            from[1] = one.z;
            who = "p" + std::to_string(one.player);
        }
    for (const SquadDuty* const order : { m_now.fromLeader.kind || m_now.fromCommander.kind ? &m_now.fromLeader : &m_now.mission, &m_now.fromCommander })
        if (order->kind >= 4 && order->kind <= 10)
        {
            const bool his = order == &m_now.fromCommander;
            CardPerson goal(order->x, order->z, his ? m_text("squad.chiefShort") : std::string(), CardPerson::Duty);
            goal.key = his ? "chief" : "leader";
            goal.icon = std::string("images/order_") + kOfOrder[order->kind - 4] + ".png";
            goal.colour = his ? Card::colourOf(CardPerson::Wish) : Card::colourOf(CardPerson::Own);
            goal.lit = true;
            goal.beside = his && m_now.fromLeader.kind && std::hypot(m_now.fromLeader.x - order->x, m_now.fromLeader.z - order->z) < 40.0;
            people.push_back(goal);
            if (who.empty() || std::hypot(order->x - from[0], order->z - from[1]) < 25.0)
                continue;
            CardWay way;
            way.path = { { from[0], from[1] }, { order->x, order->z } };
            way.from = who;
            way.colour = goal.colour;
            way.lit = true;
            ways.push_back(way);
        }
    if (m_now.mine.kind && m_now.mine.job != "follow" && m_now.alive)
    {
        static const std::pair<const char*, const char*> kOfJob[] = { { "move", "go" }, { "take", "attack" }, { "hold", "defend" }, { "destroy", "destroy" }, { "repair", "repair" } };
        std::string icon = "go";
        for (const auto& job : kOfJob)
            icon = m_now.mine.job == job.first ? job.second : icon;
        CardPerson goal(m_now.mine.x, m_now.mine.z, m_text("squad.youShort"), CardPerson::Duty);
        goal.key = "mine";
        goal.icon = "images/order_" + icon + ".png";
        goal.colour = "#ffffff";
        goal.lit = true;
        people.push_back(goal);
        if (std::hypot(m_now.mine.x - m_now.x, m_now.mine.z - m_now.z) > 25.0)
        {
            CardWay way;
            way.path = { { m_now.x, m_now.z }, { m_now.mine.x, m_now.mine.z } };
            way.from = "self";
            way.colour = goal.colour;
            way.lit = true;
            ways.push_back(way);
        }
    }
    m_card.side(m_now.side);
    if (m_spawn.jammed)
        ways.clear();
    m_card.jammed(m_spawn.jammed);
    const SquadMan* const chosen = m_lists ? nullptr : man();
    const bool told = chosen && chosen != &m_now.self && chosen->state != static_cast<int>(State::Away);
    m_card.tagged(told ? markOf(*chosen) : std::string(), told ? chosen->name : std::string());
    m_card.people(people);
    m_card.air(air, ways);
}

std::string SquadPage::markOf(const SquadMan& man) const
{
    const std::string ride = "v" + std::to_string(man.ride);
    const bool rides = man.ride && std::any_of(m_spawn.people.begin(), m_spawn.people.end(), [&ride](const CardPerson& one) { return one.kind == CardPerson::Ride && one.id == ride; });
    return rides ? ride : "p" + std::to_string(man.player);
}

void SquadPage::deed(const std::string& id)
{
    const SquadMan* const one = man();
    if (!one)
        return;
    for (const ShownDeed& shown : m_deeds)
        if (shown.id == id && shown.off)
            return;
    m_game.say("press");
    const bool sure = m_sure;
    m_sure = id == "remove" && !sure;
    if (id == "name")
        m_game.squadLead(one->player);
    else if (id == "take")
        m_game.squadTake();
    else if (id == "free")
        m_game.squadFree(one->player);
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
            m_game.say("press");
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
                m_game.say("press");
                m_game.squadInvite(player);
                m_asked[player] = m_at;
                m_next = 0.0;
                return;
            }
}

} // namespace modernmenu
#endif
