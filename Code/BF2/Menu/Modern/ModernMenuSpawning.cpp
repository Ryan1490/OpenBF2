// [CHOSEN, not recovered] See ModernMenuSpawning.h and docs/kits.md.
#include "../../Core/BuildConfig.h"

#if !DEDICATED && defined(_WIN32)

#include "ModernMenuSpawning.h"

#include "../BF2HudManager.h"
#include "../HudKitSelection.h"
#include "../HudQuestionManager.h"
#include "../HudSquad.h"
#include "../../Core/Ids.h"
#include "../../Core/System.h"
#include "../../Game/GameLogic/ScoreSystem/ScoreManager.h"
#include "../../Game/GameLogic/SpawnSystem/SpawnGroup.h"
#include "../../Game/GameLogic/SpawnSystem/SpawnManager.h"
#include "../../Game/GameLogic/SquadManager/ISquadInfo.h"
#include "../../Game/GameLogic/SquadManager/ISquadManager.h"
#include "../../Game/GraphicsSettingsEngine.h"
#include "../../Game/IGameLogic.h"
#include "../../Game/Kits/KitEngine.h"
#include "../../Game/Kits/WeaponVariants.h"
#include "../../Game/Kits/SpawnCamera.h"
#include "../../Game/Kits/WeaponShow.h"
#include "../../Game/Pages/PagesEngine.h"
#include "../../Game/Objects/IControlPoint.h"
#include "../../Game/Objects/IObjectTemplate.h"
#include "../../Game/Objects/IPlayer.h"
#include "../../Game/Objects/VehicleHudCompTemplate.h"
#include "../../Game/Objects/WeaponHudCompTemplate.h"
#include "../../IO/Console/Console.h"
#include "../../Scene/Object/PlayerManager.h"
#include "../../Scene/Object/PlayerScoreData.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdlib>
#include <deque>
#include <list>
#include <map>
#include <set>

namespace dice {
namespace hfe {

extern IGameLogic*        gameLogic;
extern hud::BF2HudManager* hudManager;
extern IBase*             spawnManager;
extern IBase*             squadManager;
namespace world { extern IBase* scoreManager; }

namespace modern {
namespace spawning {

namespace {

const int  kClasses = 7;
const char kFile[] = "OpenBF2Kits.txt";         // of the profile
const char kUnlocks[] = "#unlocks";             // after the name of a kit there: what he takes where nothing is exchanged
const std::size_t kLinesKept = 40, kLinesShown = 7;

struct State
{
    bool shown = false, asked = false, read = false;
    bool hidden = false;                        // the HUD and the names over the soldiers
    int  mate = -1;                             // whose shoulder is looked over
    modernmenu::SpawnView view;                 // of the thing that he turns; its slot is -1 once it has been shown
    int  last = 0;                              // the place that he had
    std::string interfaceWas, tagsWere;
    std::map<std::string, std::string> kept;    // what he takes with him, by the name of the kit
    std::set<std::string> told;                 // the kits of this level whose choices the server has
    std::set<std::string> levelled;             // those whose unlocks have been asked for as he had them the last time
    struct Heard { std::string text; int from; double at; };
    std::deque<Heard> heard;                    // the last lines of the chat of the HUD
    Heard question = { std::string(), 0, 0.0 }; // the first line of what it asks him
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
        if (!kit || (kits::asTheMod(team, place) && !kits::accessories()) || !s.told.insert(kit->name).second)
            continue;
        const auto kept = s.kept.find(kit->name);
        if (kept != s.kept.end() && !kept->second.empty())
            kits::choose(team, place, kits::choicesOf(kept->second));
    }
}

// The mod's own way: one level for the kit. Known to every server, and to those who see him.
int levelOf(int team, int place) { return self() ? (std::max)(0, self()->getChosenUnlockLevel(place, team)) : 0; }

void setLevel(int team, int place, int level)
{
    if (!self() || !gameLogic || levelOf(team, place) == level)
        return;
    self()->setChosenUnlockLevel(place, team, level);
    if (place == classNow())
        gameLogic->selectKitAndUnlockLevel(self(), place, level);       // as HudKitSelection::cycleUnlock
}

// As the last time, once the server has said what he has unlocked.
void levelKept(int team, int place, const std::string& name, const std::vector<kits::Offer>& offers)
{
    if (s.levelled.count(name))
        return;
    int level = 0;
    const auto kept = s.kept.find(name);
    if (kept != s.kept.end())
        for (const kits::Choice& choice : kits::choicesOf(kept->second))
            for (const kits::Offer& offer : offers)
                if (offer.slot == choice.slot && offer.item == choice.item)
                    level = (std::max)(level, offer.level);
    if (level > 0 && !self()->isUnlocked(place, team, level))
        return;
    s.levelled.insert(name);
    if (level > 0)
        setLevel(team, place, level);
}

std::string pictureOf(const Help& help, std::string path) { return path.empty() ? path : help.picture(path); }

std::string fileName(std::string path)
{
    path.erase(0, path.find_last_of("/\\") == std::string::npos ? 0 : path.find_last_of("/\\") + 1);
    path.resize((std::min)(path.size(), path.rfind('.')));
    std::transform(path.begin(), path.end(), path.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return path;
}

// The picture of the kits, or the one of the HUD when a weapon is chosen. Where they show different things the first is only filled in: the pistol
// of the original game has that of a machine gun there.
std::string iconOf(const Help& help, const std::string& ofKits, const std::string& ofHud)
{
    const bool same = fileName(ofKits) == fileName(ofHud);
    const std::string icon = pictureOf(help, same || ofHud.empty() ? ofKits : ofHud);
    return icon.empty() ? pictureOf(help, same || ofHud.empty() ? ofHud : ofKits) : icon;
}

// "usrif_m4_reflex" is nothing to read, but better than no name.
std::string plainName(const std::string& item)
{
    std::string name = item.substr(item.find('_') == std::string::npos ? 0 : item.find('_') + 1);
    std::replace(name.begin(), name.end(), '_', ' ');
    for (std::size_t i = 1; i < name.size(); ++i)           // "ParachuteLauncher"
        if (name[i] >= 'A' && name[i] <= 'Z' && name[i - 1] >= 'a' && name[i - 1] <= 'z')
            name.insert(i++, 1, ' ');
    if (!name.empty() && name[0] >= 'a' && name[0] <= 'z')
        name[0] = static_cast<char>(name[0] - 'a' + 'A');
    return name;
}

// What a mod has written there in place of a key of the game's texts: "scar-h" is SCAR-H, "claymore" is Claymore.
std::string asWritten(std::string name)
{
    const bool key = name.find('_') != std::string::npos;
    if (name.empty() || key)
        return std::string();
    const bool model = name.find_first_of("0123456789-") != std::string::npos && name.size() < 12;
    for (std::size_t i = 0; i < (model ? name.size() : 1); ++i)
        if (name[i] >= 'a' && name[i] <= 'z')
            name[i] = static_cast<char>(name[i] - 'a' + 'A');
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
        item.name = help.text(hud->getHudName(), asWritten(hud->getHudName()));
        if (item.name == "Killed" || item.name == "killed")         // the word of the messages about the dead: it has no other
            item.name.clear();
        item.icon = iconOf(help, hud->getWeaponIcon(), hud->getSelectIcon());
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

// What the mod offers for this weapon, and what of it he has chosen.
std::vector<modernmenu::SpawnFit> fitsOf(const std::string& weapon, int slot, const std::vector<kits::Choice>& choices)
{
    std::vector<modernmenu::SpawnFit> fits;
    std::vector<std::string> on;
    for (const kits::Choice& choice : choices)
        if (choice.slot == slot && choice.item == weapon)
            on = kits::chosen(kits::rack(), weapon, choice.with);
    on = kits::worn(kits::rack(), weapon, on);
    for (const kits::Accessory* const accessory : kits::accessoriesFor(weapon))
    {
        modernmenu::SpawnFit one;
        one.id = accessory->name;
        one.name = accessory->title;
        one.icon = accessory->icon;
        one.type = accessory->type;
        one.chosen = std::find(on.begin(), on.end(), accessory->name) != on.end();
        std::size_t at = fits.size();
        while (at > 0 && fits[at - 1].type != one.type)
            --at;
        fits.insert(fits.begin() + (at > 0 ? at : fits.size()), one);
    }
    return fits;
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
    const bool ofTheMod = kits::asTheMod(team, place);
    if (ofTheMod && player)
        levelKept(team, place, own->name + kUnlocks, offers);
    else if (player)
        setLevel(team, place, 0);               // each thing is asked for by itself, and takes the place of what the mod has there
    screen.maxWeight = file && pages::feature("weight") ? file->maxWeight : 0.0;
    for (int slot = kits::kFirstSlot; slot <= kits::kLastSlot; ++slot)
    {
        modernmenu::SpawnSlot one;
        one.slot = slot;
        one.kind = kindOf(file, slot);
        std::string wanted;
        if (ofTheMod)
            wanted = kits::standing(offers, slot, levelOf(team, place));
        for (const kits::Choice& choice : chosen)
            if (choice.slot == slot && !ofTheMod)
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
                one.fits = fitsOf(item.id, slot, chosen);
        for (const modernmenu::SpawnItem& item : one.items)
            if (item.chosen)
                screen.weight += item.weight;
        screen.slots.push_back(one);
    }
    // What comes with an accessory has the place that its own files give it: there is no choice there as long as that one is on.
    std::vector<std::string> with;
    for (const modernmenu::SpawnSlot& slot : screen.slots)
        for (const modernmenu::SpawnFit& fit : slot.fits)
            if (fit.chosen)
                with.push_back(fit.id);
    for (const std::string& name : kits::weaponsWith(kits::rack(), with))
    {
        const world::IObjectTemplate* const thing = kits::templateOf(name);
        const int slot = kits::slotOf(thing);
        if (slot < kits::kFirstSlot || slot > kits::kLastSlot)
            continue;
        const kits::Offer offer = { thing->getName(), slot, 0, place, 0, 0, 0.0, true };
        modernmenu::SpawnSlot brought;
        brought.slot = slot;
        brought.kind = kindOf(file, slot);
        brought.items.push_back(itemOf(offer, help));
        brought.items[0].chosen = true;
        std::size_t at = 0;
        while (at < screen.slots.size() && screen.slots[at].slot < slot)
            ++at;
        if (at < screen.slots.size() && screen.slots[at].slot == slot)
            screen.slots[at] = brought;
        else
            screen.slots.insert(screen.slots.begin() + at, brought);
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
                    place.name = modernmenu::shortName(flag.name);
        if (place.leader && world::playerManager)
            for (world::IPlayer* const mate : world::playerManager->getPlayersInSquad(player->getTeam(), group->getSquad()))
                if (mate && mate->getIsSquadLeader())
                    place.name = mate->getName();
        if (screen.card && place.name.empty())      // the points of some levels do not say which flag they belong to
        {
            double nearest = 1.0e9;
            for (const modernmenu::CardFlag& flag : screen.card->flags)
            {
                const double x = flag.told.x - place.x, z = flag.told.z - place.z, far = std::sqrt(x * x + z * z);
                if (far >= nearest)
                    continue;
                nearest = far;
                place.name = modernmenu::shortName(flag.name) + (far < 200.0 ? std::string() : ", " + std::to_string(static_cast<int>(far / 50.0 + 0.5) * 50) + " m");
            }
        }
        if (place.name.empty())
            place.name = "#" + std::to_string(id);
        screen.places.push_back(place);
    }
    // several around one flag
    std::map<std::string, int> alike, nth;
    for (const modernmenu::SpawnPlace& place : screen.places)
        ++alike[place.name];
    for (modernmenu::SpawnPlace& place : screen.places)
        if (alike[place.name] > 1)
        {
            const int number = ++nth[place.name];
            place.name += " " + std::to_string(number);
        }
    const hud::HudKitSelection* const chosen = selection();
    const int wanted = chosen ? chosen->chosenSpawnGroup() : 0;
    for (const modernmenu::SpawnPlace& place : screen.places)
        if (place.group == wanted && place.open)
            screen.place = wanted;
    if (screen.place)
    {
        s.last = screen.place;
        return;
    }
    // None yet, or it has been lost: where he was last, or else the first one that is not his leader.
    for (int turn = 0; turn < 3 && !screen.place; ++turn)
        for (const modernmenu::SpawnPlace& place : screen.places)
            if (!screen.place && place.open && (turn == 0 ? place.group == s.last : turn == 2 || !place.leader))
                screen.place = place.group;
    if (screen.place)
        at(screen.place);
}

const int kSquads = 9, kSquadSize = 6;

void fillSquad(modernmenu::SpawnScreen& screen, const Help& help)
{
    world::IPlayer* const player = self();
    if (!player || !world::playerManager)
        return;
    ISquadManager* const squads = static_cast<ISquadManager*>(squadManager);
    const int chief = squads ? squads->getCommander(player->getTeam()) : -1;
    world::IPlayer* const commander = chief >= 0 ? world::playerManager->getPlayerFromId(chief) : 0;
    screen.commands = player->getIsCommander();
    screen.canCommand = squads && !commander && !screen.commands;
    if (commander && commander != player && commander->getTeam() == player->getTeam())
        screen.commander = commander->getName();
    if (!player->getSquadId())
    {
        screen.squadless = squads && !player->getIsCommander();
        // SquadManager::addToSquad refuses the others without a word.
        screen.mayJoin = player->getIsAlive() ? !player->getIsManDown() : !player->getScoreData() || player->getScoreData()->m_field10 <= 0;
        screen.mayCreate = hudManager->findEmptySquad(player->getTeam()) > 0;
        for (int id = 1; screen.squadless && id <= kSquads; ++id)
        {
            modernmenu::SpawnSquad one;
            one.id = id;
            one.members = world::playerManager->getNrOfPlayersInSquad(player->getTeam(), id);
            ISquadInfo* const info = one.members > 0 ? squads->getSquadInfo(player->getTeam(), id) : 0;
            if (!info)
                continue;
            one.name = std::to_string(id) + "  " + info->getSquadName();
            one.open = one.members < kSquadSize;
            one.asks = info->getIsPrivate();
            screen.squads.push_back(one);
        }
        return;
    }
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
    ISquadInfo* const own = squads ? squads->getSquadInfo(player->getTeam(), player->getSquadId()) : 0;
    screen.leads = own && player->getIsSquadLeader();
    screen.locked = own && own->getIsPrivate();
    screen.squad = help.text("HUD_TEXT_MENU_SQUAD", "Squad") + " " + std::to_string(player->getSquadId()) + (own ? "  " + own->getSquadName() : std::string());
}

// In UTF-8, without what the game writes among the words: "\xA7" and a digit change the colour.
std::string plain(const std::wstring& text)
{
    std::string told;
    for (std::size_t i = 0; i < text.size(); ++i)
    {
        const unsigned int letter = static_cast<unsigned int>(text[i]);
        if (letter == 0xA7)
            ++i;
        else if (letter >= 0x800)
        {
            told += static_cast<char>(0xE0 | (letter >> 12 & 0x0F));
            told += static_cast<char>(0x80 | (letter >> 6 & 0x3F));
            told += static_cast<char>(0x80 | (letter & 0x3F));
        }
        else if (letter >= 0x80)
        {
            told += static_cast<char>(0xC0 | letter >> 6);
            told += static_cast<char>(0x80 | (letter & 0x3F));
        }
        else if (letter >= ' ')
            told += static_cast<char>(letter);
    }
    return told;
}

// The HUD goes with the page, and comes back once the view is in the soldier.
void show(bool on)
{
    s.shown = on;
    const bool hide = on || (s.hidden && spawncamera::outside());
    if (hide == s.hidden || !io::mainConsole)
        return;
    s.hidden = hide;
    if (hide)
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

static bool wants(const char* setting, const char* value)
{
    const int index = graphics::settingNamed(setting);
    return index >= 0 && graphics::value(index) == value;
}

// What the game is seen from while the page is there, and after it.
static void tellCamera()
{
    spawncamera::Wish wish;
    wish.on = s.shown;
    wish.group = selection() && pages::feature("placeView") ? selection()->chosenSpawnGroup() : 0;
    wish.mate = s.shown && kits::squadView() ? s.mate : -1;
    wish.enters = !wants("spawn.enters", "0") && pages::feature("flyIn");
    wish.still = wants("style.still", "1");
    spawncamera::wish(wish);
}

// What he has in one place of the kit now, with what is on it.
static kits::Choice standsIn(int team, int place, int slot, const std::vector<kits::Offer>& offers)
{
    kits::Choice here = { slot, std::string(), std::vector<std::string>() };
    for (const kits::Choice& choice : kits::chosen(team, place))
        if (choice.slot == slot)
            here = choice;
    const std::string standing = kits::standing(offers, slot, kits::asTheMod(team, place) ? levelOf(team, place) : 0);
    if (here.item.empty() || (kits::asTheMod(team, place) && here.item != standing))
    {
        here.item = standing;
        here.with.clear();
    }
    return here;
}

bool views()
{
    world::IPlayer* const player = self();
    return s.shown && player && !player->getIsAlive() && !wants("spawn.view", "0") && pages::feature("weaponView");
}

void view(const modernmenu::SpawnView& view) { s.view = view; }

static void tellShow()
{
    const world::IObjectTemplate* thing = 0;
    if (s.view.slot >= 0 && views() && kits::kitOf(sideNow(), classNow()))
    {
        const kits::Choice here = standsIn(sideNow(), classNow(), s.view.slot, kits::offersFor(sideNow(), classNow()));
        thing = here.item.empty() || here.with.empty() ? 0 : kits::variantOf(here.item, here.with);
        thing = thing || here.item.empty() ? thing : kits::templateOf(here.item);
    }
    const kits::Region region = { s.view.left, s.view.top, s.view.width, s.view.height };
    kits::Turned turned = { s.view.turn, s.view.tilt, s.view.larger };
    if (thing && g_system && !wants("style.still", "1"))
        turned.turn += 7.0f * static_cast<float>(std::sin(0.55 * g_system->getWallClockTime()));       // it lives
    kits::weaponshow::show(thing, region, turned, s.view.aspect);
    s.view.slot = -1;
}

const int kScoresMode = 9;                      // of BF2HudManager, which goes back to the one before once the key is up

static bool frameOf(bool wanted, bool scores)
{
    world::IPlayer* const player = self();
    if (!wanted || !player || !hudManager || !gameLogic || !selection())
    {
        if (!player || !hudManager)
        {
            s.asked = false;
            s.told.clear();                     // the next level
            s.levelled.clear();
            s.heard.clear();
            s.question.text.clear();
            s.from.reset();
            s.card.reset();
            s.mate = -1;
            s.last = 0;
            spawncamera::levelEnds();
        }
        show(false);
        return false;
    }
    if (player->getIsAlive() || hudManager->getMode() == 11)
        s.asked = false;                        // he is in, or the round is over
    if (scores && (hudManager->getMode() == 1 || s.asked))
        hudManager->setMode(kScoresMode, true);
    show(hudManager->getMode() == 1 || (s.asked && !player->getIsAlive() && hudManager->getMode() == 0));
    return s.shown;
}

bool frame(bool wanted, bool scores)
{
    const bool there = frameOf(wanted, scores);
    if (!there)
        s.mate = -1;
    kits::look(there ? s.mate : -1);
    tellShow();
    tellCamera();
    return there;
}

bool shown() { return s.shown; }

void heard(const std::wstring& text, world::IPlayer* player, bool squad)
{
    world::IPlayer* const me = self();
    State::Heard one;
    one.text = plain(text);
    one.from = !player ? modernmenu::SpawnLine::Match : squad ? modernmenu::SpawnLine::Squad
             : me && player->getTeam() != me->getTeam() ? modernmenu::SpawnLine::Enemy : modernmenu::SpawnLine::Side;
    one.at = g_system ? g_system->getWallClockTime() : 0.0;
    // A commander has a chat of his own, which is told the same.
    if (one.text.empty() || (!s.heard.empty() && s.heard.back().text == one.text && one.at - s.heard.back().at < 0.1))
        return;
    s.heard.push_back(one);
    if (s.heard.size() > kLinesKept)
        s.heard.pop_front();
}

void asked(const std::wstring& text)
{
    const double now = g_system ? g_system->getWallClockTime() : 0.0;
    if (now - s.question.at > 0.5 || now < s.question.at)       // not its second line
        s.question.text = plain(text);
    s.question.at = now;
}

void answer(bool yes)
{
    if (hudManager && hudManager->getQuestionManager())
        hudManager->getQuestionManager()->reply(yes);
}

void say(int to, const std::string& text)
{
    if (!hudManager || !self() || text.empty())
        return;
    if (to == modernmenu::SpawnLine::All)
        hudManager->sendSayAllText(text);
    else if (to == modernmenu::SpawnLine::Squad && self()->getSquadId())
        hudManager->sendSaySquadText(text);
    else
        hudManager->sendSayTeamText(text);      // out of his squad while he wrote: not to everybody
}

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
    for (std::size_t i = s.heard.size() > kLinesShown ? s.heard.size() - kLinesShown : 0; i < s.heard.size(); ++i)
    {
        modernmenu::SpawnLine line;
        line.text = s.heard[i].text;
        line.from = s.heard[i].from;
        now.lines.push_back(line);
    }
    if (hudManager && hudManager->getQuestionManager() && hudManager->getQuestionManager()->selectQuestion())
        now.question = s.question.text;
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
    std::vector<std::string> with;              // what was on the weapon before goes on the next one, where it fits
    for (const kits::Choice& choice : kits::chosen(team, place))
        if (choice.slot == slot)
            with = choice.with;
    if (kits::accessories())
        with = kits::chosen(kits::rack(), name, with);
    if (kits::asTheMod(team, place))
    {
        const std::vector<kits::Offer> offers = kits::offersFor(team, place);
        const int level = kits::levelFor(offers, slot, name, levelOf(team, place));
        if (level > 0 && !(self() && self()->isUnlocked(place, team, level)))
            return;
        setLevel(team, place, level);
        for (const kits::Offer& offer : offers)
            if (offer.level > 0 && kits::standing(offers, offer.slot, level) == offer.item)
            {
                const kits::Choice one = { offer.slot, offer.item };
                choices.push_back(one);
            }
        s.kept[own->name + kUnlocks] = kits::textOf(choices);
        choices.clear();
        for (const kits::Choice& choice : kits::chosen(team, place))
            if (choice.slot != slot && !choice.with.empty())
                choices.push_back(choice);
        const kits::Choice here = { slot, name, with };
        if (!with.empty())
            choices.push_back(here);
        kits::choose(team, place, choices);
        s.kept[own->name] = kits::textOf(choices);
        writeKept();
        return;
    }
    for (const kits::Choice& choice : kits::chosen(team, place))
        if (choice.slot != slot)
            choices.push_back(choice);
    bool standard = true;
    for (const kits::Offer& offer : kits::offersFor(team, place))
        if (offer.slot == slot && offer.item == name)
            standard = offer.own && with.empty();
    if (!standard)
    {
        const kits::Choice one = { slot, name, with };
        choices.push_back(one);
    }
    std::sort(choices.begin(), choices.end(), [](const kits::Choice& a, const kits::Choice& b) { return a.slot < b.slot; });
    kits::choose(team, place, choices);
    s.kept[own->name] = kits::textOf(choices);
    writeKept();
}

void fit(int slot, const std::string& accessory)
{
    const int team = sideNow(), place = classNow();
    const kits::Kit* const own = kits::kitOf(team, place);
    const std::vector<kits::Offer> offers = kits::offersFor(team, place);
    if (!own)
        return;
    std::vector<kits::Choice> choices;
    for (const kits::Choice& choice : kits::chosen(team, place))
        if (choice.slot != slot)
            choices.push_back(choice);
    kits::Choice here = standsIn(team, place, slot, offers);
    here.with = kits::choiceFor(kits::rack(), here.item, kits::pressed(kits::rack(), here.item, kits::worn(kits::rack(), here.item, here.with), accessory));
    bool standard = here.with.empty();
    for (const kits::Offer& offer : offers)
        standard = standard && !(offer.slot == slot && offer.item == here.item && !offer.own && !kits::asTheMod(team, place));
    if (!standard && !here.item.empty())
        choices.push_back(here);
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

void look(int player) { s.mate = player; }

void squad(int id)
{
    if (!hudManager || !self() || self()->getIsCommander())
        return;
    if (id < 0)
        hudManager->leaveSquad();
    else if (id == 0)
        hudManager->createSquad(std::string());         // with the next name of the game
    else if (!self()->getSquadId() && hudManager->getSquad())
        hudManager->getSquad()->joinSquad(id);
}

void lock(bool locks)
{
    if (squadManager && self() && self()->getSquadId() && self()->getIsSquadLeader())
        static_cast<ISquadManager*>(squadManager)->setIsPrivate(self()->getTeam(), self()->getSquadId(), locks, false);
}

void command(bool takes)
{
    if (!hudManager || !self() || self()->getIsCommander() == takes)
        return;
    if (takes)
        hudManager->commanderApply();
    else
        hudManager->commanderResign();
    if (s.shown)
        hudManager->setMode(1, true);           // both leave the spawn screen of the HUD
}

void now(bool wanted)
{
    if (!hudManager || !gameLogic || !self())
        return;
    s.asked = wanted;
    if (wanted)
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
