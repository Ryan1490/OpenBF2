// [CHOSEN, not recovered] See ModernMenuSpawning.h and docs/kits.md.
#include "../../Core/BuildConfig.h"

#if !DEDICATED && defined(_WIN32)

#include "ModernMenuSpawning.h"
#include "ModernMenuFighting.h"
#include "ModernMenuSquads.h"
#include "ModernMenuArming.h"
#include "ModernMenuCommanding.h"
#include "ModernMenuPainting.h"
#include "ModernMenuRadio.h"

#include "../BF2HudManager.h"
#include "../Bf2MenuMapNode.h"
#include "../HudKitSelection.h"
#include "../HudQuestionManager.h"
#include "../HudSquad.h"
#include "../OwnSpawnPage.h"
#include "../Ref2System.h"
#include "../../External/BFMeme/Data.h"
#include "../../Core/Ids.h"
#include "../../Core/FrameClock.h"
#include "../../Core/SlicedList.h"
#include "../../Game/Command/CommandEngine.h"
#include "../../Core/System.h"
#include "../../Game/Career/CareerEngine.h"
#include "../../Game/Combat/CombatEngine.h"
#include "../../Game/GameLogic/ScoreSystem/ScoreManager.h"
#include "../../Game/GameLogic/SpawnSystem/SpawnGroup.h"
#include "../../Game/GameLogic/SpawnSystem/SpawnManager.h"
#include "../../Game/GameLogic/SquadManager/ISquadInfo.h"
#include "../../Game/GameLogic/SquadManager/ISquadManager.h"
#include "../../Game/GameServer/ServerInfo.h"
#include "../../Game/GraphicsSettingsEngine.h"
#include "../../Game/IGameLogic.h"
#include "../../Game/Kits/CameraSound.h"
#include "../../Game/Music/AmbienceEngine.h"
#include "../../Game/Kits/KitEngine.h"
#include "../../Game/Kits/WeaponVariants.h"
#include "../../Game/Kits/SpawnCamera.h"
#include "../../Game/Kits/WeaponShow.h"
#include "../../Game/Functions/FunctionEngine.h"
#include "../../Game/Pages/PageContents.h"
#include "../../Game/Objects/IControlPoint.h"
#include "../../Game/Objects/ISpawnPoint.h"
#include "../../Game/Objects/GameLogicComp/IArmorGLComp.h"
#include "../../Game/Objects/IObject.h"
#include "../../Game/Objects/IObjectTemplate.h"
#include "../../Game/Objects/ObjectLayoutAccess.h"
#include "../../Game/Objects/Game/ObjectSpawner.h"
#include "../../Game/Objects/ICameraObject.h"
#include "../../Game/Objects/IObjectSpawnerTemplate.h"
#include "../../Game/Objects/IPlayer.h"
#include "../../Game/Objects/VehicleHudCompTemplate.h"
#include "../../Game/Objects/WeaponHudCompTemplate.h"
#include "../../IO/Console/Console.h"
#include "../../IO/File/FileManager.h"
#include "../../Scene/Object/ObjectManager.h"
#include "../../Scene/Object/ObjectTypes/Base/ObjectTemplateManager.h"
#include "../../Scene/Object/ObjectTypes/Game/IPlayerControlObject.h"
#include "../../Scene/Object/PlayerManager.h"
#include "../../Scene/Object/PlayerScoreData.h"
#include "../../Game/Feel/DeathEngine.h"

#include <algorithm>
#include <cctype>
#include <chrono>
#include <cmath>
#include <cstdio>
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

namespace {

const int  kClasses = 7;
const std::size_t kLookedThrough = 2000;        // objects at each look of the page, for the vehicles among them: a second or two for a large level
const char kFile[] = "OpenBF2Kits.txt";         // of the profile
const char kUnlocks[] = "#unlocks";             // after the name of a kit there: what he takes where nothing is exchanged
using pages::contents;                          // how long he sees himself die before he is asked anything, how long a line of the chat stays

struct State
{
    bool shown = false, asked = false, read = false;
    bool hidden = false;                        // the HUD and the names over the soldiers
    int    sideAsked = 0;                       // the side that he wants to go to, 0 once he is there
    double sideAt = 0.0;                        // since when
    int  mate = -1;                             // whose shoulder is looked over
    modernmenu::SpawnView view;                 // of the thing that he turns; its slot is -1 once it has been shown
    int  last = 0;                              // the place that he had
    int  had = 0;                               // the one that he had with the last look, of whatever kind, and its name
    std::string hadName;
    bool away = false;                          // he has closed the page while he waits to come in
    bool lived = false, lay = false, stood = false;     // in the picture before
    bool commanded = false;                     // likewise: the screen of the commander is open
    bool died = false;                          // in this round
    double diedAt = 0.0, opensAt = 0.0;         // 0: not now
    std::map<std::string, std::string> kept;    // what he takes with him, by the name of the kit
    std::set<std::string> told;                 // the kits of this level whose choices the server has
    std::set<std::string> levelled;             // those whose unlocks have been asked for as he had them the last time
    struct Heard { std::string text; int from; double at; };
    std::deque<Heard> heard;                    // the last lines of the chat of the HUD
    struct Fell { modernmenu::FeedLine line; std::string weapon, picture; double at; };
    std::deque<Fell> feed;                      // who has killed whom, and what has been said by radio
    Heard question = { std::string(), 0, 0.0 }; // the first line of what it asks him
    std::vector<modernmenu::CardPerson> people; // of his side on the map, as they were a moment ago
    std::map<int, std::string> roles;           // and of what class each is
    double peopleAt = 0.0;                      // when they are looked at again
    std::vector<modernmenu::CardReady> ready;   // what waits at the flags of his side, as it was a moment ago
    double readyAt = 0.0;
    SlicedList<unsigned int> vehicles;          // of the match, wherever they are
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
// Whether the game has that file. Asked for 20 times a second for each thing that he can put on a weapon, and that is a look into every archive: for a few seconds the answer holds.
bool isThere(const std::string& file)
{
    struct Known { bool there = false; double at = -1000.0; };
    static std::map<std::string, Known> s_known;
    const double time = std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count();
    Known& known = s_known[file];
    if (time - known.at > 10.0 || known.at < 0.0)
    {
        known.there = io::fileManager && io::fileManager->fileExists(file);
        known.at = time;
    }
    return known.there;
}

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
        if (one.icon.empty())                   // colours: a piece of what they put on it
        {
            const std::string swatch = kits::swatchOf(kits::rack(), weapon, accessory->name);
            one.colours = !swatch.empty() && isThere(swatch);
            if (one.colours)
                one.icon = "game:" + swatch;
        }
        one.type = accessory->type;
        one.chosen = std::find(on.begin(), on.end(), accessory->name) != on.end();
        long now = 0, least = 0;
        if (career::closed(weapon, accessory->name, now, least))        // docs/career.md
        {
            one.chosen = false;
            one.why = std::string("\x1f") + "spawn.byUse\x1f" + std::to_string(now) + "\x1f" + std::to_string(least);
        }
        std::size_t at = fits.size();
        while (at > 0 && fits[at - 1].type != one.type)
            --at;
        fits.insert(fits.begin() + (at > 0 ? at : fits.size()), one);
    }
    return fits;
}

const char kSame = '=';                         // before the name of a weapon that is offered as an accessory

// The mod draws a weapon once more for the sight that is on it. What is on this one now, seen from the side: the picture of the weapon of the mod that comes nearest, or with
// other colours on it the one that we draw (ModernMenuPainting.h).
std::string pictureWith(const modernmenu::SpawnSlot& slot, const Help& help)
{
    std::string weapon, base, same;
    std::vector<std::string> with, own, left;
    for (const modernmenu::SpawnItem& item : slot.items)
        if (item.chosen)
            weapon = item.id;
    for (const modernmenu::SpawnFit& fit : slot.fits)
        if (fit.chosen && !fit.id.empty() && fit.id[0] == kSame)
            same = fit.id.substr(1);
        else if (fit.chosen)
            with.push_back(fit.id);
    if (weapon.empty() || !kits::isVariant(kits::rack(), weapon, base, own))
        base = weapon;
    std::string seen = !same.empty() ? same : base.empty() ? base : with.empty() ? base : kits::startOf(kits::rack(), base, with, left);
    const bool other = !seen.empty() && seen != weapon && kits::templateOf(seen);
    if (!other)
        seen = weapon;
    // A weapon that can have other colours is shown with those that it has, whichever these are: the picture of the mod has none of them.
    const bool colours = std::any_of(slot.fits.begin(), slot.fits.end(), [](const modernmenu::SpawnFit& fit) { return fit.colours; });
    const std::string ofTheMod = itemOf(kits::Offer{ seen, slot.slot, 0, 0, 0, 0, 0.0, true }, help).icon;
    const std::string painted = painting::picture(base, seen, with, colours, ofTheMod);
    return !painted.empty() ? painted : other ? ofTheMod : std::string();
}

// The mod has a weapon once more for the sight that is on it, most often as something to unlock. It is one weapon, and the sight a choice.
std::vector<modernmenu::SpawnFit> foldAlike(std::vector<modernmenu::SpawnItem>& items)
{
    std::vector<modernmenu::SpawnFit> fits;
    for (std::size_t base = 0; base < items.size(); ++base)
        for (std::size_t other = items.size(); other-- > 0;)
        {
            const std::string name = other == base ? std::string() : kits::accessoryInName(kits::rack(), items[other].id, items[base].id);
            const kits::Accessory* const accessory = name.empty() ? 0 : kits::accessoryOf(kits::rack(), name);
            if (!accessory)
                continue;
            modernmenu::SpawnFit one;
            one.id = kSame + items[other].id;
            one.name = accessory->title;
            one.icon = accessory->icon;
            one.type = accessory->type;
            one.why = items[other].why;
            one.opens = items[other].opens;
            one.chosen = items[other].chosen;
            const bool held = items[base].chosen || one.chosen;
            items[base].chosen = held;
            items.erase(items.begin() + other);
            base -= other < base ? 1 : 0;
            if (held)
                fits.insert(fits.begin(), one);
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
    screen.maxWeight = file ? file->maxWeight : 0.0;
    // One after the other: the second one of a class once he has the first.
    bool mayOpen = false;
    int next = 0;
    if (kits::unlocks() == kits::OfCareer && gameLogic->isServer() && place >= 0 && place < career::kClasses)
    {
        const career::Now own = career::now();
        mayOpen = own.there && own.toOpen > 0;
        next = own.record.levels[place] + 1;
    }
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
                item.opens = mayOpen && offer.place == place && offer.level == next;
            }
            found = found || item.chosen;
            one.items.push_back(item);
        }
        if (one.items.empty())
            continue;
        if (!found)
            one.items[0].chosen = true;         // its own
        const std::vector<modernmenu::SpawnFit> alike = foldAlike(one.items);
        for (const modernmenu::SpawnItem& item : one.items)
            if (item.chosen)
                one.fits = fitsOf(item.id, slot, chosen);
        for (const modernmenu::SpawnFit& fit : alike)
        {
            std::size_t at = one.fits.size();
            while (at > 0 && one.fits[at - 1].type != fit.type)
                --at;
            one.fits.insert(one.fits.begin() + (at > 0 ? at : one.fits.size()), fit);
        }
        if (!one.fits.empty())
            one.icon = pictureWith(one, help);
        for (modernmenu::SpawnItem& item : one.items)       // and so it is in the list of what there is for that place
            if (item.chosen && !one.icon.empty())
                item.icon = one.icon;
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
    std::map<int, int> owners, states;
    const int mine = self() ? self()->getTeam() : 0;
    if (const std::map<unsigned int, world::IObject*>* const points = gameLogic->getControlPointMap())
        for (const auto& one : *points)
            if (world::IControlPoint* const point = one.second ? static_cast<world::IControlPoint*>(one.second->queryInterface(world::IID_IControlPoint)) : 0)
            {
                const int team = point->getTeam();
                const float rate = point->getTakeOverChangePerSecond();
                owners[static_cast<int>(one.first)] = team;
                // His own that is being lost blinks on the map of the game as well (Bf2MenuMapNode, localCaptureActive). What his own side is doing is no secret;
                // that the enemy is at a flag of nobody is one.
                states[static_cast<int>(one.first)] = team == mine ? (point->getTimeUntilTakeOver() > 0.0f ? modernmenu::CardFlag::Lost : modernmenu::CardFlag::Quiet)
                    : (team ? rate < 0.0f : rate > 0.0f && point->getFlag() == mine) ? modernmenu::CardFlag::Won : modernmenu::CardFlag::Quiet;
            }
    int tickets[2] = { -1, -1 };
    if (world::IScoreManager* const score = static_cast<world::IScoreManager*>(world::scoreManager))
        for (int team = 1; team <= 2; ++team)
            if (score->getTeamScore(team))
                tickets[team - 1] = static_cast<int>(score->getTeamScore(team)->m_tickets);
    // The game knows the armies once the level is there, however the mod has set them.
    std::string armies[2];
    for (int t = 0; t < 2; ++t)
        armies[t] = gameLogic->getTeamName(t + 1).empty() ? card->team[t] : gameLogic->getTeamName(t + 1);
    std::string key = std::to_string(tickets[0]) + "/" + std::to_string(tickets[1]) + "/" + armies[0] + "/" + armies[1];
    for (const auto& one : owners)
        key += ":" + std::to_string(one.first) + "=" + std::to_string(one.second) + "/" + std::to_string(states[one.first]);
    if (s.card && s.from == card && key == s.owners)
        return s.card;
    const std::shared_ptr<modernmenu::MapCard> now(new modernmenu::MapCard(*card));
    for (int t = 0; t < 2; ++t)
        if (now->team[t] != armies[t])
        {
            now->team[t] = armies[t];
            now->banner[t] = help.picture("Ingame/Flags/Icons/Hud/Score/" + armies[t] + "/scoreBoard_Flag");
        }
    for (modernmenu::CardFlag& flag : now->flags)
    {
        const auto owner = owners.find(flag.told.id);
        if (owner == owners.end())
            continue;
        flag.team = owner->second == 1 || owner->second == 2 ? owner->second : 0;
        flag.state = states[flag.told.id];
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

// Somewhere on it a soldier can come in.
bool bringsIn(world::IObject* thing, int deep = 0)
{
    for (world::IObject* part = thing->getChild(); part; part = part->getSibling())
        if ((part->getTemplate() && part->getTemplate()->getClassID() == CID_SpawnPointTemplate) || (deep < 6 && bringsIn(part, deep + 1)))
            return true;
    return false;
}

// The vehicle that a place to come in is in: the nearest one that brings somebody in. A server tells its clients where the group is to some metres and
// not how high, and shows them only the vehicles near them.
struct Carrier { std::string name, icon; double until; unsigned int object; };

typedef std::map<unsigned int, world::IObject*> Objects;

// What stands by itself and is a vehicle for the HUD. The soldiers have one, too.
bool rides(unsigned int, world::IObject* object)
{
    world::IObjectTemplate* const made = object && !object->getParent() ? const_cast<world::IObjectTemplate*>(object->getTemplate()) : 0;
    return made && made->getClassID() != world::CID_SoldierTemplate && made->queryComponent(world::IID_IVehicleHudCompTemplate);
}

const Carrier& carrierOf(int id, const Vec3& at, const std::vector<unsigned int>& vehicles, const Help& help)
{
    static std::map<int, Carrier> s_known;
    const double now = g_system ? g_system->getWallClockTime() : 0.0;
    Carrier& one = s_known[id];
    if (now < one.until && one.until - now < 2.0)
        return one;
    one.name.clear();
    one.icon.clear();
    one.object = 0;
    one.until = now + 1.0;
    if (!world::objectManager)
        return one;
    const float most = gameLogic->isServer() ? 12.0f : 40.0f;
    float nearest = most * most;
    const Objects& objects = world::objectManager->getAllRegisteredObjects();
    for (const unsigned int number : vehicles)
    {
        const Objects::const_iterator entry = objects.find(number);
        world::IObject* const object = entry == objects.end() || !rides(number, entry->second) ? 0 : entry->second;      // the number may be somebody else's by now
        if (!object)
            continue;
        world::IObjectTemplate* const made = const_cast<world::IObjectTemplate*>(object->getTemplate());
        const Vec3 place = object->getAbsolutePosition();
        const float x = place.x - at.x, z = place.z - at.z, far = x * x + z * z;
        world::IPlayerControlObject* const seats = far < nearest ? static_cast<world::IPlayerControlObject*>(object->queryInterface(world::IID_IPlayerControlObject)) : 0;
        if (!seats || (seats->getTeam() && self() && seats->getTeam() != self()->getTeam()))
            continue;                           // one of the enemy may stand beside it
        if (!bringsIn(object))
            continue;
        world::VehicleHudCompTemplate* const hud = static_cast<world::VehicleHudCompTemplate*>(made->queryComponent(world::IID_IVehicleHudCompTemplate));
        nearest = far;
        one.name = modernmenu::vehicleName(hud->getHudSid(), help.text);
        one.name = one.name.empty() ? plainName(made->getName()) : one.name;
        one.icon = pictureOf(help, hud->getMiniMapIcon());
        one.object = number;
    }
    return one;
}

void fillPlaces(modernmenu::SpawnScreen& screen, const Help& help)
{
    SpawnManager* const manager = static_cast<SpawnManager*>(spawnManager);
    world::IPlayer* const player = self();
    if (!manager || !player)
        return;
    std::list<int> groups = manager->getGroupsForPlayer(player);
    const std::vector<command::LandingState>& landings = command::state().landings;
    for (const command::LandingState& land : landings)              // the game keeps a leader out of the group of his own squad
        if (std::find(groups.begin(), groups.end(), land.group) == groups.end())
            groups.push_back(land.group);
    static const std::vector<unsigned int> s_none;
    const std::vector<unsigned int>& vehicles = world::objectManager ? s.vehicles.look(world::objectManager->getAllRegisteredObjects(), kLookedThrough, rides) : s_none;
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
        for (ISpawnPoint* const point : group->getSpawnPoints())        // a client may not have them: then nothing is said of how wide it is
            if (world::IObject* const object = point && point->getActive(false, group->getTeam()) ? static_cast<world::IObject*>(point->queryInterface(world::IID_IObject)) : 0)
                place.wide = (std::max)(place.wide, std::hypot(object->getAbsolutePosition().x - place.x, object->getAbsolutePosition().z - place.z));
        place.leader = group->getSquad() > 0;       // -1: of no squad
        const auto land = std::find_if(landings.begin(), landings.end(), [id](const command::LandingState& one) { return one.group == id; });
        if (land != landings.end())                 // docs/command-assets.md, "Men out of the sky"
        {
            const int left = command::secondsLeft(land->left);
            if (left <= 0 || group->getTeam() != player->getTeam())
                continue;
            place.x = land->x;                      // the group itself is told to some metres
            place.z = land->z;
            place.leader = false;
            place.room = land->places;
            place.left = left;
            place.icon = "images/order_land.png";
            screen.places.push_back(place);
            continue;
        }
        const bool moves = id > 191;                // with a leader or a vehicle, wherever it is: SpawnManager::createDynamicSpawnGroup
        if (screen.card && !moves)
            for (const modernmenu::CardFlag& flag : screen.card->flags)
                if (flag.told.id == static_cast<int>(group->getControlPointId()))
                {
                    place.name = modernmenu::shortName(flag.name);
                    place.flag = static_cast<int>(&flag - screen.card->flags.data());
                }
        if (place.leader && world::playerManager)
            for (world::IPlayer* const mate : world::playerManager->getPlayersInSquad(player->getTeam(), group->getSquad()))
                if (mate && mate->getIsSquadLeader())
                {
                    place.name = mate->getName();
                    place.player = mate->getId();
                }
        if (screen.card && place.name.empty())      // the points of some levels do not say which flag they belong to
        {
            double nearest = 1.0e9;
            for (const modernmenu::CardFlag& flag : screen.card->flags)
            {
                const double x = flag.told.x - place.x, z = flag.told.z - place.z, far = std::sqrt(x * x + z * z);
                if (far >= nearest)
                    continue;
                nearest = far;
                const bool there = far < contents().number("spawn.flagWithin");
                const int step = (std::max)(1, contents().whole("spawn.metresStep"));
                place.flag = there && !moves ? static_cast<int>(&flag - screen.card->flags.data()) : -1;
                place.name = modernmenu::shortName(flag.name) + (there ? std::string() : ", " + std::to_string(static_cast<int>(far / step + 0.5) * step) + " m");
            }
        }
        if (place.name.empty())
            place.name = "#" + std::to_string(id);
        if (moves && !place.leader)
        {
            if (!place.open)
                continue;                       // a vehicle that is full, or gone: there is nothing to choose, and there are many of them
            const Carrier& carrier = carrierOf(id, group->getPos(), vehicles, help);
            place.what = carrier.name;
            place.at = carrier.name.empty() ? std::string() : place.name;
            place.name = carrier.name.empty() ? place.name : carrier.name + " (" + place.name + ")";
            place.icon = carrier.icon;
            place.vehicle = true;
            place.thing = carrier.object;
        }
        screen.places.push_back(place);
    }
    // several around one flag
    std::map<std::string, int> alike, nth;
    const auto kind = [](const modernmenu::SpawnPlace& place) { return place.name + (place.vehicle ? "\n" : ""); };        // a vehicle at a flag is not the flag
    for (const modernmenu::SpawnPlace& place : screen.places)
        ++alike[kind(place)];
    for (modernmenu::SpawnPlace& place : screen.places)
        place.what = place.vehicle || place.leader || place.room > 0 ? place.what : place.name;
    for (modernmenu::SpawnPlace& place : screen.places)
        if (alike[kind(place)] > 1)
        {
            const int number = ++nth[kind(place)];
            place.name += " " + std::to_string(number);
        }
    std::stable_partition(screen.places.begin(), screen.places.end(), [](const modernmenu::SpawnPlace& place) { return place.room > 0; });      // first: it is over soon
    const hud::HudKitSelection* const chosen = selection();
    const int wanted = chosen ? chosen->chosenSpawnGroup() : 0;
    for (const modernmenu::SpawnPlace& place : screen.places)
        if (place.group == wanted && place.open)
        {
            screen.place = wanted;
            s.last = place.room > 0 ? s.last : wanted;
            s.had = wanted;
            s.hadName = place.name;
        }
    if (screen.place)
        return;
    // It has been lost. The next one is his to choose: one that the page takes for him just then is soon pressed by mistake. Should it open again before he has chosen, he
    // has it back. Who comes back by himself is not asked, so he gets another one.
    if (wanted && wanted == s.had && hud::ownSpawnPage().asks)
    {
        screen.lost = true;
        screen.lostName = s.hadName;
        return;
    }
    // None yet: where he was last, or else the first one that is not his leader.
    for (int turn = 0; turn < 3 && !screen.place; ++turn)
        for (const modernmenu::SpawnPlace& place : screen.places)
            if (!screen.place && place.open && (turn == 0 ? place.group == s.last : turn == 2 || (!place.leader && place.room <= 0)))      // nobody falls from the sky unasked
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
    // SquadManager::addToSquad refuses the others without a word.
    screen.mayJoin = player->getIsAlive() ? !player->getIsManDown() : !player->getScoreData() || player->getScoreData()->m_field10 <= 0;
    if (!player->getSquadId())
    {
        screen.squadless = squads && !player->getIsCommander();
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
        classOf(*mate, help, one.icon);
        screen.mates.push_back(one);
    }
    ISquadInfo* const own = squads ? squads->getSquadInfo(player->getTeam(), player->getSquadId()) : 0;
    screen.leads = own && player->getIsSquadLeader();
    screen.locked = own && own->getIsPrivate();
    screen.squad = help.text("HUD_TEXT_MENU_SQUAD", "Squad") + " " + std::to_string(player->getSquadId()) + (own ? "  " + own->getSquadName() : std::string());
}

// What stands empty where the enemy holds the ground, the guns and missiles of his commander among it, is nobody's by the game's own word. Its map has all of it on the computer
// that runs the match; a player elsewhere hears only of what is near him, and so it is here for everybody.
bool isTheirs(const Vec3& at, world::IPlayer& player)
{
    if (!s.card || s.card->metres <= 0.0)
        return false;
    world::IObject* const body = player.getIsAlive() ? player.getVehicle() : 0;
    if (body && std::hypot(body->getAbsolutePosition().x - at.x, body->getAbsolutePosition().z - at.z) < 100.0)         // as 0x00783F90 has it for whoever sits in one
        return false;
    double nearest = 1.0e9;
    int team = 0;
    for (const modernmenu::CardFlag& flag : s.card->flags)
    {
        const double away = std::hypot(flag.told.x - at.x, flag.told.z - at.z);
        if (away < nearest)
        {
            nearest = away;
            team = flag.team;
        }
    }
    return team && team != player.getTeam();
}

// The vehicles that nobody has, where they stand now, as the map of the game shows them: of nobody's side or of his, and white (0x00778680, types 15 and 17).
void fillEmpty(const Help& help)
{
    std::map<unsigned int, world::IObject*>* const all = gameLogic ? gameLogic->getPcoMap() : 0;
    world::IPlayer* const player = self();
    if (!all || !player)
        return;
    for (const auto& known : *all)
    {
        world::IObject* const object = known.second;
        if (!object || object->getParent() || (object->getFlags() & 1u) || object->isObjectDestroyed() || object->queryInterface(world::IID_ISoldier))
            continue;
        world::IArmorGLComp* const armor = static_cast<world::IArmorGLComp*>(world::object_detail::LayoutAccess::armorComponent(object));
        world::IObjectTemplate* const made = const_cast<world::IObjectTemplate*>(object->getTemplate());
        world::VehicleHudCompTemplate* const hud = made ? static_cast<world::VehicleHudCompTemplate*>(made->queryComponent(world::IID_IVehicleHudCompTemplate)) : 0;
        world::IPlayerControlObject* const seats = static_cast<world::IPlayerControlObject*>(object->queryInterface(world::IID_IPlayerControlObject));
        if ((armor && (armor->isDestroyed() || armor->getStatus() != 0)) || !hud || hud->getMiniMapIcon().empty() || !seats || !seats->getPcos())
            continue;
        const int team = seats->getTeam();
        bool empty = !team || team == player->getTeam();
        for (const auto& seat : *seats->getPcos())
            empty = empty && !(seat.second && seat.second->getOccupingPlayer());
        if (!empty || (!team && isTheirs(object->getAbsolutePosition(), *player)))
            continue;
        modernmenu::CardPerson one(object->getAbsolutePosition().x, object->getAbsolutePosition().z, std::string(), modernmenu::CardPerson::Empty);
        one.id = "v" + std::to_string(object->getObjectId());
        one.thing = static_cast<unsigned int>(object->getObjectId());
        one.turns = true;
        one.name = modernmenu::vehicleName(hud->getHudSid(), help.text);
        one.icon = pictureOf(help, hud->getMiniMapIcon());
        one.fixed = hud->getVehicleType() < 0 || hud->getVehicleType() > 6;     // a mod says of what kind a vehicle is, and nothing of a gun on its feet
        one.role = hud->getVehicleType() >= 0 && hud->getVehicleType() < 7 ? "ride" + std::to_string(hud->getVehicleType()) : std::string();
        if (armor && armor->getMaxHitPoints() > 0.0f)
            one.health = armor->getHitPoints() / armor->getMaxHitPoints();
        one.facts.push_back(std::make_pair(std::string("who.empty"), std::string()));
        s.people.push_back(one);
    }
}

// What can be destroyed on this level, where the map of the game shows it, and of the posts of a commander those of his own side alone.
void fillLandmarks(const Help& help)
{
    std::vector<meme::MapLandmark> all;
    meme::Bf2MenuMapNode::landmarks(all);
    for (const meme::MapLandmark& there : all)
    {
        modernmenu::CardPerson one(there.at.x, there.at.z, std::string(), modernmenu::CardPerson::Landmark);
        one.id = "l" + there.name;
        const char* const post = there.post == 1 ? "guns" : there.post == 2 ? "satellite" : there.post == 3 ? "uav" : 0;
        one.icon = post ? std::string("images/asset_") + (there.post == 1 ? "artillery" : there.post == 2 ? "radar" : "uav") + ".png" : pictureOf(help, there.icon);
        if (one.icon.empty())
            continue;
        one.name = post ? std::string("") + "command.post." + post : plainName(there.object->getTemplate()->getName());
        one.tone = there.destroyed ? 3 : 0;
        one.turns = !post;
        one.turn = there.heading - 90.0;        // as its picture is drawn (BF2.exe 0x0077E500)
        if (world::IArmorGLComp* const armor = static_cast<world::IArmorGLComp*>(world::object_detail::LayoutAccess::armorComponent(there.object)))
            if (armor->getMaxHitPoints() > 0.0f)
                one.health = there.destroyed ? 0.0 : (std::max)(0.0f, armor->getHitPoints()) / armor->getMaxHitPoints();
        if (there.destroyed)
            one.facts.push_back(std::make_pair(std::string("who.destroyed"), std::string()));
        s.people.push_back(one);
    }
}

// His side on the map: a dot for each who is on foot, and what the others drive. They are not looked at for every picture.
void fillPeople(modernmenu::SpawnScreen& screen, const Help& help)
{
    world::IPlayer* const player = self();
    const double now = g_system ? g_system->getWallClockTime() : 0.0;
    if (!player || !world::playerManager)
        return;
    if (now < s.peopleAt && s.peopleAt - now < 1.0)
    {
        screen.people = s.people;
        screen.roles = s.roles;
        return;
    }
    s.peopleAt = now + 0.15;                    // a little less than between two looks of a page: each of them finds something new
    s.people.clear();
    s.roles.clear();
    ISquadManager* const squads = static_cast<ISquadManager*>(squadManager);
    std::map<world::IObject*, std::size_t> rides;
    for (world::IPlayer* const one : world::playerManager->getPlayers())
    {
        world::IObject* const body = one && one != player && one->getTeam() == player->getTeam() && one->getIsAlive() ? one->getDefaultVehicle() : 0;
        if (!body)
            continue;
        const modernmenu::SquadMan man = squading::man(*one, help);
        if (!one->getIsManDown())
            s.roles[man.player] = man.icon;
        world::IObject* const seat = one->getVehicle();
        world::IObject* const vehicle = seat && seat != body ? world::getRootParent(seat) : 0;
        if (vehicle && vehicle != body)
        {
            const std::map<world::IObject*, std::size_t>::const_iterator known = rides.find(vehicle);
            if (known != rides.end())
            {
                modernmenu::CardPerson& ride = s.people[known->second];
                ride.facts[0].second += ", " + man.name;
                ride.aboard.push_back(man.icon);
                const bool own = one->getSquadId() && one->getSquadId() == player->getSquadId();
                if (own || (one->getIsSquadLeader() && !ride.leader))       // his own squad goes before the others, and a leader before his men
                {
                    ride.leader = one->getIsSquadLeader() || (ride.leader && ride.squad == one->getSquadId());
                    ride.squad = one->getSquadId();
                    ride.colour = own ? contents().word("map.own") : ride.colour;
                }
                continue;
            }
            modernmenu::CardPerson ride(man.x, man.z, std::string(), modernmenu::CardPerson::Ride);
            world::IObjectTemplate* const made = const_cast<world::IObjectTemplate*>(vehicle->getTemplate());
            world::VehicleHudCompTemplate* const hud = made ? static_cast<world::VehicleHudCompTemplate*>(made->queryComponent(world::IID_IVehicleHudCompTemplate)) : 0;
            ride.id = "v" + std::to_string(vehicle->getObjectId());
            ride.thing = static_cast<unsigned int>(vehicle->getObjectId());
            ride.turns = true;
            ride.name = man.vehicle;
            ride.squad = one->getSquadId();
            ride.leader = one->getIsSquadLeader();
            if (ride.squad && ride.squad == player->getSquadId())
                ride.colour = contents().word("map.own");
            ride.icon = hud ? pictureOf(help, hud->getMiniMapIcon()) : std::string();
            ride.role = hud && hud->getVehicleType() >= 0 && hud->getVehicleType() < 7 ? "ride" + std::to_string(hud->getVehicleType()) : std::string();
            ride.facts.push_back(std::make_pair(std::string("who.aboard"), man.name));
            ride.aboard.push_back(man.icon);
            if (world::IArmorGLComp* const armor = static_cast<world::IArmorGLComp*>(world::object_detail::LayoutAccess::armorComponent(vehicle)))
                if (armor->getMaxHitPoints() > 0.0f)
                    ride.health = armor->getHitPoints() / armor->getMaxHitPoints();
            rides[vehicle] = s.people.size();
            s.people.push_back(ride);
            continue;
        }
        const int squad = one->getSquadId();
        modernmenu::CardPerson soldier(man.x, man.z, std::string(), squad && squad == player->getSquadId() ? modernmenu::CardPerson::Own : modernmenu::CardPerson::Ally);
        ISquadInfo* const info = squads && squad ? squads->getSquadInfo(player->getTeam(), squad) : 0;
        soldier.id = "p" + std::to_string(man.player);
        soldier.player = man.player;
        soldier.turns = true;
        soldier.name = man.name;
        soldier.squad = squad;
        soldier.leader = man.leader;
        soldier.chief = one->getIsCommander();
        if (soldier.chief)
        {
            soldier.colour = contents().word("map.commander");   // white, as on the map of the game
            soldier.facts.push_back(std::make_pair(std::string("who.commander"), std::string()));
        }
        soldier.state = man.kind;
        soldier.role = man.icon;
        soldier.health = man.health;
        soldier.facts.push_back(std::make_pair(std::string("who.squad"), info ? std::to_string(squad) + "  " + info->getSquadName() : std::string("-")));
        if (man.leader)
            soldier.facts.push_back(std::make_pair(std::string("who.leader"), std::string()));
        if (one->getIsManDown())
            soldier.facts.push_back(std::make_pair(std::string("who.down"), std::string()));
        s.people.push_back(soldier);
    }
    fillEmpty(help);
    fillLandmarks(help);
    screen.people = s.people;
    screen.roles = s.roles;
}

// What waits at the flags of his side. Only where the server runs on this computer: one far away does not tell.
void fillReady(modernmenu::SpawnScreen& screen, const Help& help)
{
    world::IPlayer* const player = self();
    const double now = g_system ? g_system->getWallClockTime() : 0.0;
    if (!player || !world::objectManager || !world::objectTemplateManager || !gameLogic->isServer())
        return;
    if (now < s.readyAt && s.readyAt - now < 1.0)
    {
        screen.ready = s.ready;
        return;
    }
    s.readyAt = now + 0.5;
    s.ready.clear();
    const Objects& objects = world::objectManager->getAllRegisteredObjects();
    const Objects* const spawners = static_cast<const Objects*>(gameLogic->getObjectSpawnerMap());
    if (!spawners)
        return;
    for (const auto& found : *spawners)
    {
        if (!found.second || !found.second->getTemplate() || found.second->getTemplate()->getClassID() != world::CID_ObjectSpawnerTemplate)
            continue;
        world::ObjectSpawner* const spawner = static_cast<world::ObjectSpawner*>(found.second);
        if (spawner->getTeam() != player->getTeam() || !spawner->getActive())
            continue;
        const world::IObjectSpawnerTemplate* const made = static_cast<const world::IObjectSpawnerTemplate*>(found.second->getTemplate()->queryInterface(world::IID_IObjectSpawnerTemplate));
        const std::string kind = made ? made->getObjectTemplate(static_cast<unsigned int>(player->getTeam())) : std::string();
        world::IObjectTemplate* const what = kind.empty() ? 0 : const_cast<world::IObjectTemplate*>(world::objectTemplateManager->getTemplate(kind));     // the level has made it with the spawner
        world::VehicleHudCompTemplate* const hud = what ? static_cast<world::VehicleHudCompTemplate*>(what->queryComponent(world::IID_IVehicleHudCompTemplate)) : 0;
        if (!hud)
            continue;
        modernmenu::CardReady one;
        one.flag = spawner->getControlPointId();
        one.name = modernmenu::vehicleName(hud->getHudSid(), help.text);     // as the card calls it
        one.icon = pictureOf(help, hud->getMiniMapIcon());
        const auto last = objects.find(static_cast<unsigned int>(spawner->getLastSpawned()));
        world::IObject* const there = spawner->getLastSpawned() < 0 || last == objects.end() ? 0 : last->second;
        world::IArmorGLComp* const armor = there ? static_cast<world::IArmorGLComp*>(world::object_detail::LayoutAccess::armorComponent(there)) : 0;
        world::IPlayerControlObject* const seat = there ? static_cast<world::IPlayerControlObject*>(there->queryInterface(world::IID_IPlayerControlObject)) : 0;
        const Vec3 from = found.second->getAbsolutePosition(), to = there ? there->getAbsolutePosition() : from;
        const float x = to.x - from.x, z = to.z - from.z;
        if (there && !(armor && armor->isDestroyed()) && !(seat && seat->getOccupingPlayer()) && x * x + z * z < 40.0f * 40.0f)
            one.ready = 1;
        else if (spawner->getWaitLeft() > 0.0f)
            one.next = spawner->getWaitLeft();
        const auto alike = std::find_if(s.ready.begin(), s.ready.end(), [&one](const modernmenu::CardReady& other) { return other.flag == one.flag && other.name == one.name && other.icon == one.icon; });
        if (alike == s.ready.end())
            s.ready.push_back(one);
        else
        {
            alike->ready += one.ready;
            if (one.next >= 0.0 && (alike->next < 0.0 || one.next < alike->next))
                alike->next = one.next;
        }
    }
    screen.ready = s.ready;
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
    hud::ownSpawnPage().covers = on;
    const bool talks = hudManager && hudManager->isChatActive();       // what he writes stands in the HUD
    const bool hide = on || (!talks && (fighting::covers() || (s.hidden && spawncamera::outside())));
    // Out of the picture the HUD takes no key: the one that opens this page did nothing while he looked at who had killed him, and while the view went into his soldier.
    hud::ownSpawnPage().lets = hide && !on;
    if (hide == s.hidden || !io::mainConsole)
        return;
    s.hidden = hide;
    hud::interfaceLight().putOut(hud::InterfaceLight::Pages, hide, console);
}

} // anonymous namespace

std::string classOf(world::IPlayer& player, const Help& help, std::string& icon) { return classCalled(player.getTeam(), player.getKit(), help, icon); }

std::string classCalled(int team, int place, const Help& help, std::string& icon)
{
    world::IObjectTemplate* const kit = gameLogic ? gameLogic->getKitTemplate(team, place) : 0;
    world::VehicleHudCompTemplate* const hud = kit ? static_cast<world::VehicleHudCompTemplate*>(kit->queryComponent(world::IID_IVehicleHudCompTemplate)) : 0;
    if (hud)
        icon = pictureOf(help, *static_cast<std::string*>(hud->getVehicleIcon(0)));
    return hud ? help.text(hud->getHudSid(), plainName(kit->getName())) : kit ? plainName(kit->getName()) : std::string();
}

std::string weaponName(const std::string& item, const Help& help)
{
    kits::Offer offer;
    offer.item = item;
    return itemOf(offer, help).name;
}

std::string vehicleCalled(const std::string& name, const Help& help, std::string& picture)
{
    world::IObjectTemplate* const made = world::objectTemplateManager ? const_cast<world::IObjectTemplate*>(world::objectTemplateManager->getTemplate(name)) : 0;
    world::VehicleHudCompTemplate* const hud = made ? static_cast<world::VehicleHudCompTemplate*>(made->queryComponent(world::IID_IVehicleHudCompTemplate)) : 0;
    const std::string called = hud ? modernmenu::vehicleName(hud->getHudSid(), help.text) : std::string();
    picture = hud ? pictureOf(help, hud->getMiniMapIcon()) : std::string();
    return called.empty() ? plainName(name) : called;
}

std::string weaponPicture(const std::string& item, const Help& help)
{
    kits::Offer offer;
    offer.item = item;
    return itemOf(offer, help).icon;
}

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
    wish.group = selection() && functions::on(functions::SpawnPlaceView) ? selection()->chosenSpawnGroup() : 0;
    wish.mate = s.shown && (kits::squadView() || (self() && self()->getIsCommander() && kits::sideView())) ? s.mate : -1;
    wish.commands = wish.mate >= 0 && self() && (self()->getIsCommander() || self()->getIsAlive());
    wish.enters = !wants("spawn.enters", "0") && functions::on(functions::SpawnFlyIn);
    wish.still = wants("style.still", "1");
    wish.dies = wish.enters && hud::ownSpawnPage().asks && !hud::ownSpawnPage().roams && (s.lived || s.opensAt > 0.0) ? static_cast<float>(contents().number("spawn.asksAfter")) : 0.0f;
    wish.killer = s.shown ? -1 : fighting::watches();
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

bool lookedIn() { return s.shown && self() && self()->getIsAlive() && !self()->getIsManDown(); }

bool views(bool alive)
{
    world::IPlayer* const player = self();
    return s.shown && player && (alive || !player->getIsAlive()) && !wants("spawn.view", "0") && functions::on(functions::SpawnWeaponView);
}

void view(const modernmenu::SpawnView& view) { s.view = view; }

static void tellShow()
{
    const world::IObjectTemplate* thing = 0;
    if (s.view.slot >= 0 && !s.view.thing.item.empty() && !arming::open())         // he has just left it: nothing of it is seen behind the next page
        thing = 0;
    else if (s.view.slot >= 0 && views(true) && !s.view.thing.item.empty())       // of the arsenal
        thing = templateOf(s.view.thing);
    else if (s.view.slot >= 0 && views() && kits::kitOf(sideNow(), classNow()))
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

static bool liesDown(world::IPlayer& player) { return player.getIsAlive() && player.getIsManDown(); }

// His death is seen first. Then the page opens, unless he comes back by himself or looks around.
static void watchLife(world::IPlayer& player)
{
    hud::OwnSpawnPage& page = hud::ownSpawnPage();
    const double now = g_system ? g_system->getWallClockTime() : 0.0;
    const bool lives = player.getIsAlive(), stands = lives && !player.getIsManDown();
    const int mode = hudManager->getMode();
    // The server keeps the place that has brought him in, and would use it again by itself after his death: also while the page is open, and at once where
    // nobody has to wait. So it is taken back as soon as he is in, not when he dies.
    if (page.asks && stands && !s.stood)
        gameLogic->selectSpawnGroup(&player, 0);
    s.stood = stands;
    if (lives)
    {
        s.lay = player.getIsManDown();
        s.diedAt = s.opensAt = 0.0;
    }
    else if (s.lived)
    {
        s.died = true;
        s.diedAt = now;
        s.opensAt = now + (s.lay || wants("style.still", "1") ? contents().number("spawn.asksAtOnceAfter") : contents().number("spawn.asksAfter"));
    }
    s.lived = lives;
    if (lives || mode == 1)
        page.roams = page.stays = false;
    if (mode == 1)
        s.opensAt = 0.0;
    if (mode == 1)
        fighting::skips();                      // he has opened it himself
    // docs/death-camera.md: the way out of his body is seen to its end, or as far as he likes. Without a picture nobody waits for one.
    const bool seen = !feel::deathHas() && !feel::deathWaits() ? now >= s.opensAt : !feel::deathWaits() || now >= s.opensAt + 20.0;
    if (s.opensAt > 0.0 && seen && mode == 0 && !fighting::holds())         // not over the scores or a line that he writes
    {
        s.opensAt = 0.0;
        if (page.asks && !page.roams && !s.asked)
            hudManager->setDone(false);         // BF2HudManager::update opens it
    }
    if (s.diedAt > 0.0 && (now - s.diedAt > contents().number("spawn.killerSeconds") || fighting::covers()))        // ours says it
    {
        s.diedAt = 0.0;
        hudManager->clearDeathMessage();        // retail leaves it there until he is back, over the free camera as well
    }
}

const int kScoresMode = 9;                      // of BF2HudManager, which goes back to the one before once the key is up

// Whether somebody still comes in there.
static bool holds(int group)
{
    SpawnManager* const manager = static_cast<SpawnManager*>(spawnManager);
    ISpawnGroup* const place = manager && group ? manager->getSpawnGroup(group) : 0;
    return place && self() && place->getTeam() == self()->getTeam() && place->getActive(false);
}

static bool frameOf(bool wanted, bool scores)
{
    world::IPlayer* const player = self();
    hud::OwnSpawnPage& page = hud::ownSpawnPage();
    page.draws = wanted;
    page.opens = [] { show(true); };
    page.squads = wanted ? &squading::standsIn : 0;
    page.asks = wanted && !wants("spawn.auto", "1");
    if (!wanted || !player || !hudManager || !gameLogic || !selection())
    {
        page.roams = s.lived = s.stood = false;
        s.diedAt = s.opensAt = 0.0;
        s.died = s.died && player && hudManager;        // the next level
        if (!player || !hudManager)
        {
            s.asked = false;
            s.told.clear();                     // the next level
            s.levelled.clear();
            s.heard.clear();
            s.feed.clear();
            s.question.text.clear();
            s.from.reset();
            s.card.reset();
            s.people.clear();
            s.ready.clear();
            s.vehicles.clear();
            s.peopleAt = s.readyAt = 0.0;
            s.mate = -1;
            s.last = s.had = 0;
            spawncamera::levelEnds();
            commanding::levelEnds();
            combat::levelEnds();
        }
        show(false);
        return false;
    }
    static const bool s_tells = std::getenv("OPENBF2_MENU_TRACE") != 0;
    if (s_tells)
    {
        static int s_was = -1;
        const world::ICameraObject* const camera = player->getCamera();
        const int now = (hudManager->getMode() << 16) | (player->getIsAlive() ? 1 : 0) | (player->getIsManDown() ? 2 : 0) | (page.roams ? 4 : 0) | (s.asked ? 8 : 0)
                      | (hudManager->isPointerEnabled() ? 16 : 0) | (player->getSpawnGroup() > 0 ? 32 : 0) | ((camera ? static_cast<int>(camera->getViewMode()) & 15 : 15) << 8);
        if (now != s_was)
            std::fprintf(stderr, "Spawn: mode %d, %s%s%s%s%s%s, camera %d\n", hudManager->getMode(), now & 1 ? "alive" : "dead", now & 2 ? ", lies" : "", now & 4 ? ", roams" : "",
                         now & 8 ? ", asked" : "", now & 16 ? ", pointer" : "", now & 32 ? ", place" : "", (now >> 8) & 15), std::fflush(stderr);
        s_was = now;
    }
    if (!player->getIsAlive() && hudManager->getMode() == 0 && hudManager->isPointerEnabled())
        hudManager->disablePointer();           // retail leaves it on the screen until he is back
    // What he has settled on a page is not asked any more: he leads his squad (4), or has the post (3).
    if (hud::HudQuestionManager* const asks = hudManager->getQuestionManager())
        for (const int kind : { 3, 4 })
            if ((kind == 4 ? player->getIsSquadLeader() || squading::stayed() : player->getIsCommander()) && asks->getCount(kind) > 0)
                asks->removeQuestions(kind, -1, true, 0.0f);
    const bool stands = player->getIsAlive() && !player->getIsManDown();
    if (stands || hudManager->getMode() == 11)
        s.asked = false;                        // he is in, or the round is over
    if (hudManager->getMode() == 11)
    {
        s.died = false;
        s.had = 0;                              // the next round begins with a place, whatever has become of this one
    }
    // Lost while he waits to come in: the server would leave him dead without a word. The page asks him for another one, also if he has closed it.
    if (s.asked && page.asks && !holds(selection()->chosenSpawnGroup()))
        spawning::now(false);
    watchLife(*player);
    if (scores && (hudManager->getMode() == 1 || s.asked))
        hudManager->setMode(kScoresMode, true);
    if (!s.asked || hudManager->getMode() == 1)
        s.away = false;
    // The key of the commander opens his page in place of the screen that the mod has for him.
    const bool commands = player->getIsCommander() && hudManager->isCommanderShown() && commanding::replaces();
    if (commands != s.commanded)
    {
        s.commanded = commands;
        squading::turnTo(commands ? 3 : 0);
        arming::turnTo(commands ? 3 : 0);
        commanding::turnTo(commands ? 3 : 0);
    }
    show(commands || hudManager->getMode() == 1 || (s.asked && !s.away && !stands && hudManager->getMode() == 0));
    return s.shown;
}

std::vector<modernmenu::CardPerson> people(const Help& help)
{
    modernmenu::SpawnScreen screen;
    fillPeople(screen, help);
    return screen.people;
}

float groundAt(float x, float z) { return spawncamera::groundAt(x, z); }

bool emptyNear(double x, double z, double within, double& east, double& north)
{
    bool found = false;
    for (const modernmenu::CardPerson& one : s.people)
    {
        const double away = std::hypot(one.x - x, one.z - z);
        if (one.kind != modernmenu::CardPerson::Empty || one.fixed || away >= within)
            continue;
        within = away;
        east = one.x;
        north = one.z;
        found = true;
    }
    return found;
}

bool frame(bool wanted, bool scores)
{
    painting::frame();
    const bool there = frameOf(wanted, scores);
    const bool waits = there && self() && !self()->getIsAlive();
    camerasound::waits(waits);
    ambience::frame(waits && !camerasound::ear());          // whoever looks through a mate hears what is there
    if (!there)
        s.mate = -1;
    kits::look(there ? s.mate : fighting::watches());
    tellShow();
    tellCamera();
    return there;
}

bool shown() { return s.shown; }
bool waits(std::string& army)
{
    world::IPlayer* const player = self();
    if (!s.shown || !player || player->getIsAlive() || !gameLogic || player->getTeam() < 1 || player->getTeam() > 2)
        return false;
    army = gameLogic->getTeamName(player->getTeam());
    return true;
}
bool interfaceDrawn() { return !io::mainConsole || console("renderer.drawHud") != "0"; }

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
    if (static_cast<int>(s.heard.size()) > (std::max)(1, contents().whole("chat.kept")))
        s.heard.pop_front();
}

static int toneOf(const world::IPlayer& one)
{
    world::IPlayer* const me = self();
    return &one == me ? 3 : !me || one.getTeam() != me->getTeam() ? 2 : me->getSquadId() && one.getSquadId() == me->getSquadId() ? 4 : 1;
}

static void feeds(const State::Fell& one, std::size_t most, bool radio)
{
    s.feed.push_back(one);
    std::size_t same = 0;
    for (std::size_t i = s.feed.size(); i-- > 0;)       // so many of each: a busy radio does not push the others out
        if (s.feed[i].line.radio == radio && ++same > most)
        {
            s.feed.erase(s.feed.begin() + i);
            break;
        }
}

void fell(world::IPlayer* killer, world::IPlayer& victim, const std::string& weapon, const std::string& picture)
{
    State::Fell one;
    one.at = g_system ? g_system->getWallClockTime() : 0.0;
    if (killer && killer != &victim)
    {
        one.line.who = killer->getName();
        one.line.whoTone = toneOf(*killer);
    }
    one.line.whom = victim.getName();
    one.line.whomTone = toneOf(victim);
    one.weapon = weapon;
    one.picture = picture;
    feeds(one, static_cast<std::size_t>((std::max)(0, contents().whole("feed.kills"))), false);
}

void radioed(const std::wstring& text, world::IPlayer* player)
{
    State::Fell one;
    one.at = g_system ? g_system->getWallClockTime() : 0.0;
    one.line.radio = true;
    one.line.word = plain(text);
    one.line.whoTone = player ? toneOf(*player) : 0;
    if (player && !one.line.word.empty())
        radio::overheard(*player, one.line.word);
    if (one.line.word.empty() || (!s.feed.empty() && s.feed.back().line.word == one.line.word && one.at - s.feed.back().at < 0.5))
        return;
    feeds(one, static_cast<std::size_t>((std::max)(0, contents().whole("feed.radio"))), true);
}

void told(const std::string& who, const std::string& what, int tone)
{
    State::Fell one;
    one.at = g_system ? g_system->getWallClockTime() : 0.0;
    one.line.radio = true;
    one.line.who = who;
    one.line.word = what;
    one.line.whoTone = tone;
    if (!who.empty() || !what.empty())
        feeds(one, static_cast<std::size_t>((std::max)(0, contents().whole("feed.radio"))), true);
}

std::vector<modernmenu::FeedLine> feed(const Help& help)
{
    std::vector<modernmenu::FeedLine> all;
    const double now = g_system ? g_system->getWallClockTime() : 0.0, most = contents().number("feed.seconds");
    while (!s.feed.empty() && (now - s.feed.front().at > most || now < s.feed.front().at))
        s.feed.pop_front();
    for (const State::Fell& one : s.feed)
    {
        modernmenu::FeedLine line = one.line;
        if (!line.radio)
        {
            line.icon = pictureOf(help, one.picture);
            // A mod writes the name itself, or a key of its texts; a key without a text says nothing.
            const bool key = one.weapon.find('_') != std::string::npos && one.weapon.find_first_not_of("ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_") == std::string::npos;
            if (line.icon.empty())
                line.word = one.weapon.empty() ? std::string() : help.text(one.weapon, key ? std::string() : one.weapon);
        }
        all.push_back(line);
    }
    return all;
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
    // The page of a commander stands on the game's own screen for him. While that one is up, the game sends what is in its line, whatever it is given here.
    if (hudManager->isCommanderShown())
        if (meme::Data* const line = hudManager->getStringData(3))
            line->setString(hudManager->getSystem(), text.c_str());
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
    const double since = g_system ? g_system->getWallClockTime() - s.sideAt : 0.0;
    if (s.sideAsked == now.side || since > 7.0)
        s.sideAsked = 0;
    now.sideRefused = s.sideAsked && since > 1.2;       // it says nothing itself: the scripts of the mod keep the sides even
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
    static const bool s_times = std::getenv("OPENBF2_MENU_TRACE") != 0;         // what of it takes long, on a slow computer
    double at[7] = {};
    const auto tick = [&at](int part) { at[part] = s_times && g_system ? g_system->getWallClockTime() : 0.0; };
    tick(0);
    now.card = cardNow(card, help);
    tick(1);
    fillKit(now, help);
    tick(2);
    fillPlaces(now, help);
    tick(3);
    fillSquad(now, help);
    tick(4);
    fillPeople(now, help);
    tick(5);
    fillReady(now, help);
    tick(6);
    if (at[6] - at[0] > 0.006)
        std::fprintf(stderr, "Spawn: %.1f ms to read: card %.1f, kit %.1f, places %.1f, squad %.1f, people %.1f, ready %.1f\n", 1000.0 * (at[6] - at[0]), 1000.0 * (at[1] - at[0]),
                     1000.0 * (at[2] - at[1]), 1000.0 * (at[3] - at[2]), 1000.0 * (at[4] - at[3]), 1000.0 * (at[5] - at[4]), 1000.0 * (at[6] - at[5])), std::fflush(stderr);
    const double clock = g_system ? g_system->getWallClockTime() : 0.0;
    const std::size_t lines = static_cast<std::size_t>((std::max)(0, contents().whole("chat.shown")));
    for (std::size_t i = s.heard.size() > lines ? s.heard.size() - lines : 0; i < s.heard.size(); ++i)
    {
        if (clock - s.heard[i].at > contents().number("chat.seconds"))
            continue;
        modernmenu::SpawnLine line;
        line.text = s.heard[i].text;
        line.from = s.heard[i].from;
        now.lines.push_back(line);
    }
    for (std::size_t i = s.heard.size(); i-- > 0 && now.written.size() < lines;)
        if (s.heard[i].from != modernmenu::SpawnLine::Match && clock - s.heard[i].at <= contents().number("chat.seconds"))
        {
            modernmenu::SpawnLine line;
            line.text = s.heard[i].text;
            line.from = s.heard[i].from;
            now.written.insert(now.written.begin(), line);
        }
    if (hudManager && hudManager->getQuestionManager() && hudManager->getQuestionManager()->selectQuestion())
        now.question = s.question.text;
    if (world::playerManager)
        for (const world::IPlayer* const one : world::playerManager->getPlayers())
            if (one && (one->getTeam() == 1 || one->getTeam() == 2))
                ++now.men[one->getTeam() - 1];
    now.down = liesDown(*player);
    now.alive = player->getIsAlive() && !now.down;
    now.jammed = now.alive && command::state().jam.map;
    if (world::IObject* const from = player->getIsAlive() ? player->getVehicle() ? player->getVehicle() : player->getDefaultVehicle() : 0)
    {
        now.stands = true;
        now.x = from->getAbsolutePosition().x;
        now.z = from->getAbsolutePosition().z;
    }
    if (now.jammed)
        now.people.clear();                     // his map in the HUD shows him nobody, either
    else
    {
        commanding::airNow(now.air);
        now.enemies = commanding::enemies(help);
        now.falls = commanding::falls(help);
    }
    now.mayEnd = player->getIsAlive();
    now.mayRoam = !player->getIsAlive() && serverInfo && serverInfo->m_block.allowFreeCam;      // before his first life as well: he may only want to look
    now.mayClose = player->getIsAlive() || s.died || s.asked;       // before his first life there is nothing behind the page to go back to
    now.alone = wants("spawn.auto", "1");
    now.asked = s.asked;
    now.wait = player->getIsAlive() ? 0.0 : (std::max)(0.0f, player->getTimeToSpawn());     // who gives up waits as long as the server says then
    return now;
}

void side(int team)
{
    if (!selection() || (team != 1 && team != 2))
        return;
    s.sideAsked = team;
    s.sideAt = g_system ? g_system->getWallClockTime() : 0.0;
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

// With these on it, and no others.
static void setOn(int slot, kits::Choice here)
{
    const int team = sideNow(), place = classNow();
    const kits::Kit* const own = kits::kitOf(team, place);
    if (!own)
        return;
    std::vector<kits::Choice> choices;
    for (const kits::Choice& choice : kits::chosen(team, place))
        if (choice.slot != slot)
            choices.push_back(choice);
    bool standard = here.with.empty();
    for (const kits::Offer& offer : kits::offersFor(team, place))
        standard = standard && !(offer.slot == slot && offer.item == here.item && !offer.own && !kits::asTheMod(team, place));
    if (!standard && !here.item.empty())
        choices.push_back(here);
    std::sort(choices.begin(), choices.end(), [](const kits::Choice& a, const kits::Choice& b) { return a.slot < b.slot; });
    kits::choose(team, place, choices);
    s.kept[own->name] = kits::textOf(choices);
    writeKept();
}

// foldAlike: a thing that stands for the one that it was made from has that as its item, and itself among what is on it.
static std::string otherOf(const modernmenu::ArsenalThing& thing)
{
    for (const std::string& one : thing.with)
        if (!one.empty() && one[0] == kSame)
            return one.substr(1);
    return std::string();
}

modernmenu::ArsenalThing stands(int slot)
{
    const int team = sideNow(), place = classNow();
    const std::vector<kits::Offer> offers = kits::offersFor(team, place);
    const kits::Choice here = standsIn(team, place, slot, offers);
    modernmenu::ArsenalThing thing;
    thing.slot = slot;
    thing.item = here.item;
    if (here.item.empty())
        return thing;
    thing.with = kits::worn(kits::rack(), here.item, here.with);
    for (const kits::Offer& offer : offers)
        if (offer.slot == slot && offer.item != here.item && !kits::accessoryInName(kits::rack(), here.item, offer.item).empty())
        {
            thing.item = offer.item;
            thing.with.assign(1, kSame + here.item);
            break;
        }
    return thing;
}

modernmenu::ArsenalThing asItComes(int slot, const std::string& item)
{
    modernmenu::ArsenalThing thing;
    thing.slot = slot;
    thing.item = item;
    thing.with = kits::worn(kits::rack(), item, std::vector<std::string>());
    return thing;
}

std::vector<modernmenu::SpawnFit> fits(const modernmenu::ArsenalThing& thing)
{
    const kits::Choice here = { thing.slot, thing.item, kits::choiceFor(kits::rack(), thing.item, thing.with) };
    std::vector<modernmenu::SpawnFit> all = kits::accessories() || !otherOf(thing).empty() ? fitsOf(thing.item, thing.slot, std::vector<kits::Choice>(1, here)) : std::vector<modernmenu::SpawnFit>();
    world::IPlayer* const player = self();
    for (const kits::Offer& offer : kits::offersFor(sideNow(), classNow()))
    {
        const std::string name = offer.slot != thing.slot || offer.item == thing.item ? std::string() : kits::accessoryInName(kits::rack(), offer.item, thing.item);
        const kits::Accessory* const accessory = name.empty() ? 0 : kits::accessoryOf(kits::rack(), name);
        if (!accessory)
            continue;
        modernmenu::SpawnFit one;
        one.id = kSame + offer.item;
        one.name = accessory->title;
        one.icon = accessory->icon;
        one.type = accessory->type;
        one.chosen = otherOf(thing) == offer.item;
        if (offer.level > 0 && player && !player->isUnlocked(offer.place, sideNow(), offer.level))
            one.why = "spawn.locked";
        std::size_t at = all.size();
        while (at > 0 && all[at - 1].type != one.type)
            --at;
        all.insert(all.begin() + (at > 0 ? at : all.size()), one);
    }
    return all;
}

modernmenu::ArsenalThing pressed(const modernmenu::ArsenalThing& thing, const std::string& fit)
{
    modernmenu::ArsenalThing next = thing;
    if (!fit.empty() && fit[0] == kSame)
    {
        const bool off = otherOf(thing) == fit.substr(1);
        next.with.clear();
        if (!off)
            next.with.push_back(fit);
        return next;
    }
    if (!otherOf(thing).empty())
        next.with.clear();
    next.with = kits::pressed(kits::rack(), thing.item, next.with, fit);
    return next;
}

const world::IObjectTemplate* templateOf(const modernmenu::ArsenalThing& thing)
{
    const std::string other = otherOf(thing);
    if (!other.empty())
        return kits::templateOf(other);
    // `with` is what is on it. For a weapon that the mod has with a sight from the start, nothing on it is another weapon than that one.
    const std::vector<std::string> choice = thing.item.empty() ? std::vector<std::string>() : kits::choiceFor(kits::rack(), thing.item, thing.with);
    const world::IObjectTemplate* const made = choice.empty() ? 0 : kits::variantOf(thing.item, choice);
    return made ? made : thing.item.empty() ? 0 : kits::templateOf(thing.item);
}

void equip(const modernmenu::ArsenalThing& thing)
{
    const std::string other = otherOf(thing), item0 = other.empty() ? thing.item : other;
    if (item0.empty())
        return;
    const int team = sideNow(), place = classNow();
    if (standsIn(team, place, thing.slot, kits::offersFor(team, place)).item != item0)
        item(thing.slot, item0);
    kits::Choice here = standsIn(team, place, thing.slot, kits::offersFor(team, place));
    if (here.item != item0 || !other.empty() || !kits::accessories())
        return;                                 // it cannot be had
    here.with = kits::choiceFor(kits::rack(), item0, thing.with);
    setOn(thing.slot, here);
}

void fit(int slot, const std::string& accessory)
{
    const int team = sideNow(), place = classNow();
    const kits::Kit* const own = kits::kitOf(team, place);
    const std::vector<kits::Offer> offers = kits::offersFor(team, place);
    if (!own)
        return;
    if (!accessory.empty() && accessory[0] == kSame)        // foldAlike: that weapon, or the one that it was made from
    {
        std::string wanted = accessory.substr(1);
        if (standsIn(team, place, slot, offers).item == wanted)
            for (const kits::Offer& offer : offers)
                if (offer.slot == slot && !kits::accessoryInName(kits::rack(), accessory.substr(1), offer.item).empty())
                    wanted = offer.item;
        item(slot, wanted);
        return;
    }
    std::vector<kits::Choice> choices;
    for (const kits::Choice& choice : kits::chosen(team, place))
        if (choice.slot != slot)
            choices.push_back(choice);
    kits::Choice here = standsIn(team, place, slot, offers);
    long now = 0, least = 0;
    if (career::closed(here.item, accessory, now, least))
        return;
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
    else if (squadManager && self()->getSquadId() && self()->getSquadId() != id)        // the HUD wants him to leave his own first; the server does that for him
        static_cast<ISquadManager*>(squadManager)->addToSquad(self()->getTeam(), id, self()->getId());
}

// The original lets him type ten letters. Every client of the side writes them with the letters of its own HUD, so only those that all of them have are sent.
void squadNamed(const std::string& name)
{
    if (!hudManager || !self() || self()->getIsCommander())
        return;
    std::string plain;
    for (const char one : name)
        if (one >= ' ' && one < 0x7F && one != '"' && plain.size() < 10 && (one != ' ' || !plain.empty()))
            plain += one;
    while (!plain.empty() && plain.back() == ' ')
        plain.pop_back();
    hudManager->createSquad(plain);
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
    {
        frameclock::mark("he asks to come in");
        const bool lies = liesDown(*self());
        hudManager->setDone(true);              // the kit and the place go to the server; the HUD leaves its own screen
        if (lies)
            gameLogic->suicide();               // he waits for nobody any more
    }
    else
    {
        gameLogic->selectSpawnGroup(self(), 0);
        hudManager->setDone(false);
        hudManager->setMode(1, true);
    }
}

void open()
{
    if (!hudManager || !gameLogic || !self() || self()->getIsCommander() || hudManager->getMode() == 1)
        return;
    if (!self()->getIsAlive())
        gameLogic->selectSpawnGroup(self(), 0);         // as the game does it when he opens its own
    hudManager->setDone(false);
    hudManager->setMode(1, true);
}

void close()
{
    if (hudManager && s.commanded)
        hudManager->toggleHudMode(15);
    else if (hudManager)
        hudManager->setDone(true);
}

void dismiss()
{
    if (!hudManager || !gameLogic || !self())
        return;
    if (s.commanded)
    {
        close();
        return;
    }
    if (s.asked)
    {
        s.away = true;                          // he comes in all the same
        return;
    }
    s.opensAt = 0.0;
    hud::OwnSpawnPage& page = hud::ownSpawnPage();
    page.roams = !self()->getIsAlive() || self()->getIsManDown();      // before the HUD asks for his place
    page.stays = page.roams && !squading::flew();
    hudManager->setDone(true);
}

void end()
{
    if (!self() || !gameLogic || !self()->getIsAlive())
        return;
    if (liesDown(*self()) || !selection())
        gameLogic->suicide();
    else
        selection()->suicide();                 // which says so
}

void roam()
{
    if (!hudManager || !gameLogic || !self() || self()->getIsAlive())
        return;
    s.asked = false;
    s.opensAt = 0.0;
    hud::ownSpawnPage().roams = true;           // before the HUD asks for his place
    hud::ownSpawnPage().stays = false;
    hudManager->setDone(true);
    hudManager->clearDeathMessage();
}

void openNext()
{
    if (classNow() >= 0)
        career::open(classNow());
}

void alone(bool on)
{
    const int setting = graphics::settingNamed("spawn.auto");
    if (setting < 0)
        return;
    graphics::choose(setting, on ? "1" : "0");
    if (gameLogic && self() && selection() && self()->getIsAlive() && !self()->getIsManDown())
        gameLogic->selectSpawnGroup(self(), on ? selection()->chosenSpawnGroup() : 0);      // what the server does with him the next time
}

} // namespace spawning
} // namespace modern
} // namespace hfe
} // namespace dice

#endif // !DEDICATED && _WIN32
