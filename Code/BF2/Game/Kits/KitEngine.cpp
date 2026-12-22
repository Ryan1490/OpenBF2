// [CHOSEN, not recovered] See KitEngine.h.
#include "KitEngine.h"
#include "KitContents.h"

#include "../GameClient/GameClient.h"
#include "../GameServer/GameServer.h"
#include "../IGame.h"
#include "../IGameLogic.h"
#include "../Objects/Game/Kit.h"
#include "../Objects/Game/KitTemplate.h"
#include "../Objects/IItemTemplate.h"
#include "../Objects/IObjectTemplate.h"
#include "../Objects/IPlayer.h"
#include "../Objects/ISoldier.h"
#include "../../Scene/Object/ObjectTypes/Base/ObjectTemplateManager.h"
#include "../../Core/Ids.h"
#include "../../Core/System.h"
#include "../../IO/File/FileManager.h"
#include "../../IO/Stream/IStream.h"
#include "../../Scene/Object/PlayerManager.h"

#include <algorithm>
#include <cctype>
#include <cstdio>

namespace dice {
namespace hfe {

extern IGameLogic* gameLogic;
extern IGame*      game;

namespace kits {

namespace {

const int kSides = 2, kClasses = 7;

} // anonymous namespace

static void tellWish(int team, int place, const std::vector<Choice>& choices);

namespace {

struct Wishes
{
    Wishes() : since(-1.0) {}

    std::map<int, std::vector<Choice>> of;      // (team << 8) + class
    double                             since;   // the last one
};

const unsigned char kVersion = 1;

int                 s_mixing = AsTheMod;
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
                std::fprintf(stderr, "Kits: %s, %s\n", path.c_str(), complaint.c_str());
            for (const Offer& offer : file.offers)
                if (!templateOf(offer.item))
                    std::fprintf(stderr, "Kits: %s, %s is not in this mod: left out\n", path.c_str(), offer.item.c_str());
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
            count += thing.objectTemplate == wanted;
    }
    return count;
}

} // anonymous namespace

// Somebody else's server: false for the one in this program.
bool isGuest() { return gameLogic && !gameLogic->isServer(); }

GameServer* server()
{
    return game ? static_cast<GameServer*>(static_cast<IGameServer*>(game->queryInterface(IID_IGameServer))) : 0;
}

int mixing() { return isGuest() ? (std::max)(0, s_serverMixing) : s_mixing; }

void setMixing(int value)
{
    const int before = s_mixing;
    s_mixing = value < AsTheMod || value > Everything ? AsTheMod : value;
    if (s_mixing != before && !isGuest() && server())
        server()->tellKitRules(-1);
}

void levelBegins()
{
    s_listed = false;
    s_kits.clear();
    s_files.clear();
    s_serverMixing = isGuest() ? s_serverMixing : -1;
    s_wishes.clear();                           // the other level has other armies; each player tells his own again
    s_chosen.clear();
}

void playerLeft(int id) { s_wishes.erase(id); }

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

const world::IObjectTemplate* templateOf(const std::string& item)
{
    const world::IObjectTemplate* const found = world::objectTemplateManager ? world::objectTemplateManager->getTemplate(item) : 0;
    return found && const_cast<world::IObjectTemplate*>(found)->queryInterface(world::IID_IItemTemplate) ? found : 0;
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
    const double now = g_system ? g_system->getWallClockTime() : 0.0;
    if (his.since >= 0.0 && now >= his.since && now - his.since < 0.2)
        return false;
    his.since = now;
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
    const int team = player->getTeam(), place = player->getKit();
    const std::vector<Choice> wanted = wishOf(player->getId(), team, place);
    const Kit* const own = wanted.empty() ? 0 : kitOf(team, place);
    if (!own)
        return;
    const File* const file = fileOf(team, place);
    const std::vector<Choice> given = accepted(*own, offersFor(team, place), file ? file->maxWeight : 0.0, wanted,
        [&](const std::string& item) { return carried(team, item); },
        [&](const Offer& offer) { return offer.level == 0 || player->isUnlocked(offer.place, team, offer.level); });
    std::vector<Thing> things;
    for (const Choice& choice : given)
    {
        const Thing thing = { choice.slot, templateOf(choice.item) };
        things.push_back(thing);
    }
    if (things.empty())
        return;
    dress(*static_cast<world::Kit*>(object), things);
    if (server())
        server()->tellKit(object);
    std::fprintf(stderr, "Kits: player %d, %s with %s\n", player->getId(), own->name.c_str(), textOf(given).c_str());
}

void beforePickup(world::IObject* object, world::IPlayer* player)
{
    if (!object || !player || contentsOf(object).empty() || player->getIsAIPlayer() || !server() || server()->knowsKits(player->getId()))
        return;
    dress(*static_cast<world::Kit*>(object), std::vector<Thing>());
    server()->tellKit(object);
}

// Bytes: the version, then one for the rule.
std::vector<unsigned char> rulesMessage()
{
    std::vector<unsigned char> block(1, kVersion);
    block.push_back(static_cast<unsigned char>(s_mixing));
    return block;
}

void rulesReceived(const void* data, unsigned int size)
{
    const unsigned char* const bytes = static_cast<const unsigned char*>(data);
    if (!bytes || size < 2 || bytes[0] < 1 || bytes[1] > Everything || !isGuest())
        return;
    const bool first = s_serverMixing < 0;
    s_serverMixing = bytes[1];
    if (first || s_chosen.empty())
        tellWish(0, 0, std::vector<Choice>());          // "I can read what is in a kit"
    for (const auto& one : s_chosen)
        tellWish(one.first >> 8, one.first & 0xFF, one.second);
}

// Bytes: the version, the side, the class, how many; for each the place and the number of the template, the lowest byte first.
void tellWish(int team, int place, const std::vector<Choice>& choices)
{
#if !DEDICATED                                  // a server has nobody to ask for, and GameClient.cpp is not in it
    GameClient* const client = game && s_serverMixing >= 0 ? static_cast<GameClient*>(static_cast<IGameClient*>(game->queryInterface(IID_IGameClient))) : 0;
    if (!client)
        return;
    std::vector<unsigned char> block(1, kVersion);
    block.push_back(static_cast<unsigned char>(team));
    block.push_back(static_cast<unsigned char>(place));
    block.push_back(0);
    for (const Choice& choice : choices)
        if (const world::IObjectTemplate* const wanted = block[3] < kLastSlot ? templateOf(choice.item) : 0)
        {
            block.push_back(static_cast<unsigned char>(choice.slot));
            for (int shift = 0; shift < 32; shift += 8)
                block.push_back(static_cast<unsigned char>(wanted->getId() >> shift));
            ++block[3];
        }
    client->sendBlock(kWishBlock, &block[0], static_cast<int>(block.size()));
#else
    (void)team;
    (void)place;
    (void)choices;
#endif
}

bool wishReceived(world::IPlayer* player, const void* data, unsigned int size)
{
    const unsigned char* const bytes = static_cast<const unsigned char*>(data);
    if (!bytes || size < 4 || bytes[0] < 1 || bytes[3] > kLastSlot || size < 4u + 5u * bytes[3])
        return false;
    std::vector<Choice> choices;
    for (int i = 0; i < bytes[3]; ++i)
    {
        const unsigned char* const one = bytes + 4 + 5 * i;
        const unsigned int number = one[1] | (one[2] << 8) | (one[3] << 16) | (static_cast<unsigned int>(one[4]) << 24);
        const world::IObjectTemplate* const wanted = world::objectTemplateManager->getTemplate(number);
        const Choice choice = { one[0], wanted ? wanted->getName() : std::string() };
        choices.push_back(choice);              // whether he may have it is asked when the kit is made
    }
    if (bytes[1])
        wish(player, bytes[1], bytes[2], choices);
    return true;
}

} // namespace kits
} // namespace hfe
} // namespace dice
