// [CHOSEN, not recovered] See ModernMenuSpawn.h and docs/kits.md.
#if defined(BF2_MODERN_MENU_UI)              // Menu/Modern/ModernMenu.cmake; nothing in the engine's own objects
#include "ModernMenuSpawn.h"

#include <algorithm>
#include <cmath>
#include <cstdio>

namespace modernmenu {
namespace {

bool operator==(const ShownClass& a, const ShownClass& b) { return a.name == b.name && a.icon == b.icon && a.chosen == b.chosen; }
bool operator==(const ShownSlot& a, const ShownSlot& b)
{
    return a.kind == b.kind && a.name == b.name && a.icon == b.icon && a.count == b.count && a.open == b.open;
}
bool operator==(const ShownItem& a, const ShownItem& b) { return a.name == b.name && a.icon == b.icon && a.why == b.why && a.chosen == b.chosen; }
bool operator==(const ShownWhere& a, const ShownWhere& b) { return a.name == b.name && a.chosen == b.chosen && a.open == b.open; }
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
    if (auto one = model.RegisterStruct<ShownSlot>())
    {
        one.RegisterMember("kind", &ShownSlot::kind);
        one.RegisterMember("name", &ShownSlot::name);
        one.RegisterMember("icon", &ShownSlot::icon);
        one.RegisterMember("count", &ShownSlot::count);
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
    }
    model.RegisterArray<std::vector<ShownItem>>();
    if (auto one = model.RegisterStruct<ShownWhere>())
    {
        one.RegisterMember("name", &ShownWhere::name);
        one.RegisterMember("chosen", &ShownWhere::chosen);
        one.RegisterMember("open", &ShownWhere::open);
    }
    model.RegisterArray<std::vector<ShownWhere>>();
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

    model.Bind("spawnArmy", &m_army);
    model.Bind("spawnBanner", &m_banner);
    model.Bind("spawnOther", &m_other);
    model.Bind("spawnClasses", &m_classes);
    model.Bind("spawnSlots", &m_slots);
    model.Bind("spawnItems", &m_items);
    model.Bind("spawnItemsOf", &m_itemsOf);
    model.Bind("spawnChoosing", &m_choosing);
    model.Bind("spawnWhere", &m_where);
    model.Bind("spawnSquad", &m_squad);
    model.Bind("spawnMates", &m_mates);
    model.Bind("spawnSquads", &m_squads);
    model.Bind("spawnSquadless", &m_squadless);
    model.Bind("spawnCanCommand", &m_canCommand);
    model.Bind("spawnCommands", &m_commands);
    model.Bind("spawnCommander", &m_commander);
    model.Bind("spawnGoText", &m_go);
    model.Bind("spawnHint", &m_hint);
    model.Bind("spawnReady", &m_ready);
    model.Bind("spawnAsked", &m_asked);
    model.Bind("spawnAlive", &m_alive);
    model.Bind("spawnWeighed", &m_weighed);
    model.Bind("spawnHeavy", &m_heavy);
    model.Bind("spawnWeight", &m_weight);
    model.Bind("spawnWeightPart", &m_weightPart);

    model.BindEventCallback("spawnSide", [this](Rml::DataModelHandle, Rml::Event&, const Rml::VariantList&) {
        m_game.sound("buttonPress");
        open(-1);
        m_game.spawnSide(3 - m_now.side);
    });
    model.BindEventCallback("spawnClass", [this](Rml::DataModelHandle, Rml::Event&, const Rml::VariantList& told) {
        m_game.sound("buttonPress");
        open(-1);
        m_game.spawnClass(told.empty() ? 0 : told[0].Get<int>());
    });
    model.BindEventCallback("spawnSlot", [this](Rml::DataModelHandle, Rml::Event&, const Rml::VariantList& told) {
        const int slot = told.empty() ? -1 : told[0].Get<int>();
        if (slot < 0 || slot >= static_cast<int>(m_now.slots.size()) || m_now.slots[slot].items.size() < 2)
            return;
        m_game.sound("buttonPress");
        open(m_now.slots[slot].slot == m_open ? -1 : slot);
    });
    model.BindEventCallback("spawnItem", [this](Rml::DataModelHandle, Rml::Event&, const Rml::VariantList& told) {
        const int place = told.empty() ? -1 : told[0].Get<int>();
        for (const SpawnSlot& slot : m_now.slots)
            if (slot.slot == m_open && place >= 0 && place < static_cast<int>(slot.items.size()) && slot.items[place].why.empty())
            {
                m_game.sound("buttonPress");
                m_game.spawnItem(slot.slot, slot.items[place].id);
                return;
            }
    });
    model.BindEventCallback("spawnAt", [this](Rml::DataModelHandle, Rml::Event&, const Rml::VariantList& told) {
        const int place = told.empty() ? -1 : told[0].Get<int>();
        if (place < 0 || place >= static_cast<int>(m_now.places.size()) || !m_now.places[place].open)
            return;
        m_game.sound("buttonPress");
        m_game.spawnAt(m_now.places[place].group);
    });
    model.BindEventCallback("spawnJoin", [this](Rml::DataModelHandle, Rml::Event&, const Rml::VariantList& told) {
        const int row = told.empty() ? -1 : told[0].Get<int>();         // -1: a new one, -2: out of his own
        if (row >= static_cast<int>(m_now.squads.size()) || (row >= 0 && !m_now.squads[row].open))
            return;
        m_game.sound("buttonPress");
        m_game.spawnLook(-1);
        m_game.spawnSquad(row >= 0 ? m_now.squads[row].id : row == -1 ? 0 : -1);
    });
    model.BindEventCallback("spawnCommand", [this](Rml::DataModelHandle, Rml::Event&, const Rml::VariantList& told) {
        m_game.sound("buttonPress");
        m_game.spawnCommand(!told.empty() && told[0].Get<bool>());
    });
    model.BindEventCallback("spawnLook", [this](Rml::DataModelHandle, Rml::Event&, const Rml::VariantList& told) {
        const int mate = told.empty() ? -1 : told[0].Get<int>();
        m_game.spawnLook(mate >= 0 && mate < static_cast<int>(m_now.mates.size()) && m_now.mates[mate].alive ? m_now.mates[mate].player : -1);
    });
    model.BindEventCallback("spawnGo", [this](Rml::DataModelHandle, Rml::Event&, const Rml::VariantList&) { go(); });
    model.BindEventCallback("spawnClose", [this](Rml::DataModelHandle, Rml::Event&, const Rml::VariantList&) {
        m_game.sound("buttonPress");
        m_game.spawnClose();
    });
}

void Spawn::opened()
{
    open(-1);
    m_game.spawnLook(-1);
}

void Spawn::open(int slot)
{
    m_open = slot < 0 || slot >= static_cast<int>(m_now.slots.size()) ? -1 : m_now.slots[slot].slot;
    fillItems();
}

bool Spawn::back()
{
    if (m_open < 0)
        return false;
    open(-1);
    return true;
}

void Spawn::go()
{
    if (m_now.alive)
        return m_game.spawnClose();
    if (!m_now.asked && !m_now.place)
        return;
    m_game.sound("buttonPress");
    m_game.spawnNow(!m_now.asked);
}

void Spawn::fillItems()
{
    std::vector<ShownItem> items;
    for (const SpawnSlot& slot : m_now.slots)
    {
        if (slot.slot != m_open)
            continue;
        put(m_itemsOf, Rml::String(m_text(slot.kind)), "spawnItemsOf");
        for (const SpawnItem& item : slot.items)
            items.push_back({ item.name, image(item.icon), item.why.empty() ? Rml::String() : Rml::String(m_text(item.why)), item.chosen, longWord(item.name) });
    }
    if (items.size() < 2)                       // his other class has nothing to choose there
        m_open = -1;
    put(m_choosing, m_open >= 0, "spawnChoosing");
    if (m_open >= 0)                            // what is seen while it closes stays
        put(m_items, items, "spawnItems");
}

void Spawn::refresh()
{
    m_now = m_game.spawnScreen();
    const SpawnScreen& now = m_now;
    m_card.show(now.card, 100);
    m_card.places(now.places, now.place, [this](int group) {
        m_game.sound("buttonPress");
        m_game.spawnAt(group);
    });
    const std::string own = now.side == 1 || now.side == 2 ? now.team[now.side - 1] : std::string();
    const std::string other = now.side == 1 || now.side == 2 ? now.team[2 - now.side] : std::string();
    put(m_army, own.empty() ? Rml::String() : Rml::String(m_card.teamName(own)), "spawnArmy");
    put(m_banner, now.card && now.side ? image(now.card->banner[now.side - 1]) : Rml::String("none"), "spawnBanner");
    put(m_other, other.empty() || other == own ? Rml::String() : Rml::String(m_card.teamName(other)), "spawnOther");

    std::vector<ShownClass> classes;
    for (std::size_t i = 0; i < now.classes.size(); ++i)
        classes.push_back({ now.classes[i].name, image(now.classes[i].icon), static_cast<int>(i) == now.chosen });
    put(m_classes, classes, "spawnClasses");

    std::vector<ShownSlot> slots;
    for (const SpawnSlot& slot : now.slots)
    {
        ShownSlot one;
        one.kind = m_text(slot.kind);
        for (const SpawnItem& item : slot.items)
            if (item.chosen)
            {
                one.name = item.name;
                one.icon = image(item.icon);
                one.narrow = longWord(item.name);
            }
        one.count = slot.items.size() > 1 ? std::to_string(slot.items.size()) : std::string();
        one.open = slot.slot == m_open;
        slots.push_back(one);
    }
    put(m_slots, slots, "spawnSlots");
    fillItems();

    std::vector<ShownWhere> where;
    for (const SpawnPlace& place : now.places)
        where.push_back({ place.name, place.group == now.place, place.open });
    put(m_where, where, "spawnWhere");

    std::vector<ShownMate> mates;
    for (const SpawnMate& mate : now.mates)
        mates.push_back({ mate.name, image(mate.icon), mate.alive, mate.leader });
    put(m_mates, mates, "spawnMates");
    std::vector<ShownSquad> squads;
    for (const SpawnSquad& squad : now.squads)
        squads.push_back({ squad.name, std::to_string(squad.members) + " / 6", squad.open });
    put(m_squads, squads, "spawnSquads");
    put(m_squadless, now.squadless, "spawnSquadless");
    put(m_canCommand, now.canCommand, "spawnCanCommand");
    put(m_commands, now.commands, "spawnCommands");
    put(m_commander, now.commander.empty() ? Rml::String() : Rml::String(m_text("spawn.commander") + " " + now.commander), "spawnCommander");
    put(m_squad, now.squadless ? Rml::String(m_text("spawn.squads")) : Rml::String(now.squad), "spawnSquad");

    put(m_weighed, now.maxWeight > 0.0, "spawnWeighed");
    put(m_heavy, now.maxWeight > 0.0 && now.weight > now.maxWeight, "spawnHeavy");
    put(m_weight, Rml::String(kilograms(now.weight) + " / " + kilograms(now.maxWeight) + " kg"), "spawnWeight");
    put(m_weightPart, Rml::String(std::to_string(now.maxWeight > 0.0 ? std::min(100, static_cast<int>(100.0 * now.weight / now.maxWeight)) : 0) + "%"), "spawnWeightPart");

    const int seconds = static_cast<int>(std::ceil(now.wait - 0.05));
    const std::string left = seconds > 0 ? " " + m_text("spawn.in") + " " + std::to_string(seconds) + " s" : std::string();
    put(m_alive, now.alive, "spawnAlive");
    put(m_asked, now.asked && !now.alive, "spawnAsked");
    put(m_ready, now.alive || now.asked || now.place != 0, "spawnReady");
    put(m_go, Rml::String(now.alive ? m_text("spawn.keep") : now.asked ? m_text("spawn.asked") + left : !now.place ? m_text("spawn.where") : m_text("spawn.go") + left), "spawnGoText");
    put(m_hint, Rml::String(m_text(now.alive ? "spawn.next" : now.asked ? "spawn.change" : "spawn.kept")), "spawnHint");
}

} // namespace modernmenu
#endif
