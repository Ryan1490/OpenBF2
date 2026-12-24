// [CHOSEN, not recovered] See ModernMenuCareer.h and docs/career.md.
#include "../../Core/BuildConfig.h"

#if !DEDICATED && defined(_WIN32)

#include "ModernMenuCareer.h"

#include "../../Game/Arsenal/WeaponReader.h"
#include "../../Game/Career/CareerEngine.h"
#include "../../Game/Career/Shelf.h"
#include "../../Game/GraphicsSettingsEngine.h"
#include "../../Game/IGame.h"
#include "../../Game/IGameLogic.h"
#include "../../Game/Kits/KitEngine.h"
#include "../../Game/Objects/IPlayer.h"
#include "../../Game/Pages/PageContents.h"
#include "../../IO/File/FileManager.h"
#include "../../Scene/Object/PlayerManager.h"

#include <algorithm>

namespace dice {
namespace hfe {
namespace modern {
namespace careering {

namespace {

const char kShelf[] = "OpenBF2CareerWeapons.txt";       // of the profile

struct State
{
    std::string   mod, text;                            // whose weapons `shelf` has, and out of which file
    career::Shelf shelf;
    bool          read = false;
    std::string   level;                                // of the last look at the kits
    unsigned      looks = 0;                            // that have changed something
} s;

const career::Shelf& shelf(const std::string& mod)
{
    std::string text;
    graphics::profileText(kShelf, text);
    if (!s.read || text != s.text || mod != s.mod)
    {
        s.read = true;
        s.text = text;
        s.mod = mod;
        s.shelf = career::find(text, mod);
        ++s.looks;
    }
    return s.shelf;
}

std::string image(const std::string& path)              // of the menu that every mod has; empty: this one has none
{
    const std::string whole = pages::contents().word("career.pictures") + path;
    return io::fileManager && io::fileManager->fileExists(whole) ? "game:" + whole : std::string();
}

// The clear one of the menu; a mod without it has at least that of the HUD.
std::string rankPicture(const spawning::Help& help, int rank)
{
    const std::string own = image("ranks/front/rank_" + std::to_string(rank) + ".png");
    std::string ofHud = pages::contents().word("career.rankPicture");              // ## is the rank with two figures
    if (ofHud.find("##") != std::string::npos)
        ofHud.replace(ofHud.find("##"), 2, (rank < 10 ? "0" : "") + std::to_string(rank));
    return !own.empty() ? own : help.picture(ofHud);
}

std::string awardPicture(const career::Award& award, int level)         // the page makes one that he has not a pale one
{
    const std::string name = std::string("awards/front/") + (award.kind == career::Ribbon ? "Ribbons/" : "") + "AWARD_NAME_" + std::to_string(award.id);
    const std::string own = award.kind == career::Badge ? image(name + "_" + std::to_string(level) + ".png") : std::string();
    return !own.empty() ? own : image(name + ".png");
}

std::string calledAs(const std::string& level)       // "dalian_plant": "Dalian Plant"
{
    std::string name = level;
    for (std::size_t i = 0; i < name.size(); ++i)
    {
        name[i] = name[i] == '_' ? ' ' : name[i];
        if ((i == 0 || name[i - 1] == ' ') && name[i] >= 'a' && name[i] <= 'z')
            name[i] = static_cast<char>(name[i] - 32);
    }
    return name;
}

modernmenu::CareerAward awardOf(const career::Award& award, const career::Service& service, const spawning::Help& help)
{
    modernmenu::CareerAward shown;
    shown.id = award.id;
    shown.kind = award.kind;
    const std::string id = std::to_string(award.id);
    const auto has = service.has.find(award.id);
    shown.has = has == service.has.end() ? 0 : static_cast<int>(has->second.size());
    shown.about = help.text("AWARD_DESCRIPTION_" + id, "");
    for (std::size_t i = 0; i < award.levels.size(); ++i)
    {
        const int level = static_cast<int>(i) + 1;
        modernmenu::CareerLevel one;
        one.name = help.text("AWARD_Name_" + id + (award.kind == career::Badge ? "_" + std::to_string(level) : ""), id);
        one.has = shown.has >= level;
        one.picture = awardPicture(award, level);
        if (one.has)
        {
            one.day = has->second[i].day;
            one.place = calledAs(has->second[i].place);
        }
        for (const career::Need& need : award.levels[i])
        {
            modernmenu::CareerNeed told;
            told.badges = need.badges;
            told.count = need.badges ? "" : career::countName(need.count);
            told.time = !need.badges && career::isTime(need.count);
            told.round = need.round;
            told.least = need.least;
            long now = 0, least = 0;
            told.part = career::part(std::vector<career::Need>(1, need), service, now, least);
            told.now = now;
            told.least = need.badges ? least : need.least;
            one.needs.push_back(told);
        }
        shown.levels.push_back(one);
    }
    return shown;
}

} // anonymous namespace

unsigned version() { return career::version() + s.looks; }

modernmenu::CareerScreen screen(const spawning::Help& help, const std::string& mod)
{
    modernmenu::CareerScreen shown;
    const career::Now now = hfe::career::now();
    shown.there = now.there;
    if (!shown.there)
        return shown;
    shown.rank = now.rank;
    for (int rank = 0; rank < career::kRanks; ++rank)
    {
        modernmenu::CareerRank one;
        one.name = help.text("RANK_" + std::to_string(rank), std::to_string(rank));
        one.picture = rankPicture(help, rank);
        one.points = career::pointsOf(now.rules, rank);
        one.opens = now.rules.unlocks[rank];
        shown.ranks.push_back(one);
    }
    shown.points = now.record.all.points;
    shown.toOpen = now.toOpen;
    shown.opened = career::opened(now.record);
    shown.teamwork = now.record.all.teamwork;
    shown.kills = now.record.all.kills;
    shown.deaths = now.record.all.deaths;
    shown.rounds = now.record.rounds;
    shown.won = now.record.won;
    shown.best = now.record.best;
    shown.hours = now.record.all.seconds / 3600.0;
    shown.ofRound = now.round.points;
    long recent = 0;
    for (const long points : now.service.recent)
        recent += points;
    if (recent > 0 && now.rank + 1 < career::kRanks)
        shown.roundsLeft = std::max(1L, (career::pointsOf(now.rules, now.rank + 1) - shown.points) * static_cast<long>(now.service.recent.size()) / recent);

    const auto last = [&now](career::Count count) { return now.service.counted.of[count].last; };
    shown.lastPlace = calledAs(now.service.round.place);
    shown.lastDay = now.service.round.day;
    shown.lastSeconds = now.service.seconds;
    shown.lastPoints = now.service.recent.empty() ? 0 : now.service.recent.back();
    for (const std::string& name : pages::contents().list("career.last"))
    {
        const int count = career::countNamed(name);
        if (count >= 0 && last(static_cast<career::Count>(count)) > 0)
            shown.last.push_back(std::make_pair(name, last(static_cast<career::Count>(count))));
    }

    for (const career::Award& award : now.book.awards)
        shown.awards.push_back(awardOf(award, now.service, help));
    for (const career::Fresh& fresh : career::soon(now.book, now.service, 3))
        for (std::size_t i = 0; i < now.book.awards.size(); ++i)
            if (now.book.awards[i].id == fresh.id)
                shown.soon.push_back(std::make_pair(static_cast<int>(i), fresh.level));

    for (int i = 0; i < career::CountEnd; ++i)
        if (now.service.counted.of[i].all > 0)
            shown.counted[career::countName(i)] = now.service.counted.of[i].all;

    const career::Shelf& known = shelf(mod);
    for (int place = 0; place < career::kClasses; ++place)
    {
        const career::ShelfClass& from = known.classes[place];
        modernmenu::CareerClass one;
        one.name = from.name;
        one.icon = from.icon;
        one.opened = now.record.levels[place];
        for (const career::ShelfGun& gun : from.guns)
        {
            modernmenu::CareerGun own;
            own.id = gun.id;
            own.name = gun.name;
            own.icon = gun.icon;
            own.level = gun.level;
            own.facts = gun.facts;
            const auto with = now.service.with.find(gun.id);
            own.kills = with == now.service.with.end() ? 0 : with->second;
            for (std::size_t i = 0; i < gun.fits.size(); ++i)
                own.fits.push_back({ gun.fits[i].name, gun.fits[i].icon, career::forAccessory(now.book, static_cast<int>(i)) });
            one.guns.push_back(own);
        }
        shown.classes.push_back(one);
    }
    for (const auto& one : now.service.with)            // the weapons that he likes most
    {
        std::string name = spawning::plainName(one.first), icon;
        for (const career::ShelfClass& from : known.classes)
            for (const career::ShelfGun& gun : from.guns)
                if (gun.id == one.first)
                    name = gun.name, icon = gun.icon;
        shown.weapons.push_back({ name, icon, one.second });
    }
    std::stable_sort(shown.weapons.begin(), shown.weapons.end(), [](const modernmenu::CareerFit& a, const modernmenu::CareerFit& b) { return a.least > b.least; });
    if (shown.weapons.size() > 5)
        shown.weapons.resize(5);
    return shown;
}

void remember(const spawning::Help& help, const std::string& mod)
{
    const std::string level = game && gameLogic ? game->getCurrentMapName() : std::string();
    const world::IPlayer* const player = world::playerManager ? world::playerManager->getLocalHumanPlayer() : 0;
    const int team = player ? player->getTeam() : 0;
    if (level.empty())
        s.level.clear();
    if (level.empty() || (team != 1 && team != 2) || s.level == level + (team == 1 ? "/1" : "/2"))
        return;
    s.level = level + (team == 1 ? "/1" : "/2");
    career::Shelf shelf;
    for (int place = 0; place < career::kClasses; ++place)
    {
        std::vector<kits::Offer> guns;
        const std::vector<kits::Offer> offers = kits::offersFor(team, place);
        int slot = 3;                                   // the weapon of the class
        for (const kits::Offer& offer : offers)
            if (offer.level > 0 && offer.place == place)
                slot = offer.slot, guns.push_back(offer);
        for (const kits::Offer& offer : offers)
            if (offer.own && offer.level == 0 && offer.slot == slot)
                guns.push_back(offer);
        std::stable_sort(guns.begin(), guns.end(), [](const kits::Offer& a, const kits::Offer& b) { return a.level < b.level; });
        career::ShelfClass& one = shelf.classes[place];
        for (const kits::Offer& offer : guns)
        {
            career::ShelfGun gun;
            gun.id = offer.item;
            std::transform(gun.id.begin(), gun.id.end(), gun.id.begin(), [](char letter) { return static_cast<char>(letter >= 'A' && letter <= 'Z' ? letter + 32 : letter); });
            gun.name = spawning::weaponName(offer.item, help);
            gun.icon = spawning::weaponPicture(offer.item, help);
            gun.level = offer.level;
            gun.facts = arsenal::factsOf(kits::templateOf(offer.item), 3 - team);
            for (const kits::Accessory* const fit : kits::accessoriesFor(offer.item))
                if (fit->type != "camo")
                    gun.fits.push_back({ fit->name, fit->title, fit->icon });
            one.guns.push_back(gun);
        }
        one.name = spawning::classCalled(team, place, help, one.icon);
    }
    std::string text;
    graphics::profileText(kShelf, text);
    const std::string now = shelf.any() ? career::keep(text, mod, shelf) : text;
    if (now != text)
        graphics::keepProfileText(kShelf, now);
}

bool open(int place, const std::string& mod)
{
    if (place < 0 || place >= career::kClasses)
        return false;
    int most = 0;
    for (const career::ShelfGun& gun : shelf(mod).classes[place].guns)
        most = std::max(most, gun.level);
    return career::open(place, most);
}

} // namespace careering
} // namespace modern
} // namespace hfe
} // namespace dice

#endif // !DEDICATED && _WIN32
