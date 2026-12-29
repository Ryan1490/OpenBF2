// [CHOSEN, not recovered] See KitEngine.h.
#include "KitEngine.h"
#include "../Command/CommandServer.h"
#include "../Functions/ModLog.h"
#include "KitContents.h"
#include "WeaponRays.h"
#include "WeaponVariants.h"
#include "../Arsenal/WeaponReader.h"
#include "../Combat/CombatEngine.h"
#include "../Functions/FunctionEngine.h"
#if !DEDICATED
#include "../Career/CareerEngine.h"
#endif

#include "../GameClient/GameClient.h"
#include "../GameLogic/ServerGameLogic.h"
#include "../GameServer/GameServer.h"
#include "../IGame.h"
#include "../IGameLogic.h"
#include "../Objects/GenericFireArmTemplate.h"
#include "../Objects/Base/SimpleObjectTemplate.h"
#include "../Objects/Game/Kit.h"
#include "../Objects/Game/KitTemplate.h"
#include "../Objects/IItemTemplate.h"
#include "../Objects/IObjectTemplate.h"
#include "../Objects/IPlayer.h"
#include "../Objects/ISoldier.h"
#include "../Objects/Projectiles/ProjectileCompTemplates.h"
#include "../../AI/AIInterface/BFKnowledge/WeaponTemplateManager.h"
#include "../../Scene/Object/ObjectTypes/Base/ObjectTemplateManager.h"
#include "../../Core/Ids.h"
#include "../../Core/System.h"
#include "../../IO/File/FileManager.h"
#include "../../IO/Stream/IStream.h"
#include "../../Scene/Object/PlayerManager.h"

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <cstdlib>

namespace dice {
namespace hfe {

extern IGameLogic* gameLogic;
extern IGame*      game;

namespace kits {

namespace {

const int kSides = 2, kClasses = 7;

} // anonymous namespace

static void tellWish(int team, int place, const std::vector<Choice>& choices);
static void tell(unsigned int block, const std::vector<unsigned char>& bytes);
bool isGuest();
GameServer* server();

namespace {

struct Wishes
{
    std::map<int, std::vector<Choice>> of;      // (team << 8) + class
    Pace                               pace;
};


int                 s_serverMixing = -1;        // of the server that this client is on; -1: it has not said
bool                s_listed = false;
std::vector<Kit>    s_kits;
std::map<std::string, File> s_files;            // of the kits that have one, by the name of the kit
std::map<int, Wishes>       s_wishes;           // by player
std::map<int, std::vector<Choice>> s_chosen;    // of the player of this computer

std::string textOfFile(const std::string& path)
{
    std::string text;
    io::IStream* const file = io::fileManager && io::fileManager->fileExists(path)
        ? io::fileManager->open(path, io::FILEMODE_READ, static_cast<io::FileAccess>(0), 0) : 0;
    if (!file)
        return text;
    const int size = file->getAvailableBytes();
    if (size > 0 && size < 1024 * 1024)
    {
        text.resize(static_cast<std::size_t>(size));
        text.resize(file->read(&text[0], static_cast<unsigned int>(size)));
    }
    file->release();
    return text;
}

void add(Kit& kit, const std::vector<world::IObjectTemplate*>& templates, int level)
{
    for (world::IObjectTemplate* const one : templates)
    {
        world::IItemTemplate* const item = one ? static_cast<world::IItemTemplate*>(one->queryInterface(world::IID_IItemTemplate)) : 0;
        if (!item || item->getItemIndex() < kFirstSlot || item->getItemIndex() > kLastSlot)
            continue;
        const Item own = { one->getName(), item->getItemIndex(), level };
        kit.items.push_back(own);
    }
}

// The first question after the scripts of a level.
void list()
{
    if (s_listed || !gameLogic || !world::objectTemplateManager)
        return;
    s_listed = true;
    s_kits.clear();
    s_files.clear();
    for (int team = 1; team <= kSides; ++team)
        for (int place = 0; place < kClasses; ++place)
        {
            world::IObjectTemplate* const one = gameLogic->getKitTemplate(team, place);
            world::KitTemplate* const kitTemplate = one ? static_cast<world::KitTemplate*>(one->queryImplementation(world::CID_KitTemplate)) : 0;
            if (!kitTemplate)
                continue;
            Kit kit;
            kit.name = one->getName();
            kit.team = team;
            kit.place = place;
            const int highest = kitTemplate->getHighestUnlockLevel();
            for (int level = 0; level <= highest && level <= 15; ++level)
                add(kit, *kitTemplate->getUnlockItems(level), level);
            s_kits.push_back(kit);

            const std::string path = "Menu/KitBuilder/" + kit.name + ".con", text = textOfFile(path);
            File file;
            std::vector<std::string> complaints;
            if (!text.empty() && readFile(text, file, complaints))
                s_files[kit.name] = file;
            for (const std::string& complaint : complaints)
                modlog::wrong("Kits: %s, %s", path.c_str(), complaint.c_str());
            for (const Offer& offer : file.offers)
                if (!templateOf(offer.item))
                    modlog::wrong("Kits: %s, %s is not in this mod: left out", path.c_str(), offer.item.c_str());
        }
}

// How many of the side have it with them.
int carried(int team, const std::string& item)
{
    const world::IObjectTemplate* const wanted = templateOf(item);
    int count = 0;
    if (!wanted || !world::playerManager)
        return count;
    for (world::IPlayer* const player : world::playerManager->getPlayers())
    {
        world::IObject* const body = player && player->getTeam() == team && player->getIsAlive() ? player->getDefaultVehicle() : 0;
        world::ISoldier* const soldier = body ? static_cast<world::ISoldier*>(body->queryInterface(world::IID_ISoldier)) : 0;
        if (!soldier || !soldier->getKit())
            continue;
        for (const Thing& thing : contentsOf(soldier->getKit()))
            count += baseOf(thing.objectTemplate) == wanted;
    }
    return count;
}

// Shots that hit one after the other, from something that the bots of the mod know: no launcher, grenade, bag or tool.
const char* noGunOfBots(const std::string& item)            // why not; 0: it is one
{
    world::IObjectTemplate* const one = const_cast<world::IObjectTemplate*>(templateOf(item));
    const world::SimpleObjectTemplate* const simple = one ? static_cast<const world::SimpleObjectTemplate*>(one->queryImplementation(world::CID_SimpleObjectTemplate)) : 0;
    world::GenericFireArmTemplate* const arm = one ? static_cast<world::GenericFireArmTemplate*>(one->queryImplementation(world::CID_GenericFireArmTemplate)) : 0;
    if (!simple || !arm)
        return "no arm";
    // Mods name one that they never wrote: 180 of the 429 weapons of AIX. Who does not run the match has none, and cannot tell.
    ai::WeaponTemplateManager* const known = ai::WeaponTemplateManager::m_instance;
    if (simple->getAiTemplate().empty() || (known && !known->getTemplate(simple->getAiTemplate())))
        return "bots do not know it";
    const world::IObjectTemplateComponent* const ammo = one->queryComponent(world::IID_IWeaponAmmoCompTemplate);
    if (ammo && ammo->getClassID() == world::CID_ReplenishingAmmoCompTemplate)
        return "it gives something";
    world::IObjectTemplate* const shot = arm->getProjectileTemplate();
    if (!shot)
        return "it shoots nothing";
    if (shot->getComponentFromClassID(world::CID_ResurrectCollisionCompTemplate) || shot->getComponentFromClassID(world::CID_StickyCollisionCompTemplate))
        return "it sticks or revives";
    // What hurts around it when it hits. A blast alone says nothing: mods give one without damage to every bullet, to keep heads down, and a
    // radius is there even where nobody wrote one.
    const world::DefaultDetonationCompTemplate* const bang =
        static_cast<const world::DefaultDetonationCompTemplate*>(shot->getComponentFromClassID(world::CID_DefaultDetonationCompTemplate));
    return bang && bang->getExplosionMaterial() != -1 && bang->getExplosionDamage() > 5.0f ? "it explodes" : 0;
}

bool gunOfBots(const std::string& item) { return !noGunOfBots(item); }

// OPENBF2_MENU_TRACE: what a bot of each class may choose from.
void tellGuns()
{
    for (const Kit& kit : s_kits)
    {
        std::string text;
        for (const Offer& offer : offersFor(kit.team, kit.place))
        {
            const char* const why = noGunOfBots(offer.item);
            text += " " + std::to_string(offer.slot) + ":" + offer.item + (offer.own ? "*" : "") + (why ? std::string("(") + why + ")" : std::string());
        }
        std::fprintf(stderr, "Kits: %s,%s\n", kit.name.c_str(), text.c_str());
    }
}

// Of its own: the numbers of the game go on as they would without it.
int throwDice(int sides)
{
    static unsigned int s_seed = 0;
    if (!s_seed)
        s_seed = 2463534242u ^ static_cast<unsigned int>(g_system ? g_system->getWallClockTime() * 1000.0 : 0.0);
    s_seed ^= s_seed << 13;
    s_seed ^= s_seed >> 17;
    s_seed ^= s_seed << 5;
    return sides > 0 ? static_cast<int>(s_seed % static_cast<unsigned int>(sides)) : 0;
}

bool s_sameRack = false;                        // the server that this client is on allows accessories, and its mod has the same ones
bool s_mateHere = false;                        // the server that this client is on lets him look over the shoulder of a mate
bool s_mateAlive = false;                       // likewise, while he fights
int  s_opened = EarnedUnlocks;                  // what the logic of this level has been told
bool s_toldGuns = false;
std::map<int, int> s_looks;                     // on the server: at whom a player looks
int  s_looksAt = -1;                            // the player of this computer

} // anonymous namespace

bool squadView() { return isGuest() ? s_mateHere && functions::has(functions::SquadsCameras) : functions::on(functions::SquadsCameras); }
bool squadViewAlive() { return squadView() && (isGuest() ? s_mateAlive : functions::number(functions::SquadsCameras) >= 2.0); }
bool sideView() { return isGuest() ? functions::has(functions::CommandCameras) : functions::on(functions::CommandCameras); }

void tellRules()
{
    openUnlocks();
    if (!isGuest() && server())
        server()->tellKitRules(-1);
}

void look(int mate)
{
    if (mate == s_looksAt)
        return;
    s_looksAt = mate;
    if (!isGuest() || s_serverMixing < 0)       // here everything is there anyway; and that server does not know the question
        return;
    std::vector<unsigned char> block(1, kVersion);          // then whether he looks at anybody, and at whom: the host of a match is number 255
    block.push_back(mate >= 0 && mate < 256 ? 1 : 0);
    block.push_back(static_cast<unsigned char>(mate));
    tell(kLookBlock, block);
}

bool lookReceived(world::IPlayer* player, const void* data, unsigned int size)
{
    const unsigned char* const bytes = static_cast<const unsigned char*>(data);
    if (!player || !bytes || size < 3 || bytes[0] != kVersion)
        return false;
    if (bytes[1])
        s_looks[player->getId()] = bytes[2];
    else
        s_looks.erase(player->getId());
    return true;
}

world::IPlayer* lookedAt(world::IPlayer& player)
{
    const std::map<int, int>::const_iterator asked = s_looks.find(player.getId());
    if (asked != s_looks.end() && (!player.getIsAlive() || player.getIsManDown()) && combat::looksAt(player.getId(), asked->second))
    {
        world::IPlayer* const killer = world::playerManager->getPlayerFromId(asked->second);
        return killer && killer->getIsAlive() && killer->getCamera() ? killer : 0;
    }
    const std::map<int, int>::const_iterator one = s_looks.find(player.getId());
    // docs/cameras.md: who commands sees through everybody of his side, over the dish; who waits to come in, through his squad. A line of the mod each.
    const bool commands = player.getIsCommander() && player.getIsAlive() && command::seesCameras(player.getTeam());
    const bool waits = squadView() && (!player.getIsAlive() || player.getIsSquadLeader() || squadViewAlive());         // a leader has the men of his squad while he fights, too
    if (one == s_looks.end() || (!commands && (!waits || !player.getSquadId() || !command::squadSees(player.getTeam()))))
        return 0;
    world::IPlayer* const mate = world::playerManager->getPlayerFromId(one->second);
    return mate && mate != &player && mate->getIsAlive() && mate->getCamera() && mate->getTeam() == player.getTeam()
                   && (commands || mate->getSquadId() == player.getSquadId()) ? mate : 0;
}

void openUnlocks()
{
    if (unlocks() == s_opened || !gameLogic || !gameLogic->isServer())
        return;
    s_opened = unlocks();
    static_cast<ServerGameLogic*>(gameLogic)->setUnlockAll(s_opened != EarnedUnlocks);
}

int  unlocks() { return static_cast<int>(functions::number(functions::KitsUnlocks)); }
bool waitAfterDown() { return functions::on(functions::KitsWaitAfterDown); }
bool accessories() { return isGuest() ? s_sameRack && functions::has(functions::KitsAccessories) : functions::on(functions::KitsAccessories); }

std::vector<const Accessory*> accessoriesFor(const std::string& weapon)
{
    return accessories() ? fitting(rack(), weapon) : std::vector<const Accessory*>();
}

bool botsChoose() { return functions::on(functions::KitsBots); }

// Somebody else's server: false for the one in this program.
bool isGuest() { return gameLogic && !gameLogic->isServer(); }
bool serverIsOurs() { return !isGuest() || s_serverMixing >= 0; }

GameServer* server()
{
    return game ? static_cast<GameServer*>(static_cast<IGameServer*>(game->queryInterface(IID_IGameServer))) : 0;
}

int mixing() { return isGuest() ? (std::max)(0, s_serverMixing) : static_cast<int>(functions::number(functions::KitsMixing)); }

void levelBegins()
{
    s_listed = false;
    s_kits.clear();
    s_files.clear();
    s_serverMixing = isGuest() ? s_serverMixing : -1;
    variantsEnd();
#if !DEDICATED
    arsenal::forget();
#endif
    s_wishes.clear();                           // the other level has other armies; each player tells his own again
    s_chosen.clear();
    s_looks.clear();
    weaponrays::levelBegins();
    s_looksAt = -1;
    s_toldGuns = false;
    s_opened = EarnedUnlocks;                   // the logic of the level is a new one
}

// What the last server has said does not hold on the next one, which may be a server of retail and say nothing.
void joins()
{
    s_serverMixing = -1;
    s_sameRack = false;
    s_mateHere = s_mateAlive = false;
}

void playerLeft(int id)
{
    s_wishes.erase(id);
    s_looks.erase(id);
}

const Kit* kitOf(int team, int place)
{
    list();
    for (const Kit& kit : s_kits)
        if (kit.team == team && kit.place == place)
            return &kit;
    return 0;
}

const File* fileOf(int team, int place)
{
    const Kit* const kit = kitOf(team, place);
    const std::map<std::string, File>::const_iterator file = kit ? s_files.find(kit->name) : s_files.end();
    return file == s_files.end() ? 0 : &file->second;
}

void preCacheThings()
{
    const unsigned int before = world::objectTemplateManager ? world::objectTemplateManager->getTemplateCount() : 0;
    list();
    std::vector<std::string> weapons;
    std::set<std::string> known;
    const auto add = [&](const std::string& name) {
        std::string key = name;
        std::transform(key.begin(), key.end(), key.begin(), [](char letter) { return static_cast<char>(std::tolower(static_cast<unsigned char>(letter))); });
        if (!known.insert(key).second)
            return false;
        weapons.push_back(name);
        return true;
    };
    for (const Kit& kit : s_kits)
        for (const Item& item : kit.items)
            add(item.name);
    for (const auto& file : s_files)
        for (const Offer& offer : file.second.offers)
            if (add(offer.item))
                preCache(templateOf(offer.item));           // no kit has it
    if (isGuest() ? functions::has(functions::KitsAccessories) : accessories())
        preCacheVariants(weapons);
    dotsBegin();
    // None: else somebody whose mod has other files here would call all later ones by other numbers.
    if (world::objectTemplateManager && world::objectTemplateManager->getTemplateCount() != before)
        std::fprintf(stderr, "Kits: %u templates of the game were made early\n", world::objectTemplateManager->getTemplateCount() - before);
}

bool asTheMod(int team, int place) { return mixing() == AsTheMod && !fileOf(team, place); }

const world::IObjectTemplate* templateOf(const std::string& item)
{
    const world::IObjectTemplate* const found = world::objectTemplateManager ? world::objectTemplateManager->getTemplate(item) : 0;
    return found && const_cast<world::IObjectTemplate*>(found)->queryInterface(world::IID_IItemTemplate) ? found : 0;
}

int slotOf(const world::IObjectTemplate* thing)
{
    world::IItemTemplate* const item = thing ? static_cast<world::IItemTemplate*>(const_cast<world::IObjectTemplate*>(thing)->queryInterface(world::IID_IItemTemplate)) : 0;
    return item ? item->getItemIndex() : 0;
}

std::vector<Offer> offersFor(int team, int place)
{
    const Kit* const kit = kitOf(team, place);
    return kit ? offersOf(s_kits, *kit, static_cast<Mixing>(mixing()), fileOf(team, place), [](const std::string& item) { return templateOf(item) != 0; })
               : std::vector<Offer>();
}

void choose(int team, int place, const std::vector<Choice>& choices)
{
    s_chosen[(team << 8) + place] = choices;
    if (isGuest())
        tellWish(team, place, choices);
    else if (gameLogic && world::playerManager)
        wish(world::playerManager->getLocalHumanPlayer(), team, place, choices);
}

std::vector<Choice> chosen(int team, int place)
{
    const std::map<int, std::vector<Choice>>::const_iterator one = s_chosen.find((team << 8) + place);
    return one == s_chosen.end() ? std::vector<Choice>() : one->second;
}

bool wish(world::IPlayer* player, int team, int place, const std::vector<Choice>& choices)
{
    if (!player || team < 1 || team > kSides || place < 0 || place >= kClasses || choices.size() > static_cast<std::size_t>(kLastSlot))
        return false;
    Wishes& his = s_wishes[player->getId()];
    if (!his.pace.take(g_system ? g_system->getWallClockTime() : 0.0))
        return false;
    his.of[(team << 8) + place] = choices;
    return true;
}

std::vector<Choice> wishOf(int player, int team, int place)
{
    const std::map<int, Wishes>::const_iterator his = s_wishes.find(player);
    if (his == s_wishes.end())
        return std::vector<Choice>();
    const std::map<int, std::vector<Choice>>::const_iterator one = his->second.of.find((team << 8) + place);
    return one == his->second.of.end() ? std::vector<Choice>() : one->second;
}

void fill(world::IObject* object, world::IPlayer* player)
{
    if (!object || !player || object->getTemplate()->getClassID() != world::CID_KitTemplate)
        return;
    static const bool s_tells = std::getenv("OPENBF2_MENU_TRACE") != 0;         // a round has hundreds of bots that come in
    if (s_tells && !s_toldGuns)
    {
        list();
        s_toldGuns = true;
        tellGuns();
    }
    const int team = player->getTeam(), place = player->getKit();
    std::vector<Choice> wanted = !player->getIsAIPlayer() ? wishOf(player->getId(), team, place)
        : botsChoose() && (mixing() != AsTheMod || fileOf(team, place)) ? drawn(offersFor(team, place), gunOfBots, throwDice)
                                                                        : std::vector<Choice>();
    if (player->getIsAIPlayer() && botsChoose() && accessories() && !rack().accessories.empty())
        for (int slot = kFirstSlot; slot <= kLastSlot; ++slot)
        {
            const auto taken = std::find_if(wanted.begin(), wanted.end(), [&](const Choice& choice) { return choice.slot == slot; });
            Choice gun = { slot, taken != wanted.end() ? taken->item : std::string(), std::vector<std::string>() };
            for (const Offer& offer : gun.item.empty() ? offersFor(team, place) : std::vector<Offer>())
                if (offer.slot == slot && offer.own && gunOfBots(offer.item))
                    gun.item = offer.item;
            gun.with = gun.item.empty() ? gun.with : drawnFor(rack(), gun.item, throwDice);
            if (gun.with.empty())
                continue;
            if (taken != wanted.end())
                *taken = gun;
            else
                wanted.push_back(gun);
        }
    const Kit* const own = wanted.empty() ? 0 : kitOf(team, place);
    if (!own)
        return;
    const File* const file = fileOf(team, place);
    const std::vector<Choice> given = accepted(*own, offersFor(team, place), file ? file->maxWeight : 0.0, wanted,
        [&](const std::string& item) { return carried(team, item); },
        [&](const Offer& offer) { return offer.level == 0 || player->isUnlocked(offer.place, team, offer.level); },
        [&](const std::string& item, const std::vector<std::string>& with) {
            std::vector<std::string> on = accessories() ? chosen(rack(), item, with) : std::vector<std::string>();
#if !DEDICATED
            // docs/career.md: what the player of this computer has not opened yet, where his career decides.
            if (!player->getIsAIPlayer() && player == world::playerManager->getLocalHumanPlayer())
                on.erase(std::remove_if(on.begin(), on.end(), [&](const std::string& name) { long now, least; return career::closed(item, name, now, least); }), on.end());
#endif
            return on;
        });
    std::vector<Thing> things;
    for (const Choice& choice : given)
    {
        const world::IObjectTemplate* const equipped = choice.with.empty() ? 0 : variantOf(choice.item, choice.with);
        const Thing thing = { choice.slot, equipped ? equipped : templateOf(choice.item) };
        things.push_back(thing);
    }
    // What comes with an accessory, in the place that its own files give it, instead of whatever is there.
    for (const Choice& choice : given)
        for (const std::string& name : weaponsWith(rack(), choice.with))
        {
            const world::IObjectTemplate* const brought = templateOf(name);
            const int slot = brought ? slotOf(brought) : 0;
            if (slot < kFirstSlot || slot > kLastSlot || slot == choice.slot)
                continue;
            things.erase(std::remove_if(things.begin(), things.end(), [slot](const Thing& thing) { return thing.slot == slot; }), things.end());
            const Thing thing = { slot, brought };
            things.push_back(thing);
        }
    if (things.empty())
        return;
    dress(*static_cast<world::Kit*>(object), things);
    if (server())
        server()->tellKit(object);
    if (s_tells || !player->getIsAIPlayer())
        std::fprintf(stderr, "Kits: %s %d, %s with %s\n", player->getIsAIPlayer() ? "bot" : "player", player->getId(), own->name.c_str(), textOf(given).c_str());
}

void beforePickup(world::IObject* object, world::IPlayer* player)
{
    if (!object || !player || contentsOf(object).empty() || player->getIsAIPlayer() || !server() || server()->knowsKits(player->getId()))
        return;
    dress(*static_cast<world::Kit*>(object), std::vector<Thing>());
    server()->tellKit(object);
}

const unsigned char kNoAccessory = 255;                 // kNothing, over the network

std::vector<unsigned char> numbersOf(const std::vector<std::string>& accessories)
{
    std::vector<unsigned char> numbers;
    if (accessories.size() == 1 && accessories[0] == kNothing)
        numbers.push_back(kNoAccessory);
    for (const std::string& name : accessories)
        for (std::size_t i = 0; accessoryOf(rack(), name) && i < rack().accessories.size() && i < kNoAccessory; ++i)
            if (&rack().accessories[i] == accessoryOf(rack(), name))
                numbers.push_back(static_cast<unsigned char>(i));
    return numbers;
}

std::vector<std::string> namesOf(const std::vector<unsigned char>& numbers)
{
    std::vector<std::string> names;
    for (const unsigned char number : numbers)
        if (number == kNoAccessory)
            names.push_back(kNothing);
        else if (number < rack().accessories.size())
            names.push_back(rack().accessories[number].name);
    return names;
}

// Bytes: the version, one for the rule, one for whether there are accessories, four that tell its accessories from those of another mod, and
// one for what this server does without (1: the view over the shoulder of a mate), which older ones leave out.
std::vector<unsigned char> rulesMessage()
{
    std::vector<unsigned char> block(1, kVersion);
    block.push_back(static_cast<unsigned char>(mixing()));
    block.push_back(accessories() && !rack().accessories.empty() ? 1 : 0);
    for (int shift = 0; shift < 32; shift += 8)
        block.push_back(static_cast<unsigned char>(printOf(rack()) >> shift));
    block.push_back(static_cast<unsigned char>((squadView() ? 0 : 1) | (squadViewAlive() ? 2 : 0)));
    return block;
}

void rulesReceived(const void* data, unsigned int size)
{
    const unsigned char* const bytes = static_cast<const unsigned char*>(data);
    if (!bytes || size < 7 || bytes[0] != kVersion || bytes[1] > Everything || !isGuest())
        return;
    s_sameRack = bytes[2] && printOf(rack()) == (bytes[3] | (bytes[4] << 8) | (bytes[5] << 16) | (static_cast<unsigned int>(bytes[6]) << 24));
    if (bytes[2] && !s_sameRack)
        std::fprintf(stderr, "Accessories: the mod of the server has others, so there are none here\n");
    s_mateHere = size < 8 || !(bytes[7] & 1);
    s_mateAlive = size >= 8 && (bytes[7] & 2);
    const bool first = s_serverMixing < 0;
    s_serverMixing = bytes[1];
    if (first || s_chosen.empty())
        tellWish(0, 0, std::vector<Choice>());          // "I can read what is in a kit"
    for (const auto& one : s_chosen)
        tellWish(one.first >> 8, one.first & 0xFF, one.second);
}

void tellWish(int team, int place, const std::vector<Choice>& choices)
{
    Asked asked;
    asked.team = team;
    asked.place = place;
    for (const Choice& choice : choices)
        if (const world::IObjectTemplate* const wanted = templateOf(choice.item))
        {
            const AskedThing thing = { choice.slot, wanted->getId(), numbersOf(choice.with) };
            asked.things.push_back(thing);
        }
    tell(kWishBlock, writeAsked(asked));
}

// To the server, when it knows of all this.
void tell(unsigned int number, const std::vector<unsigned char>& bytes)
{
#if !DEDICATED                                  // a server has nobody to ask for, and GameClient.cpp is not in it
    GameClient* const client = game && s_serverMixing >= 0 ? static_cast<GameClient*>(static_cast<IGameClient*>(game->queryInterface(IID_IGameClient))) : 0;
    if (client)
        client->sendBlock(number, &bytes[0], static_cast<int>(bytes.size()));
#else
    (void)number;
    (void)bytes;
#endif
}

bool wishReceived(world::IPlayer* player, const void* data, unsigned int size)
{
    Asked asked;
    if (!readAsked(static_cast<const unsigned char*>(data), size, asked))
        return false;
    std::vector<Choice> choices;
    for (const AskedThing& thing : asked.things)
    {
        const world::IObjectTemplate* const wanted = world::objectTemplateManager->getTemplate(thing.number);
        const Choice choice = { thing.slot, wanted ? wanted->getName() : std::string(), namesOf(thing.with) };
        choices.push_back(choice);              // whether he may have it is asked when the kit is made
    }
    if (asked.team)
        wish(player, asked.team, asked.place, choices);
    return true;
}

} // namespace kits
} // namespace hfe
} // namespace dice
