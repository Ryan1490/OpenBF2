// [CHOSEN, not recovered] See ModernMenuSpawning.h and docs/kits.md.
#include "../../Core/BuildConfig.h"

#if !DEDICATED && defined(_WIN32)

#include "ModernMenuSpawning.h"

#include "../BF2HudManager.h"
#include "../HudKitSelection.h"
#include "../../Core/Ids.h"
#include "../../Game/GameLogic/ScoreSystem/ScoreManager.h"
#include "../../Game/GameLogic/SpawnSystem/SpawnGroup.h"
#include "../../Game/GameLogic/SpawnSystem/SpawnManager.h"
#include "../../Game/GraphicsSettingsEngine.h"
#include "../../Game/IGameLogic.h"
#include "../../Game/Kits/KitEngine.h"
#include "../../Game/Objects/IControlPoint.h"
#include "../../Game/Objects/IObjectTemplate.h"
#include "../../Game/Objects/IPlayer.h"
#include "../../Game/Objects/VehicleHudCompTemplate.h"
#include "../../Game/Objects/WeaponHudCompTemplate.h"
#include "../../IO/Console/Console.h"
#include "../../Scene/Object/PlayerManager.h"

#include <algorithm>
#include <cstdlib>
#include <list>
#include <map>
#include <set>

namespace dice {
namespace hfe {

extern IGameLogic*        gameLogic;
extern hud::BF2HudManager* hudManager;
extern IBase*             spawnManager;
namespace world { extern IBase* scoreManager; }

namespace modern {
namespace spawning {

namespace {

const int  kClasses = 7;
const char kFile[] = "OpenBF2Kits.txt";         // of the profile

struct State
{
    bool shown = false, asked = false, read = false;
    std::string interfaceWas, tagsWere;
    std::map<std::string, std::string> kept;    // what he takes with him, by the name of the kit
    std::set<std::string> told;                 // the kits of this level whose choices the server has
    // The card with the owners of now, and what it was made of.
    std::shared_ptr<const modernmenu::MapCard> from, card;
    std::string owners;
} s;

std::string console(const std::string& line)
{
    std::string answer;
    const int access = io::mainConsole->getAccess();
    io::mainConsole->setAccess(3);              // renderer.* asks for more than what a player may type
    io::mainConsole->executeLine(line + "\n", answer, false, false, false, false, false);
    io::mainConsole->setAccess(access);
    std::string digits;
    for (const char letter : answer)
        if (letter >= '0' && letter <= '9')
            digits += letter;
    return digits;
}

world::IPlayer* self() { return world::playerManager ? world::playerManager->getLocalHumanPlayer() : 0; }

hud::HudKitSelection* selection() { return hudManager ? hudManager->getKitSelection() : 0; }

int sideNow()
{
    const hud::HudKitSelection* const chosen = selection();
    return chosen ? chosen->chosenTeam() : 0;
}

int classNow()
{
    const hud::HudKitSelection* const chosen = selection();
    return chosen ? chosen->chosenKit() : -1;
}

void readKept()
{
    if (s.read)
        return;
    s.read = true;
    std::string text;
    if (!graphics::profileText(kFile, text))
        return;
    std::string::size_type at = 0;
    while (at < text.size())
    {
        const std::string::size_type end = (std::min)(text.find('\n', at), text.size());
        const std::string line = text.substr(at, end - at);
        at = end + 1;
        const std::string::size_type space = line.find(' ');
        if (line.compare(0, 2, "//") != 0 && space != std::string::npos)
            s.kept[line.substr(0, space)] = kits::textOf(kits::choicesOf(line.substr(space + 1)));
    }
}

void writeKept()
{
    std::string text = "// OpenBF2: what the player takes with him, for each kit. The game writes this file.\n";
    for (const auto& one : s.kept)
        if (!one.second.empty())
            text += one.first + " " + one.second + "\n";
    graphics::keepProfileText(kFile, text);
}

// The choices of the profile, once for each kit of the level: only then does the server know them.
void tellKept(int team)
{
    for (int place = 0; place < kClasses; ++place)
    {
        const kits::Kit* const kit = kits::kitOf(team, place);
        if (!kit || !s.told.insert(kit->name).second)
            continue;
        const auto kept = s.kept.find(kit->name);
        if (kept != s.kept.end() && !kept->second.empty())
            kits::choose(team, place, kits::choicesOf(kept->second));
    }
}

std::string pictureOf(const Help& help, std::string path) { return path.empty() ? path : help.picture(path); }

// "usrif_m4_reflex" is nothing to read, but better than no name.
std::string plainName(const std::string& item)
{
    std::string name = item.substr(item.find('_') == std::string::npos ? 0 : item.find('_') + 1);
    std::replace(name.begin(), name.end(), '_', ' ');
    if (!name.empty() && name[0] >= 'a' && name[0] <= 'z')
        name[0] = static_cast<char>(name[0] - 'a' + 'A');
    return name;
}

modernmenu::SpawnItem itemOf(const kits::Offer& offer, const Help& help)
{
    static std::map<std::string, modernmenu::SpawnItem> s_known;        // the files do not change while the game runs
    const auto known = s_known.find(offer.item);
    if (known != s_known.end())
        return known->second;
    modernmenu::SpawnItem item;
    item.id = offer.item;
    world::IObjectTemplate* const one = const_cast<world::IObjectTemplate*>(kits::templateOf(offer.item));
    world::WeaponHudCompTemplate* const hud = one ? static_cast<world::WeaponHudCompTemplate*>(one->queryComponent(world::IID_IWeaponHudCompTemplate)) : 0;
    if (hud)
    {
        item.name = help.text(hud->getHudName(), std::string());
        item.icon = pictureOf(help, hud->getWeaponIcon());
        if (item.icon.empty())
            item.icon = pictureOf(help, hud->getSelectIcon());
    }
    if (item.name.empty())
        item.name = plainName(offer.item);
    return s_known[offer.item] = item;
}

std::string kindOf(const kits::File* file, int slot)
{
    if (file)
    {
        const auto kind = file->kinds.find(slot);
        if (kind != file->kinds.end())
            return "slot." + kind->second;
    }
    return "slot." + std::to_string(slot);
}

void fillKit(modernmenu::SpawnScreen& screen, const Help& help)
{
    const int team = sideNow(), place = classNow();
    const kits::Kit* const own = kits::kitOf(team, place);
    if (!own)
        return;
    const kits::File* const file = kits::fileOf(team, place);
    const std::vector<kits::Offer> offers = kits::offersFor(team, place);
    const std::vector<kits::Choice> chosen = kits::chosen(team, place);
    world::IPlayer* const player = self();
    screen.maxWeight = file ? file->maxWeight : 0.0;
    for (int slot = kits::kFirstSlot; slot <= kits::kLastSlot; ++slot)
    {
        modernmenu::SpawnSlot one;
        one.slot = slot;
        one.kind = kindOf(file, slot);
        std::string wanted;
        for (const kits::Choice& choice : chosen)
            if (choice.slot == slot)
                wanted = choice.item;
        bool found = false;
        for (const kits::Offer& offer : offers)
        {
            if (offer.slot != slot)
                continue;
            modernmenu::SpawnItem item = itemOf(offer, help);
            item.weight = offer.weight;
            item.chosen = !found && !wanted.empty() && offer.item == wanted;
            if (offer.level > 0 && player && !player->isUnlocked(offer.place, team, offer.level))
            {
                item.why = "spawn.locked";
                item.chosen = false;
            }
            found = found || item.chosen;
            one.items.push_back(item);
        }
        if (one.items.empty())
            continue;
        if (!found)
            one.items[0].chosen = true;         // its own
        for (const modernmenu::SpawnItem& item : one.items)
            if (item.chosen)
                screen.weight += item.weight;
        screen.slots.push_back(one);
    }
    if (screen.maxWeight <= 0.0)
        return;
    for (modernmenu::SpawnSlot& slot : screen.slots)
    {
        double now = 0.0;
        for (const modernmenu::SpawnItem& item : slot.items)
            now += item.chosen ? item.weight : 0.0;
        for (modernmenu::SpawnItem& item : slot.items)
            if (item.why.empty() && !item.chosen && item.weight > now && screen.weight - now + item.weight > screen.maxWeight)
                item.why = "spawn.heavy";
    }
}

// The card of the level under what has become of its flags. Another one only when something has changed.
std::shared_ptr<const modernmenu::MapCard> cardNow(const std::shared_ptr<const modernmenu::MapCard>& card, const Help& help)
{
    if (!card || !gameLogic)
        return card;
    std::map<int, int> owners;
    if (const std::map<unsigned int, world::IObject*>* const points = gameLogic->getControlPointMap())
        for (const auto& one : *points)
            if (world::IControlPoint* const point = one.second ? static_cast<world::IControlPoint*>(one.second->queryInterface(world::IID_IControlPoint)) : 0)
                owners[static_cast<int>(one.first)] = point->getTeam();
    int tickets[2] = { -1, -1 };
    if (world::IScoreManager* const score = static_cast<world::IScoreManager*>(world::scoreManager))
        for (int team = 1; team <= 2; ++team)
            if (score->getTeamScore(team))
                tickets[team - 1] = static_cast<int>(score->getTeamScore(team)->m_tickets);
    std::string key = std::to_string(tickets[0]) + "/" + std::to_string(tickets[1]);
    for (const auto& one : owners)
        key += ":" + std::to_string(one.first) + "=" + std::to_string(one.second);
    if (s.card && s.from == card && key == s.owners)
        return s.card;
    const std::shared_ptr<modernmenu::MapCard> now(new modernmenu::MapCard(*card));
    for (modernmenu::CardFlag& flag : now->flags)
    {
        const auto owner = owners.find(flag.told.id);
        if (owner == owners.end())
            continue;
        flag.team = owner->second == 1 || owner->second == 2 ? owner->second : 0;
        flag.icon = help.picture("Ingame/Flags/Icons/Minimap/" + (flag.team ? now->team[flag.team - 1] : std::string("Neutral"))
                                 + (flag.base && flag.team ? "/miniMap_CPBase" : "/miniMap_CP"));
    }
    for (int t = 0; t < 2; ++t)
        if (tickets[t] >= 0)
            now->tickets[t] = tickets[t];
    s.from = card;
    s.owners = key;
    return s.card = now;
}

void fillPlaces(modernmenu::SpawnScreen& screen)
{
    SpawnManager* const manager = static_cast<SpawnManager*>(spawnManager);
    world::IPlayer* const player = self();
    if (!manager || !player)
        return;
    const std::list<int> groups = manager->getGroupsForPlayer(player);
    for (const int id : groups)
    {
        ISpawnGroup* const group = manager->getSpawnGroup(id);
        if (!group)
            continue;
        modernmenu::SpawnPlace place;
        place.group = id;
        place.open = group->getActive(false);
        place.x = group->getPos().x;
        place.z = group->getPos().z;
        place.leader = group->getSquad() != 0;
        if (screen.card && !place.leader)
            for (const modernmenu::CardFlag& flag : screen.card->flags)
                if (flag.told.id == static_cast<int>(group->getControlPointId()))
                    place.name = flag.name;
        if (place.leader && world::playerManager)
            for (world::IPlayer* const mate : world::playerManager->getPlayersInSquad(player->getTeam(), group->getSquad()))
                if (mate && mate->getIsSquadLeader())
                    place.name = mate->getName();
        if (place.name.empty())
            place.name = "#" + std::to_string(id);
        screen.places.push_back(place);
    }
    const hud::HudKitSelection* const chosen = selection();
    const int wanted = chosen ? chosen->chosenSpawnGroup() : 0;
    for (const modernmenu::SpawnPlace& place : screen.places)
        if (place.group == wanted && place.open)
            screen.place = wanted;
}

void fillSquad(modernmenu::SpawnScreen& screen, const Help& help)
{
    world::IPlayer* const player = self();
    if (!player || !player->getSquadId() || !world::playerManager)
        return;
    for (world::IPlayer* const mate : world::playerManager->getPlayersInSquad(player->getTeam(), player->getSquadId()))
    {
        if (!mate || mate == player)
            continue;
        modernmenu::SpawnMate one;
        one.player = mate->getId();
        one.name = mate->getName();
        one.alive = mate->getIsAlive();
        one.leader = mate->getIsSquadLeader();
        world::IObjectTemplate* const kit = gameLogic->getKitTemplate(mate->getTeam(), mate->getKit());
        if (world::VehicleHudCompTemplate* const hud = kit ? static_cast<world::VehicleHudCompTemplate*>(kit->queryComponent(world::IID_IVehicleHudCompTemplate)) : 0)
            one.icon = pictureOf(help, *static_cast<std::string*>(hud->getVehicleIcon(0)));
        screen.mates.push_back(one);
    }
    screen.squad = help.text("HUD_TEXT_MENU_SQUAD", "Squad") + " " + std::to_string(player->getSquadId());
}

void show(bool on)
{
    if (on == s.shown)
        return;
    s.shown = on;
    if (!io::mainConsole)
        return;
    if (on)
    {
        s.interfaceWas = console("renderer.drawHud");
        s.tagsWere = console("renderer.drawNametags");
        console("renderer.drawHud 0");
        console("renderer.drawNametags 0");
        return;
    }
    console("renderer.drawHud " + (s.interfaceWas.empty() ? std::string("1") : s.interfaceWas));
    console("renderer.drawNametags " + (s.tagsWere.empty() ? std::string("1") : s.tagsWere));
}

} // anonymous namespace

bool frame(bool wanted)
{
    world::IPlayer* const player = self();
    if (!wanted || !player || !hudManager || !gameLogic || !selection())
    {
        if (!player || !hudManager)
        {
            s.asked = false;
            s.told.clear();                     // the next level
            s.from.reset();
            s.card.reset();
        }
        show(false);
        return false;
    }
    if (player->getIsAlive() || hudManager->getMode() == 11)
        s.asked = false;                        // he is in, or the round is over
    show(hudManager->getMode() == 1 || (s.asked && !player->getIsAlive() && hudManager->getMode() == 0));
    return s.shown;
}

bool shown() { return s.shown; }

void stop() { show(false); }

modernmenu::SpawnScreen screen(const std::shared_ptr<const modernmenu::MapCard>& card, const Help& help)
{
    modernmenu::SpawnScreen now;
    world::IPlayer* const player = self();
    if (!player || !selection() || !gameLogic)
        return now;
    readKept();
    now.side = sideNow();
    if (now.side)
        tellKept(now.side);
    for (int team = 1; team <= 2; ++team)
        now.team[team - 1] = gameLogic->getTeamName(team);
    for (int place = 0; place < kClasses; ++place)
    {
        world::IObjectTemplate* const kit = now.side ? gameLogic->getKitTemplate(now.side, place) : 0;
        world::VehicleHudCompTemplate* const hud = kit ? static_cast<world::VehicleHudCompTemplate*>(kit->queryComponent(world::IID_IVehicleHudCompTemplate)) : 0;
        modernmenu::SpawnClass one;
        if (hud)
        {
            one.name = help.text(hud->getHudSid(), plainName(kit->getName()));
            one.icon = pictureOf(help, *static_cast<std::string*>(hud->getVehicleIcon(0)));
        }
        else if (kit)
            one.name = plainName(kit->getName());
        now.classes.push_back(one);             // an empty one keeps its number
    }
    now.chosen = classNow();
    now.card = cardNow(card, help);
    fillKit(now, help);
    fillPlaces(now);
    fillSquad(now, help);
    now.alive = player->getIsAlive();
    now.asked = s.asked;
    now.wait = now.alive ? 0.0 : (std::max)(0.0f, player->getTimeToSpawn());
    return now;
}

void side(int team)
{
    if (selection() && (team == 1 || team == 2))
        selection()->selectTeam(team);
}

void kit(int place)
{
    if (selection() && kits::kitOf(sideNow(), place))
        selection()->selectKit(place);
}

void item(int slot, const std::string& name)
{
    const int team = sideNow(), place = classNow();
    const kits::Kit* const own = kits::kitOf(team, place);
    if (!own)
        return;
    std::vector<kits::Choice> choices;
    for (const kits::Choice& choice : kits::chosen(team, place))
        if (choice.slot != slot)
            choices.push_back(choice);
    bool standard = true;
    for (const kits::Offer& offer : kits::offersFor(team, place))
        if (offer.slot == slot && offer.item == name)
            standard = offer.own;
    if (!standard)
    {
        const kits::Choice one = { slot, name };
        choices.push_back(one);
    }
    std::sort(choices.begin(), choices.end(), [](const kits::Choice& a, const kits::Choice& b) { return a.slot < b.slot; });
    kits::choose(team, place, choices);
    s.kept[own->name] = kits::textOf(choices);
    writeKept();
}

void at(int group)
{
    if (!selection())
        return;
    selection()->setSpawnGroup(group);
    if (s.asked && gameLogic && self())
        gameLogic->selectSpawnGroup(self(), group);
}

void now(bool wants)
{
    if (!hudManager || !gameLogic || !self())
        return;
    s.asked = wants;
    if (wants)
        hudManager->setDone(true);              // the kit and the place go to the server; the HUD leaves its own screen
    else
    {
        gameLogic->selectSpawnGroup(self(), 0);
        hudManager->setDone(false);
        hudManager->setMode(1, true);
    }
}

void close()
{
    if (hudManager)
        hudManager->setDone(true);
}

} // namespace spawning
} // namespace modern
} // namespace hfe
} // namespace dice

#endif // !DEDICATED && _WIN32
