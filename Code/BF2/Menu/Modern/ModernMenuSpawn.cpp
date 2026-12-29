// [CHOSEN, not recovered] See ModernMenuSpawn.h and docs/kits.md.
#if defined(BF2_MODERN_MENU_UI)              // Menu/Modern/ModernMenu.cmake; nothing in the engine's own objects
#include "ModernMenuSpawn.h"
#include "ModernMenuArsenal.h"
#include "ModernMenuWords.h"

#include "../../Game/Pages/PageContents.h"

#include <algorithm>
#include <cmath>
#include <cstdio>

namespace modernmenu {

using dice::hfe::pages::contents;

namespace {

bool operator==(const ShownClass& a, const ShownClass& b) { return a.name == b.name && a.icon == b.icon && a.chosen == b.chosen; }
bool operator==(const ShownSlot& a, const ShownSlot& b)
{
    return a.kind == b.kind && a.name == b.name && a.icon == b.icon && a.worn == b.worn && a.badges == b.badges && a.opens == b.opens && a.open == b.open && a.key == b.key;
}
bool operator==(const ShownItem& a, const ShownItem& b) { return a.name == b.name && a.icon == b.icon && a.why == b.why && a.chosen == b.chosen && a.opens == b.opens; }
bool operator==(const ShownFit& a, const ShownFit& b) { return a.id == b.id && a.name == b.name && a.chosen == b.chosen; }
bool operator==(const ShownFits& a, const ShownFits& b)
{
    return a.type == b.type && a.fits.size() == b.fits.size()
        && std::equal(a.fits.begin(), a.fits.end(), b.fits.begin(), [](const ShownFit& one, const ShownFit& other) { return one == other; });
}
bool operator==(const ShownWhere& a, const ShownWhere& b)
{
    return a.name == b.name && a.icon == b.icon && a.more == b.more && a.chosen == b.chosen && a.open == b.open && a.lands == b.lands && a.place == b.place;
}
bool operator==(const ShownWheres& a, const ShownWheres& b)
{
    return a.name == b.name && a.places.size() == b.places.size()
        && std::equal(a.places.begin(), a.places.end(), b.places.begin(), [](const ShownWhere& one, const ShownWhere& other) { return one == other; });
}
bool operator==(const ShownMate& a, const ShownMate& b) { return a.name == b.name && a.icon == b.icon && a.alive == b.alive && a.leader == b.leader; }
bool operator==(const ShownSquad& a, const ShownSquad& b) { return a.name == b.name && a.members == b.members && a.open == b.open; }


template <class T> bool sameAs(const std::vector<T>& a, const std::vector<T>& b)
{
    bool all = a.size() == b.size();
    for (std::size_t i = 0; all && i < a.size(); ++i)
        all = a[i] == b[i];
    return all;
}

Rml::String image(const std::string& file) { return file.empty() ? Rml::String("none") : "image( \"" + file + "\" contain center center )"; }

// Words that are drawn, not laid out. The seconds change every second, and the page of a large level, with hundreds of vehicles on its map,
// takes some milliseconds to lay out.
Rml::String drawn(std::string words)
{
    std::replace(words.begin(), words.end(), '"', '\'');
    return "text( \"" + words + "\" )";
}

bool longWord(const std::string& name)
{
    std::size_t now = 0, longest = 0;
    for (const char c : name)
    {
        now = c == ' ' ? 0 : now + 1;
        longest = std::max(longest, now);
    }
    return longest > 10;
}

std::string kilograms(double weight)
{
    char text[32];
    std::snprintf(text, sizeof(text), "%.1f", weight);
    return text;
}

} // anonymous namespace

template <class T> void Spawn::put(std::vector<T>& where, std::vector<T>& with, const char* name)
{
    if (sameAs(where, with))
        return;
    where.swap(with);
    m_model.DirtyVariable(name);
}

void Spawn::bind(Rml::DataModelConstructor& model)
{
    if (auto one = model.RegisterStruct<ShownClass>())
    {
        one.RegisterMember("name", &ShownClass::name);
        one.RegisterMember("icon", &ShownClass::icon);
        one.RegisterMember("chosen", &ShownClass::chosen);
    }
    model.RegisterArray<std::vector<ShownClass>>();
    model.RegisterArray<std::vector<Rml::String>>();           // of the arsenal, too
    if (auto one = model.RegisterStruct<ShownSlot>())
    {
        one.RegisterMember("kind", &ShownSlot::kind);
        one.RegisterMember("name", &ShownSlot::name);
        one.RegisterMember("icon", &ShownSlot::icon);
        one.RegisterMember("worn", &ShownSlot::worn);
        one.RegisterMember("badges", &ShownSlot::badges);
        one.RegisterMember("opens", &ShownSlot::opens);
        one.RegisterMember("key", &ShownSlot::key);
        one.RegisterMember("open", &ShownSlot::open);
        one.RegisterMember("narrow", &ShownSlot::narrow);
    }
    model.RegisterArray<std::vector<ShownSlot>>();
    if (auto one = model.RegisterStruct<ShownItem>())
    {
        one.RegisterMember("name", &ShownItem::name);
        one.RegisterMember("icon", &ShownItem::icon);
        one.RegisterMember("why", &ShownItem::why);
        one.RegisterMember("chosen", &ShownItem::chosen);
        one.RegisterMember("narrow", &ShownItem::narrow);
        one.RegisterMember("opens", &ShownItem::opens);
    }
    model.RegisterArray<std::vector<ShownItem>>();
    if (auto one = model.RegisterStruct<ShownFit>())
    {
        one.RegisterMember("name", &ShownFit::name);
        one.RegisterMember("chosen", &ShownFit::chosen);
        one.RegisterMember("off", &ShownFit::off);
        one.RegisterMember("opens", &ShownFit::opens);
    }
    model.RegisterArray<std::vector<ShownFit>>();
    if (auto one = model.RegisterStruct<ShownFits>())
    {
        one.RegisterMember("type", &ShownFits::type);
        one.RegisterMember("fits", &ShownFits::fits);
    }
    model.RegisterArray<std::vector<ShownFits>>();
    if (auto one = model.RegisterStruct<ShownWhere>())
    {
        one.RegisterMember("name", &ShownWhere::name);
        one.RegisterMember("more", &ShownWhere::more);
        one.RegisterMember("chosen", &ShownWhere::chosen);
        one.RegisterMember("open", &ShownWhere::open);
        one.RegisterMember("lands", &ShownWhere::lands);
        one.RegisterMember("icon", &ShownWhere::icon);
        one.RegisterMember("place", &ShownWhere::place);
    }
    model.RegisterArray<std::vector<ShownWhere>>();
    if (auto one = model.RegisterStruct<ShownWheres>())
    {
        one.RegisterMember("name", &ShownWheres::name);
        one.RegisterMember("places", &ShownWheres::places);
    }
    model.RegisterArray<std::vector<ShownWheres>>();
    if (auto one = model.RegisterStruct<ShownMate>())
    {
        one.RegisterMember("name", &ShownMate::name);
        one.RegisterMember("icon", &ShownMate::icon);
        one.RegisterMember("alive", &ShownMate::alive);
        one.RegisterMember("leader", &ShownMate::leader);
    }
    model.RegisterArray<std::vector<ShownMate>>();
    if (auto one = model.RegisterStruct<ShownSquad>())
    {
        one.RegisterMember("name", &ShownSquad::name);
        one.RegisterMember("members", &ShownSquad::members);
        one.RegisterMember("open", &ShownSquad::open);
    }
    model.RegisterArray<std::vector<ShownSquad>>();
    if (auto one = model.RegisterStruct<ShownSaid>())
    {
        one.RegisterMember("text", &ShownSaid::text);
        one.RegisterMember("from", &ShownSaid::from);
    }
    model.RegisterArray<std::vector<ShownSaid>>();

    model.Bind("spawnArmy", &m_army);
    model.Bind("spawnBanner", &m_banner);
    model.Bind("spawnOther", &m_other);
    model.Bind("spawnOtherBanner", &m_otherBanner);
    model.Bind("spawnMen", &m_men);
    model.Bind("spawnOtherMen", &m_otherMen);
    model.Bind("spawnSideText", &m_sideText);
    model.Bind("spawnAsksSide", &m_asksSide);
    model.Bind("spawnMayEnd", &m_mayEnd);
    model.Bind("spawnEndText", &m_endText);
    model.Bind("spawnAsksEnd", &m_asksEnd);
    model.Bind("spawnMayRoam", &m_mayRoam);
    model.Bind("spawnMayClose", &m_mayClose);
    model.Bind("spawnAlone", &m_alone);
    model.Bind("spawnAlways", &m_always);
    model.Bind("spawnClasses", &m_classes);
    model.Bind("spawnSlots", &m_slots);
    model.Bind("spawnItems", &m_items);
    model.Bind("spawnItemsOf", &m_itemsOf);
    model.Bind("spawnChoosing", &m_choosing);
    model.Bind("spawnViews", &m_views);
    model.Bind("spawnWhere", &m_where);
    model.Bind("spawnLost", &m_lost);
    model.Bind("spawnSquad", &m_squad);
    model.Bind("spawnMates", &m_mates);
    model.Bind("spawnFits", &m_fits);
    model.Bind("spawnSquads", &m_squads);
    model.Bind("spawnSquadless", &m_squadless);
    model.Bind("spawnMayJoin", &m_mayJoin);
    model.Bind("spawnSquadsFull", &m_squadsFull);
    model.Bind("spawnCanCommand", &m_canCommand);
    model.Bind("spawnCommands", &m_commands);
    model.Bind("spawnLeads", &m_leads);
    model.Bind("spawnLocked", &m_locked);
    model.Bind("spawnCommander", &m_commander);
    model.Bind("spawnLines", &m_lines);
    model.Bind("spawnTalks", &m_talks);
    model.Bind("spawnNaming", &m_names);
    model.Bind("spawnNewName", &m_newName);
    model.BindEventCallback("spawnNames", [this](Rml::DataModelHandle, Rml::Event&, const Rml::VariantList&) {
        if (!m_names && (!m_now.mayJoin || !m_now.mayCreate))
            return;
        m_game.say("press");
        put(m_talks, false, "spawnTalks");
        put(m_newName, Rml::String(), "spawnNewName");
        put(m_names, !m_names, "spawnNaming");
        if (m_names)
            m_typesIn("spawnNewName");
    });
    model.BindEventCallback("spawnMakes", [this](Rml::DataModelHandle, Rml::Event&, const Rml::VariantList&) { makes(); });
    model.Bind("spawnWords", &m_words);
    model.Bind("spawnTo", &m_toText);
    model.Bind("spawnTalkKeys", &m_talkKeys);
    model.Bind("spawnQuestion", &m_question);
    model.Bind("spawnGoText", &m_go);
    model.Bind("spawnWaits", &m_waits);
    model.Bind("spawnHint", &m_hint);
    model.Bind("spawnReady", &m_ready);
    model.Bind("spawnAsked", &m_asked);
    model.Bind("spawnAlive", &m_alive);
    model.Bind("spawnWeighed", &m_weighed);
    model.Bind("spawnHeavy", &m_heavy);
    model.Bind("spawnWeight", &m_weight);
    model.Bind("spawnWeightPart", &m_weightPart);

    model.BindEventCallback("spawnSide", [this](Rml::DataModelHandle, Rml::Event&, const Rml::VariantList&) {
        m_game.say("press");
        if (m_now.mayEnd && !sure("side"))      // the other side has no use for his soldier: he dies
            return;
        open(-1);
        m_game.spawnSide(3 - m_now.side);
    });
    model.BindEventCallback("spawnEnd", [this](Rml::DataModelHandle, Rml::Event&, const Rml::VariantList&) {
        m_game.say("close");
        if (m_now.mayEnd && sure("end"))
            m_game.spawnEnd();
    });
    model.BindEventCallback("spawnRoam", [this](Rml::DataModelHandle, Rml::Event&, const Rml::VariantList&) {
        m_game.say("press");
        if (m_now.mayRoam)
            m_game.spawnRoam();
    });
    model.BindEventCallback("spawnTurnAlone", [this](Rml::DataModelHandle, Rml::Event&, const Rml::VariantList&) {
        m_game.spawnAlone(!m_now.alone);
    });
    model.BindEventCallback("spawnClass", [this](Rml::DataModelHandle, Rml::Event&, const Rml::VariantList& told) {
        m_game.say("press");
        open(-1);
        m_game.spawnClass(told.empty() ? 0 : told[0].Get<int>());
    });
    model.BindEventCallback("spawnSlot", [this](Rml::DataModelHandle, Rml::Event&, const Rml::VariantList& told) {
        const int slot = told.empty() ? -1 : told[0].Get<int>();
        // One thing alone opens only to be looked at.
        if (slot < 0 || slot >= static_cast<int>(m_now.slots.size())
            || (m_now.slots[slot].items.size() < 2 && m_now.slots[slot].fits.empty() && !shows()))
            return;
        m_game.say("press");
        open(m_now.slots[slot].slot == m_open ? -1 : slot);
    });
    model.BindEventCallback("spawnItem", [this](Rml::DataModelHandle, Rml::Event&, const Rml::VariantList& told) {
        const int place = told.empty() ? -1 : told[0].Get<int>();
        for (const SpawnSlot& slot : m_now.slots)
            if (slot.slot == m_open && place >= 0 && place < static_cast<int>(slot.items.size()) && slot.items[place].opens)
            {
                m_game.say("press");
                if (sure("open"))               // his rank gives him a few of them only
                    m_game.spawnOpen();
                return;
            }
        for (const SpawnSlot& slot : m_now.slots)
            if (slot.slot == m_open && place >= 0 && place < static_cast<int>(slot.items.size()) && slot.items[place].why.empty())
            {
                m_game.say("press");
                m_game.spawnItem(slot.slot, slot.items[place].id);
                return;
            }
    });
    model.BindEventCallback("spawnAt", [this](Rml::DataModelHandle, Rml::Event&, const Rml::VariantList& told) {
        const int place = told.empty() ? -1 : told[0].Get<int>();
        if (place < 0 || place >= static_cast<int>(m_now.places.size()) || !m_now.places[place].open)
            return;
        m_game.say("press");
        // One of the list is shown close by, and with a second press all of the map again. A press on the map itself moves nothing: the next one is meant for what lies there.
        const SpawnPlace& chosen = m_now.places[place];
        m_near = m_near == chosen.group || contents().number("spawn.zoomMetres") <= 0.0 ? 0 : chosen.group;
        m_card.comesTo(m_near, chosen.x, chosen.z, contents().number("spawn.zoomMetres"));
        m_game.spawnAt(chosen.group);
    });
    model.BindEventCallback("spawnJoin", [this](Rml::DataModelHandle, Rml::Event&, const Rml::VariantList& told) {
        const int row = told.empty() ? -1 : told[0].Get<int>();         // -1: a new one, -2: out of his own
        if (row >= static_cast<int>(m_now.squads.size()) || (row >= 0 && !m_now.squads[row].open) || (row >= -1 && !m_now.mayJoin)
            || (row == -1 && !m_now.mayCreate))
            return;
        m_game.say("press");
        m_over = -1;
        look();
        m_game.spawnSquad(row >= 0 ? m_now.squads[row].id : row == -1 ? 0 : -1);
    });
    model.BindEventCallback("spawnFit", [this](Rml::DataModelHandle, Rml::Event&, const Rml::VariantList& told) {
        const int row = told.size() < 2 ? -1 : told[0].Get<int>(), place = told.size() < 2 ? -1 : told[1].Get<int>();
        if (row < 0 || row >= static_cast<int>(m_fits.size()) || place < 0 || place >= static_cast<int>(m_fits[row].fits.size()))
            return;
        if (m_fits[row].fits[place].opens)
        {
            m_game.say("press");
            if (sure("open"))
                m_game.spawnOpen();
            return;
        }
        if (m_fits[row].fits[place].off)
            return;
        std::string wanted = m_fits[row].fits[place].id;
        for (const ShownFit& one : m_fits[row].fits)
            if (wanted.empty() && one.chosen)
                wanted = one.id;                // "nothing": off with the one that is on
        m_game.say("press");
        if (!wanted.empty() && (m_fits[row].fits[place].id.empty() || !m_fits[row].fits[place].chosen))
            m_game.spawnFit(m_open, wanted);
    });
    model.BindEventCallback("spawnLock", [this](Rml::DataModelHandle, Rml::Event&, const Rml::VariantList& told) {
        m_game.say("press");
        m_game.spawnLock(!told.empty() && told[0].Get<bool>());
    });
    model.BindEventCallback("spawnCommand", [this](Rml::DataModelHandle, Rml::Event&, const Rml::VariantList& told) {
        m_game.say("press");
        m_game.spawnCommand(!told.empty() && told[0].Get<bool>());
    });
    model.BindEventCallback("spawnLook", [this](Rml::DataModelHandle, Rml::Event&, const Rml::VariantList& told) {
        m_over = told.empty() ? -1 : told[0].Get<int>();
        look();
    });
    model.BindEventCallback("spawnAnswer", [this](Rml::DataModelHandle, Rml::Event&, const Rml::VariantList& told) {
        m_game.say(!told.empty() && told[0].Get<bool>() ? "accept" : "decline");
        m_game.spawnAnswer(!told.empty() && told[0].Get<bool>());
    });
    model.BindEventCallback("spawnTalk", [this](Rml::DataModelHandle, Rml::Event&, const Rml::VariantList&) {
        m_game.say("press");            // the next ones who can be written to
        talk(!m_talks ? m_to : m_to == SpawnLine::All ? SpawnLine::Side : m_to == SpawnLine::Side && !m_now.squadless ? SpawnLine::Squad : SpawnLine::All);
    });
    model.BindEventCallback("spawnHold", [this](Rml::DataModelHandle, Rml::Event& event, const Rml::VariantList&) {
        m_fromX = event.GetParameter<float>("mouse_x", 0.0f);
        m_fromY = event.GetParameter<float>("mouse_y", 0.0f);
    });
    model.BindEventCallback("spawnTurn", [this](Rml::DataModelHandle, Rml::Event& event, const Rml::VariantList&) {
        const float x = event.GetParameter<float>("mouse_x", 0.0f), y = event.GetParameter<float>("mouse_y", 0.0f);
        const Rml::Element* const area = event.GetCurrentElement();
        const float whole = area && area->GetContext() ? static_cast<float>(std::max(1, area->GetContext()->GetDimensions().y)) : 1080.0f;
        m_view.turn = std::remainder(m_view.turn - static_cast<float>(contents().number("weapon.turns")) * (x - m_fromX) / whole, 360.0f);
        m_view.tilt = std::max(-80.0f, std::min(80.0f, m_view.tilt - static_cast<float>(contents().number("weapon.tilts")) * (y - m_fromY) / whole));
        m_fromX = x;
        m_fromY = y;
    });
    model.BindEventCallback("spawnNearer", [this](Rml::DataModelHandle, Rml::Event& event, const Rml::VariantList&) {
        const double larger = m_view.larger * std::pow(contents().number("weapon.notch"), -event.GetParameter<float>("wheel_delta_y", 0.0f));
        m_view.larger = static_cast<float>(std::max(contents().number("weapon.smallest"), std::min(contents().number("weapon.largest"), larger)));
        event.StopPropagation();
    });
    model.BindEventCallback("spawnGo", [this](Rml::DataModelHandle, Rml::Event&, const Rml::VariantList&) { go(); });
    model.BindEventCallback("spawnClose", [this](Rml::DataModelHandle, Rml::Event&, const Rml::VariantList&) {
        m_game.say("close");
        m_game.spawnDismiss();
    });
}

// At the mate whose row the pointer is on, as soon as he lives.
void Spawn::look()
{
    m_game.spawnLook(m_over >= 0 && m_over < static_cast<int>(m_now.mates.size()) && m_now.mates[m_over].alive ? m_now.mates[m_over].player : -1);
}

bool Spawn::sure(const char* what)
{
    const double now = Rml::GetSystemInterface()->GetElapsedTime();
    const bool again = m_asks == what && now < m_asksUntil;
    m_asks = again ? "" : what;
    m_asksUntil = now + contents().number("spawn.sureSeconds");
    return again;
}

void Spawn::opened()
{
    m_asks.clear();
    for (int slot = 1; slot < 10; ++slot)
        m_slotKeys[slot] = m_game.keyOf("weapon" + std::to_string(slot));
    m_keys[0] = m_game.keyOf("sayAll");
    m_keys[1] = m_game.keyOf("sayTeam");
    m_keys[2] = m_game.keyOf("saySquad");
    open(-1);
    put(m_talks, false, "spawnTalks");
    put(m_names, false, "spawnNaming");
    m_over = -1;
    look();
    if (m_near)
        m_card.comesTo(m_near = 0, 0.0, 0.0, 0.0);
}

bool Spawn::shows() { return contents().whole("spawn.weaponView") != 0 && m_game.spawnViews(); }

void Spawn::view()
{
    // The arsenal is where he turns a weapon. Here it came and went behind the list each time that this was opened or closed; a mod that wants it here says so.
    put(m_views, m_open >= 0 && shows(), "spawnViews");
    Rml::Element* const area = m_views ? m_find("spawnShow") : nullptr;
    if (!area || !area->IsVisible(true))
        return;
    const Rml::Vector2i window = area->GetContext()->GetDimensions();
    Rml::Rectanglef box = {};
    if (window.x < 1 || window.y < 1 || !Rml::ElementUtilities::GetBoundingBox(box, area, Rml::BoxArea::Border))
        return;
    m_view.slot = m_open;
    m_view.left = box.Left() / window.x;
    m_view.top = box.Top() / window.y;
    m_view.width = box.Width() / window.x;
    m_view.height = box.Height() / window.y;
    m_view.aspect = static_cast<float>(window.x) / static_cast<float>(window.y);
    m_game.spawnView(m_view);
}

void Spawn::open(int slot)
{
    if (slot < 0 || slot >= static_cast<int>(m_now.slots.size()) || m_now.slots[slot].slot != m_view.slot)
    {
        m_view = SpawnView();
        m_view.turn = 16.0f;                    // a little from before, and from above
        m_view.tilt = 8.0f;
    }
    m_open = slot < 0 || slot >= static_cast<int>(m_now.slots.size()) ? -1 : m_now.slots[slot].slot;
    fillItems();
}

void Spawn::talk(int to)
{
    if (!m_talks)
        put(m_words, Rml::String(), "spawnWords");
    m_to = to == SpawnLine::Squad && m_now.squadless ? SpawnLine::Side : to;
    open(-1);
    put(m_talks, true, "spawnTalks");
    m_typesIn("spawnWords");
}

bool Spawn::makes()
{
    if (!m_names)
        return false;
    put(m_names, false, "spawnNaming");
    m_game.say("press");
    m_game.squadNamed(m_newName);
    return true;
}

bool Spawn::sends()
{
    if (makes())
        return true;
    if (!m_talks)
        return false;
    if (m_words.find_first_not_of(' ') != Rml::String::npos)
        m_game.spawnSay(m_to, m_words);
    put(m_words, Rml::String(), "spawnWords");
    put(m_talks, false, "spawnTalks");
    return true;
}

bool Spawn::back()
{
    if (m_names)
    {
        put(m_names, false, "spawnNaming");
        return true;
    }
    if (m_talks)
    {
        put(m_talks, false, "spawnTalks");
        return true;
    }
    return false;                               // the choice of a weapon stays open below the pause
}

void Spawn::go(bool byKey)
{
    if (m_now.alive)
        return m_game.spawnClose();
    if (m_now.asked ? byKey : !m_now.place)
        return;
    m_game.say("play");
    m_game.spawnNow(!m_now.asked);
}

void Spawn::fillItems()
{
    std::vector<ShownItem> items;
    std::vector<ShownFits> fits;
    const auto opening = [this](bool opens, const std::string& why) { return !opens ? why : std::string(m_asks == "open" ? "spawn.openSure" : "spawn.open"); };
    // In the words of our pages where they have some, else as the mod says it.
    const auto worded = [this](const std::string& name, const std::string& otherwise) { const std::string text = m_text(name); return text == name ? otherwise : text; };
    for (const SpawnSlot& slot : m_now.slots)
    {
        if (slot.slot != m_open)
            continue;
        put(m_itemsOf, Rml::String(m_text(slot.kind)), "spawnItemsOf");
        for (const SpawnItem& item : slot.items)
            items.push_back({ item.name, image(item.icon), item.why.empty() ? Rml::String() : Rml::String(m_text(opening(item.opens, item.why))), item.chosen, longWord(item.name), item.opens });
    }
    for (const SpawnSlot& slot : m_now.slots)
        for (const SpawnFit& fit : slot.slot == m_open ? slot.fits : std::vector<SpawnFit>())
        {
            const Rml::String type = worded("fit." + fit.type, fit.type);
            if (fits.empty() || fits.back().type != type)
            {
                fits.push_back({ type, {} });
                fits.back().fits.push_back({ "", worded("fit.none." + fit.type, worded("fit.none", "-")), true });
            }
            fits.back().fits.push_back({ fit.id, worded("fit.is." + fit.id, fit.name) + (fit.why.empty() ? std::string() : " \xC2\xB7 " + (fit.why[0] == '\x1f' ? spoken(m_text, fit.why) : m_text(opening(fit.opens, fit.why)))), fit.chosen, !fit.why.empty(), fit.opens });
            fits.back().fits.front().chosen = fits.back().fits.front().chosen && !fit.chosen;
        }
    if (items.empty() || (items.size() < 2 && fits.empty() && !shows()))       // his other class has nothing to choose there
        m_open = -1;
    put(m_choosing, m_open >= 0, "spawnChoosing");
    if (m_open >= 0)                            // what is seen while it closes stays
    {
        put(m_items, items, "spawnItems");
        put(m_fits, fits, "spawnFits");
    }
}

// Of what is said, a line that has no room as a whole is not there: half a line says nothing.
void Spawn::trims()
{
    Rml::Element* const chat = m_find ? m_find("spawnChat") : nullptr;
    const float top = chat ? chat->GetAbsoluteOffset(Rml::BoxArea::Border).y : 0.0f;
    for (int i = 0; chat && i < chat->GetNumChildren(); ++i)
        if (Rml::Element* const line = chat->GetChild(i))
            if (line->IsClassSet("spawnLine"))
                line->SetClass("out", line->GetAbsoluteOffset(Rml::BoxArea::Border).y < top - 1.0f);
}

void Spawn::refresh(bool here)
{
    trims();
    // Often enough for whatever is written there. Who moves on the map does so by himself, with every picture: Card::follow.
    const double clock = Rml::GetSystemInterface()->GetElapsedTime();
    if (here == m_here && clock < m_next && m_next - clock < 1.0)
        return;
    m_next = clock + 0.05;
    m_here = here;
    m_now = m_game.spawnScreen();
    const SpawnScreen& now = m_now;
    m_card.show(now.card, 100);
    m_card.side(now.side);
    m_card.ready(now.ready);
    m_card.places(here ? now.places : std::vector<SpawnPlace>(), now.place, [this](int group) {
        m_game.say("press");
        m_game.spawnAt(group);
    });
    if (here)                                   // the other pages have those of their own there
    {
        std::vector<CardPerson> seen = now.people;                  // and whom his side has seen, as on the small map of the game
        seen.insert(seen.end(), now.enemies.begin(), now.enemies.end());
        seen.insert(seen.end(), now.falls.begin(), now.falls.end());
        if (now.stands)                         // he looks at this page while he is out there
        {
            seen.push_back({ now.x, now.z, std::string(), CardPerson::Himself });
            seen.back().key = "self";
            seen.back().player = CardStand::kSelf;
            seen.back().turns = true;
        }
        m_card.jammed(now.jammed);
        m_card.people(seen);
        std::vector<CardRing> air = now.air;
        for (const SpawnPlace& place : now.places)
            if (place.group == now.place)           // here he comes in: the ground on which that is, and not the flag alone; a vehicle has a mark of its own, which shines
            {
                CardRing ring;
                ring.x = place.x;
                ring.z = place.z;
                ring.metres = std::max(place.wide + 6.0, m_card.metresOf(24.0));
                ring.tone = ring.key = "here";
                if (!place.vehicle && !place.leader && place.room <= 0)         // nor is a leader ground: his mark shines as well
                    air.push_back(ring);
            }
        m_card.air(air);
    }
    const std::string own = now.side == 1 || now.side == 2 ? now.team[now.side - 1] : std::string();
    const std::string other = now.side == 1 || now.side == 2 ? now.team[2 - now.side] : std::string();
    put(m_army, own.empty() ? Rml::String() : Rml::String(m_card.teamName(own)), "spawnArmy");
    put(m_banner, now.card && now.side ? image(now.card->banner[now.side - 1]) : Rml::String("none"), "spawnBanner");
    const bool changes = !other.empty() && other != own;
    put(m_other, changes ? Rml::String(m_card.teamName(other)) : Rml::String(), "spawnOther");
    put(m_otherBanner, now.card && changes ? image(now.card->banner[2 - now.side]) : Rml::String("none"), "spawnOtherBanner");
    const auto men = [this](int count) { return count == 1 ? m_text("spawn.man") : std::to_string(count) + " " + m_text("spawn.men"); };
    if (Rml::GetSystemInterface()->GetElapsedTime() >= m_asksUntil)
        m_asks.clear();
    const bool asks = m_asks == "side";
    put(m_asksSide, asks || now.sideRefused, "spawnAsksSide");
    put(m_men, changes ? Rml::String(" \xC2\xB7 " + men(now.men[now.side - 1])) : Rml::String(), "spawnMen");
    put(m_sideText, Rml::String(m_text(asks ? "spawn.sureSide" : now.sideRefused ? "spawn.refusedSide" : "spawn.other")), "spawnSideText");
    put(m_otherMen, changes && !m_asksSide ? Rml::String(" \xC2\xB7 " + men(now.men[2 - now.side])) : Rml::String(), "spawnOtherMen");
    put(m_mayEnd, now.mayEnd, "spawnMayEnd");
    put(m_asksEnd, m_asks == "end", "spawnAsksEnd");
    put(m_endText, Rml::String(m_text(m_asksEnd ? "spawn.sureEnd" : now.down ? "spawn.end" : "spawn.die")), "spawnEndText");
    put(m_mayRoam, now.mayRoam, "spawnMayRoam");
    put(m_mayClose, now.mayClose, "spawnMayClose");
    put(m_alone, now.alone, "spawnAlone");

    std::vector<ShownClass> classes;
    for (std::size_t i = 0; i < now.classes.size(); ++i)
        classes.push_back({ now.classes[i].name, image(now.classes[i].icon), static_cast<int>(i) == now.chosen });
    put(m_classes, classes, "spawnClasses");

    std::vector<ShownSlot> slots;
    std::string always;
    for (const SpawnSlot& slot : now.slots)
    {
        ShownSlot one;
        one.kind = m_text(slot.kind);
        if (slot.slot > 0 && slot.slot < 10 && m_slotKeys[slot.slot].size() < 4)
            one.key = m_slotKeys[slot.slot];
        // One thing alone that the mod has no picture of, as a parachute: it is told in words.
        if (slot.items.size() == 1 && slot.fits.empty() && slot.items[0].icon.empty())
        {
            const std::string known = "item." + slot.items[0].id, name = m_text(known);
            always += (always.empty() ? "" : ", ") + (name == known ? slot.items[0].name : name) + (one.key.empty() ? "" : " (" + one.key + ")");
            continue;
        }
        for (const SpawnItem& item : slot.items)
            if (item.chosen)
            {
                one.name = item.name;
                one.icon = image(slot.icon.empty() ? item.icon : slot.icon);
                one.narrow = longWord(item.name);
            }
        one.worn = wornTold(m_text, slot.fits);
        for (const SpawnFit& fit : slot.fits)
            if (fit.chosen && !fit.icon.empty() && !fit.colours)        // the weapon itself shows its colours
                one.badges.push_back(image(fit.icon));
        one.opens = slot.items.size() > 1 || !slot.fits.empty();
        one.open = slot.slot == m_open;
        slots.push_back(one);
    }
    put(m_slots, slots, "spawnSlots");
    put(m_always, Rml::String(always), "spawnAlways");
    fillItems();
    view();

    const auto vehicleAt = [this](const std::string& name) {      // the server has not told which one
        std::string text = m_text("spawn.vehicle");
        return text.find('#') == std::string::npos ? text : text.replace(text.find('#'), 1, name);
    };
    // A line for each kind, and always in this order: what comes and goes most is last, or it would move a place away from below his pointer.
    static const char* const kinds[] = { "spawn.fixed", "spawn.leaders", "spawn.vehicles", "spawn.landings" };
    std::vector<ShownWheres> where(4);
    const auto landing = [this](const SpawnPlace& place) {
        std::string text = m_text("spawn.landing");
        const std::pair<const char*, std::string> parts[] = { { "#1", std::to_string(place.room) },
                                                              { "#2", std::to_string(place.left / 60) + (place.left % 60 < 10 ? ":0" : ":") + std::to_string(place.left % 60) } };
        for (const auto& part : parts)
            if (text.find(part.first) != std::string::npos)
                text.replace(text.find(part.first), 2, part.second);
        return text;
    };
    // The places of one flag, and the vehicles of one kind, are one entry: a press takes the first of them, and the next press the next one. So all of it is there without scrolling.
    std::vector<std::vector<std::size_t>> alike;
    for (std::size_t i = 0; i < now.places.size(); ++i)
    {
        const SpawnPlace& place = now.places[i];
        const auto same = [&](const std::vector<std::size_t>& all) {
            const SpawnPlace& other = now.places[all[0]];
            return !place.what.empty() && place.what == other.what && place.vehicle == other.vehicle && !place.leader && !other.leader && place.room <= 0 && other.room <= 0;
        };
        const auto found = std::find_if(alike.begin(), alike.end(), same);
        if (found == alike.end())
            alike.push_back(std::vector<std::size_t>(1, i));
        else
            found->push_back(i);
    }
    for (const std::vector<std::size_t>& all : alike)
    {
        const SpawnPlace& place = now.places[all[0]];
        const int count = static_cast<int>(all.size());
        int chosen = -1, next = -1, open = 0;
        for (int k = 0; k < count; ++k)
        {
            chosen = now.places[all[k]].group == now.place ? k : chosen;
            open += now.places[all[k]].open ? 1 : 0;
        }
        for (int k = 1; k <= count && next < 0; ++k)            // after the chosen one, and round again
        {
            const int one = ((chosen < 0 ? -1 : chosen) + k) % count;
            next = now.places[all[one]].open ? one : next;
        }
        ShownWhere one;
        const SpawnPlace& taken = now.places[all[chosen < 0 ? 0 : chosen]];
        const bool named = !place.what.empty() && place.room <= 0 && !place.leader;
        one.name = place.room > 0 ? landing(place) : named ? place.what : place.vehicle && place.icon.empty() ? vehicleAt(place.name) : place.name;
        const std::string which = count < 2 ? std::string() : chosen < 0 ? "\xC3\x97 " + std::to_string(count) : std::to_string(chosen + 1) + "/" + std::to_string(count);
        const std::string there = named && (count < 2 || chosen >= 0) ? taken.at : std::string();
        one.more = there.empty() ? which : which.empty() ? there : there + "  " + which;
        one.icon = place.vehicle ? image(place.icon) : Rml::String("none");
        one.chosen = chosen >= 0;
        one.open = open > 0;
        one.lands = place.room > 0;
        one.place = static_cast<int>(all[next < 0 ? 0 : next]);
        where[one.lands ? 3 : place.vehicle ? 2 : place.leader ? 1 : 0].places.push_back(one);
    }
    for (std::size_t i = 0; i < where.size(); ++i)
        where[i].name = m_text(kinds[i]);
    where.erase(std::remove_if(where.begin(), where.end(), [](const ShownWheres& kind) { return kind.places.empty(); }), where.end());
    put(m_where, where, "spawnWhere");

    std::vector<ShownMate> mates;
    for (const SpawnMate& mate : now.mates)
        mates.push_back({ mate.name, image(mate.icon), mate.alive, mate.leader });
    put(m_mates, mates, "spawnMates");
    if (m_over >= 0)
        look();
    std::vector<ShownSquad> squads;
    for (const SpawnSquad& squad : now.squads)
        squads.push_back({ squad.name, (squad.asks ? m_text("spawn.onRequest") + "  " : std::string()) + std::to_string(squad.members) + " / 6", squad.open && now.mayJoin });
    put(m_squads, squads, "spawnSquads");
    put(m_squadless, now.squadless, "spawnSquadless");
    put(m_mayJoin, (now.mayJoin && now.mayCreate) || !now.squadless, "spawnMayJoin");
    put(m_squadsFull, !now.mayCreate, "spawnSquadsFull");
    if (m_names && (!now.squadless || !now.mayJoin || !now.mayCreate))          // somebody has taken him along, or the last one is gone
        put(m_names, false, "spawnNaming");
    put(m_canCommand, now.canCommand, "spawnCanCommand");
    put(m_commands, now.commands, "spawnCommands");
    put(m_leads, now.leads, "spawnLeads");
    put(m_locked, now.locked, "spawnLocked");
    put(m_commander, now.commander.empty() ? Rml::String() : Rml::String(m_text("spawn.commander") + " " + now.commander), "spawnCommander");
    put(m_squad, now.squadless ? Rml::String(m_text("spawn.squads") + (now.mayJoin ? std::string() : " \xC2\xB7 " + m_text("spawn.onceAlive"))) : Rml::String(now.squad), "spawnSquad");

    std::vector<ShownSaid> lines;               // the newest first: they are stacked from below
    for (std::size_t i = now.lines.size(); i-- > 0;)
        lines.push_back({ now.lines[i].text, now.lines[i].from });
    put(m_lines, lines, "spawnLines");
    put(m_question, Rml::String(now.question), "spawnQuestion");
    put(m_toText, Rml::String(m_text(m_to == SpawnLine::All ? "spawn.toAll" : m_to == SpawnLine::Side ? "spawn.toSide" : "spawn.toSquad")), "spawnTo");
    std::string keys;
    for (int i = 0; i < (now.squadless ? 2 : 3); ++i)
        keys += m_keys[i].empty() || (m_taken && m_taken(m_keys[i])) ? "" : (keys.empty() ? "" : ", ") + m_keys[i];
    put(m_talkKeys, Rml::String(m_text("spawn.talk") + (keys.empty() ? "" : " (" + keys + ")")), "spawnTalkKeys");

    put(m_weighed, now.maxWeight > 0.0, "spawnWeighed");
    put(m_heavy, now.maxWeight > 0.0 && now.weight > now.maxWeight, "spawnHeavy");
    put(m_weight, Rml::String(kilograms(now.weight) + " / " + kilograms(now.maxWeight) + " kg"), "spawnWeight");
    put(m_weightPart, Rml::String(std::to_string(now.maxWeight > 0.0 ? std::min(100, static_cast<int>(100.0 * now.weight / now.maxWeight)) : 0) + "%"), "spawnWeightPart");

    const int seconds = static_cast<int>(std::ceil(now.wait - 0.05));
    const std::string left = seconds > 0 ? " " + m_text("spawn.in") + " " + std::to_string(seconds) + " s" : std::string();
    std::string waits = seconds > 0 && !now.alive ? m_text("spawn.readyIn") : std::string();
    if (waits.find('#') != std::string::npos)
        waits.replace(waits.find('#'), 1, std::to_string(seconds));
    put(m_waits, Rml::String(waits), "spawnWaits");
    put(m_alive, now.alive, "spawnAlive");
    put(m_asked, now.asked && !now.alive, "spawnAsked");
    put(m_ready, now.alive || now.asked || now.place != 0, "spawnReady");
    put(m_go, drawn(now.alive ? m_text(here ? "spawn.keep" : "squad.resume") : now.asked ? m_text("spawn.asked") + left : !now.place ? m_text("spawn.where")
                  : now.down ? m_text("spawn.goDown") : m_text("spawn.go") + left), "spawnGoText");
    std::string lost = now.lost ? m_text("spawn.lost") : std::string();
    if (lost.find('#') != std::string::npos)
        lost.replace(lost.find('#'), 1, now.lostName.empty() ? m_text("spawn.landings") : now.lostName);
    if (now.lost && !m_lost && here)
        m_game.say("refused");
    put(m_lost, now.lost, "spawnLost");
    put(m_hint, Rml::String(now.lost ? lost : now.alive ? m_text("spawn.next") : now.asked ? m_text("spawn.change") : now.down ? m_text("spawn.lies") : std::string()), "spawnHint");
    if (here)
        m_card.endsAbove("spawnWhere");         // which has a line or two for each kind of place
}

} // namespace modernmenu
#endif
