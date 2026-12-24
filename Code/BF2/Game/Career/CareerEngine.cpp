// [CHOSEN, not recovered] See CareerEngine.h.
#include "../../Core/BuildConfig.h"

#if !DEDICATED

#include "CareerEngine.h"

#include "../../Core/ClassManager.h"
#include "../../Core/EventManager.h"
#include "../../Core/System.h"
#include "../../IO/File/FileManager.h"
#include "../../Scene/Object/PlayerManager.h"
#include "../../Scene/Object/PlayerScoreData.h"
#include "../../Scene/Object/ObjectTypes/Game/IPlayerControlObject.h"
#include "../GameLogic/ScoreSystem/ScoreManager.h"
#include "../GameLogic/ServerGameLogic.h"
#include "../GraphicsSettingsEngine.h"
#include "../IGame.h"
#include "../IGameLogic.h"
#include "../Kits/KitEngine.h"
#include "../Kits/WeaponVariants.h"
#include "../LocalProfileManager.h"
#include "../Objects/ControlPointTemplate.h"
#include "../Objects/IControlPoint.h"
#include "../Objects/IObject.h"
#include "../Objects/IObjectTemplate.h"
#include "../Objects/IPlayer.h"
#include "../Objects/IPlayerControlObjectTemplate.h"
#include "../Objects/VehicleHudCompTemplate.h"
#include "../Functions/FunctionEngine.h"
#include "../Functions/ModLog.h"
#include "../Pages/PageContents.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <ctime>

namespace dice {
namespace hfe {

extern ClassManager* classManager;
namespace world { extern IBase* scoreManager; }

namespace career {

namespace {

const char kFile[] = "OpenBF2Career.txt", kBefore[] = "OpenBF2Career.before.txt";
const char kAwards[] = "OpenBF2Awards.txt", kAwardsBefore[] = "OpenBF2Awards.before.txt";
const char kRules[] = "Menu/Career.con";    // of the mod
const double kKept = 20.0;                  // seconds between two writings
const int kPromotion = 38, kAward = 39;     // of ECHud: the picture, the words and the voice of the original game
const std::size_t kEnough = 8;              // players in a round, before it has a first, a second and a third
const double kWhole = 300.0;                // seconds that he has to have played of it

struct State
{
    std::string profile;                    // whose record this is
    Record      record;
    Rules       rules;
    bool        ruled = false;
    Meter       meter;
    long        rest = 0;                   // of the points, in hundredths, where the mod gives a share of them
    bool        ended = false, changed = false;
    double      looked = 0.0, written = 0.0;
    Service     service;
    Book        book = standardBook();
    double      rests[CountEnd] = {};       // of the seconds that are counted
    std::map<unsigned int, int> flags;      // whose each of them was at the last look
    bool        falls = false;              // under a parachute
    unsigned    version = 1;
} s;

std::string profileNow()
{
    ILocalProfileManager* const profiles = graphics::profileChosen() ? static_cast<ILocalProfileManager*>(
        classManager->getSingleton(std::string("LocalProfileManager"))) : 0;
    const LocalProfile* const profile = profiles ? profiles->getCurrentProfile() : 0;
    return profile ? profile->name : std::string();
}

void write()
{
    s.changed = false;
    ++s.version;
    s.written = g_system ? g_system->getExactTime() : 0.0;
    graphics::keepProfileText(kFile, career::write(s.record));
    graphics::keepProfileText(kAwards, career::write(s.service));
}

// The record of the profile that is chosen now. Another player's is written before.
bool ready()
{
    if (!functions::on(functions::PagesCareer))
        return false;
    if (!s.ruled)
    {
        s.ruled = true;                     // the mod stays the same while the program runs
        std::string text;
        io::IStream* const file = io::fileManager && io::fileManager->fileExists(kRules)
            ? io::fileManager->open(kRules, io::FILEMODE_READ, static_cast<io::FileAccess>(0), 0) : 0;
        const int size = file ? file->getAvailableBytes() : 0;
        if (size > 0 && size < 1024 * 1024)
        {
            text.resize(static_cast<std::size_t>(size));
            text.resize(file->read(&text[0], static_cast<unsigned int>(size)));
        }
        if (file)
            file->release();
        std::vector<std::string> complaints;
        readRules(text, s.rules, complaints);
        readBook(text, s.book, complaints);
        for (const std::string& complaint : complaints)
            modlog::wrong("Career: %s, %s", kRules, complaint.c_str());
    }
    const std::string profile = profileNow();
    if (profile == s.profile)
        return !profile.empty();
    s.profile = profile;
    s.record = Record();
    s.meter.begins();
    s.rest = 0;
    s.changed = s.ended = false;
    std::string text;
    if (!profile.empty() && graphics::profileText(kFile, text) && !text.empty() && !read(text, s.record))
        std::fprintf(stderr, "Career: %s of %s cannot be read, it begins anew\n", kFile, profile.c_str());
    s.service = Service();
    ++s.version;
    if (!profile.empty() && graphics::profileText(kAwards, text) && !text.empty() && !read(text, s.service))
        std::fprintf(stderr, "Career: %s of %s cannot be read, it begins anew\n", kAwards, profile.c_str());
    return !profile.empty();
}

world::IPlayer* self() { return world::playerManager ? world::playerManager->getLocalHumanPlayer() : 0; }
bool hosts() { return gameLogic && gameLogic->isServer(); }

void apply()
{
    if (!hosts() || !self() || kits::unlocks() != kits::OfCareer)
        return;
    std::map<int, int> unlocks[2];
    static_cast<ServerGameLogic*>(gameLogic)->setUnlocks(self(), unlocks);      // which asks unlocksOf()
}

Numbers told(const world::PlayerScoreData& score)
{
    Numbers now;
    now.points = score.m_score;
    now.teamwork = score.m_field04;         // the names that PythonHost.cpp gives them: rplScore, deaths, kills, TKs
    now.deaths = score.m_field10;
    now.kills = score.m_field14;
    now.teamKills = score.m_field18;
    return now;
}

// ---- what is counted for the awards
void count(Count what, double more)
{
    if (!isTime(what))
    {
        s.service.counted.add(what, static_cast<long>(more));
        return;
    }
    s.rests[what] += more;
    const long whole = static_cast<long>(s.rests[what]);
    s.rests[what] -= whole;
    s.service.counted.add(what, whole);
}

// As the files of the vehicle say it: of ObjectTemplate.vehicleHud.vehicleType, or of ObjectTemplate.setVehicleType for a weapon that stands somewhere.
enum Seat { OnFoot, Armour, Heli, Air, AntiAir, Ground, Light };

Seat seatOf(const world::IObject* vehicle)
{
    const world::IObject* const whole = vehicle ? world::getRootParent(const_cast<world::IObject*>(vehicle)) : 0;
    world::IObjectTemplate* const made = whole ? const_cast<world::IObjectTemplate*>(whole->getTemplate()) : 0;
    if (!made || made->getClassID() == world::CID_SoldierTemplate)
        return OnFoot;
    world::IPlayerControlObjectTemplate* const seat = static_cast<world::IPlayerControlObjectTemplate*>(made->queryInterface(world::IID_IPlayerControlObjectTemplate));
    const int stands = seat ? seat->getVehicleType() : -1;
    if (stands == 8)                        // VTAAGun
        return AntiAir;
    if (stands == 9 || stands == 19)        // VTStationaryMG, VTATGun
        return Ground;
    world::VehicleHudCompTemplate* const hud = static_cast<world::VehicleHudCompTemplate*>(made->queryComponent(world::IID_IVehicleHudCompTemplate));
    static const Seat kSeats[] = { Armour, Armour, Heli, Light, Air, AntiAir, Light };
    const int type = hud ? hud->getVehicleType() : -1;
    return type >= 0 && type < 7 ? kSeats[type] : OnFoot;
}

// At the wheel, with one of his own side in another place of it.
bool drives(const world::IPlayer& player, const world::IObject* vehicle)
{
    world::IObject* const whole = vehicle ? world::getRootParent(const_cast<world::IObject*>(vehicle)) : 0;
    world::IPlayerControlObject* const wheel = whole ? static_cast<world::IPlayerControlObject*>(whole->queryInterface(world::IID_IPlayerControlObject)) : 0;
    if (!wheel || wheel->getOccupingPlayer() != &player || !wheel->getPcos())
        return false;
    for (const auto& one : *wheel->getPcos())
        if (one.second && one.second->getOccupingPlayer() && one.second->getOccupingPlayer() != &player && one.second->getOccupingPlayer()->getTeam() == player.getTeam())
            return true;
    return false;
}

std::string lower(std::string text)
{
    for (char& one : text)
        one = static_cast<char>(one >= 'A' && one <= 'Z' ? one + 32 : one);
    return text;
}

int sideOf(int team)                        // 0 US, 1 MEC, 2 China, 3 Europe: the four that the awards of the game know; contents.con has the name of gameLogic.setTeamName for each
{
    static const char* const kArmies[] = { "us", "mec", "china", "eu" };
    const std::string counts = pages::contents().word("career.army." + lower(gameLogic->getTeamName(team)));
    for (int i = 0; i < 4; ++i)
        if (counts == kArmies[i])
            return i;
    return -1;
}

When today()
{
    When when;
    const std::time_t now = std::time(0);
    if (const std::tm* const day = std::localtime(&now))
        when.day = (day->tm_year + 1900) * 10000 + (day->tm_mon + 1) * 100 + day->tm_mday;
    when.place = game ? lower(game->getCurrentMapName()) : std::string();
    std::replace(when.place.begin(), when.place.end(), ' ', '_');
    return when;
}

// The flags that have come to his side while he stood at them.
void flags(const world::IPlayer& player, const world::IObject* body)
{
    const std::map<unsigned int, world::IObject*>* const points = gameLogic->getControlPointMap();
    std::map<unsigned int, int> now;
    for (const auto& each : points ? *points : std::map<unsigned int, world::IObject*>())
    {
        world::IControlPoint* const flag = each.second ? static_cast<world::IControlPoint*>(each.second->queryInterface(world::IID_IControlPoint)) : 0;
        if (!flag)
            continue;
        const int team = flag->getTeam();
        now[each.first] = team;
        const auto before = s.flags.find(each.first);
        if (!body || before == s.flags.end() || before->second == team || team != player.getTeam())
            continue;
        const Vec3 at = each.second->getAbsolutePosition(), here = body->getAbsolutePosition();
        const float reach = static_cast<const world::ControlPointTemplate*>(each.second->getTemplate())->getRadius();
        if (std::sqrt((at.x - here.x) * (at.x - here.x) + (at.z - here.z) * (at.z - here.z)) <= (std::max)(5.0f, reach))
            count(Flags, 1);
    }
    s.flags = now;
}

void awards(world::IPlayer& player)
{
    static const Book s_known = standardBook();
    for (const Fresh& one : got(s.book, s.service, today()))
    {
        std::fprintf(stderr, "Career: award %d, level %d\n", one.id, one.level);
        s.changed = true;
        s.written = 0.0;                    // now
        // The display of the original game knows those that it has always had.
        if (std::any_of(s_known.awards.begin(), s_known.awards.end(), [&](const Award& award) { return award.id == one.id; }))
        {
            int told[3] = { player.getId(), one.id, one.id < 2000000 ? one.level : 0 };
            eventManager->postEvent(ECHud, kAward, told, 0.0f);
        }
    }
}

// Once in a second of the round that is on.
void looks(world::IPlayer& player, const Numbers& more, double passed)
{
    count(Points, static_cast<double>(more.points));
    count(Teamwork, static_cast<double>(more.teamwork));
    count(Deaths, static_cast<double>(more.deaths));
    count(TimeAll, passed);
    const bool stands = player.getIsAlive() && !player.getIsManDown();
    const world::IObject* const body = stands ? player.getVehicle() : 0;
    flags(player, body);
    const bool falls = body && body->getTemplate() && body->getTemplate()->getClassID() == world::CID_ParachuteTemplate;
    if (falls && !s.falls)
        count(Jumps, 1);
    s.falls = falls;
    if (player.getIsCommander())
        count(TimeCommands, passed);
    else if (player.getIsSquadLeader())
        count(TimeLeads, passed);
    if (player.getSquadId() > 0)
        count(TimeSquad, passed);
    const Seat seat = seatOf(body);
    if (seat == Armour || seat == Heli || seat == Air)
        count(seat == Armour ? TimeArmour : seat == Heli ? TimeHeli : TimeAir, passed);
    if (drives(player, body))
        count(TimeDrives, passed);
    static const Count kOwn[] = { TimeUs, TimeMec, TimeChina, TimeEu };
    const int team = player.getTeam();
    if (team != 1 && team != 2)
        return;
    const int own = sideOf(team), others = sideOf(3 - team);
    if (own >= 0)
        count(kOwn[own], passed);
    if (others == 1 || others == 2 || others == 0)
        count(others == 1 ? TimeAgainstMec : others == 2 ? TimeAgainstChina : TimeAgainstUs, passed);
}

void ends(world::IPlayer& player)
{
    const Numbers round = s.meter.round();
    if (round.seconds >= kWhole)
    {
        std::size_t all = 0, better = 0;
        for (world::IPlayer* const one : world::playerManager->getPlayers())
            if (one && one->getScoreData() && (one->getTeam() == 1 || one->getTeam() == 2))
            {
                ++all;
                better += one != &player && one->getScoreData()->m_score > player.getScoreData()->m_score ? 1 : 0;
            }
        if (all >= kEnough && round.points > 0 && better < 3)
            count(better == 0 ? First : better == 1 ? Second : Third, 1);
        if (round.teamKills <= 0)
            count(CleanRounds, 1);
        s.service.recent.push_back(round.points);
        if (s.service.recent.size() > kRecent)
            s.service.recent.erase(s.service.recent.begin());
    }
    awards(player);
    s.service.counted.ends();
    s.service.round = today();
    s.service.seconds = static_cast<long>(round.seconds);
}

} // anonymous namespace

Now now()
{
    Now is;
    is.there = ready();
    is.record = s.record;
    is.rules = s.rules;
    is.rank = rankOf(s.rules, s.record.all.points);
    is.toOpen = toOpen(s.rules, s.record);
    is.round = s.meter.round();
    is.service = s.service;
    is.book = s.book;
    is.plays = is.there && hosts() && self() && gameLogic->getGameStatus() == GameStatus_Playing;
    return is;
}

int highest(int place)
{
    int most = 0;
    for (int team = 1; team <= 2; ++team)
        if (const kits::Kit* const kit = kits::kitOf(team, place))
            for (const kits::Item& item : kit->items)
                most = (std::max)(most, item.level);
    return most;
}

unsigned version() { return ready() ? s.version : 0; }

bool open(int place, int known)
{
    if (!ready() || !career::open(s.rules, s.record, place, (std::max)(known, highest(place))))
        return false;
    write();
    apply();
    return true;
}

void reset()
{
    if (!ready())
        return;
    graphics::keepProfileText(kBefore, career::write(s.record));
    graphics::keepProfileText(kAwardsBefore, career::write(s.service));
    s.record = Record();
    s.service = Service();
    s.rest = 0;
    write();
    apply();
    if (hosts() && self() && self()->getScoreData())
        const_cast<world::PlayerScoreData*>(self()->getScoreData())->setRank(0, self());
}

bool unlocksOf(world::IPlayer& player, std::map<int, int>* unlocks)
{
    if (kits::unlocks() != kits::OfCareer || &player != self() || !ready())
        return false;
    for (int place = 0; place < kClasses; ++place)
        unlocks[0][place] = unlocks[1][place] = s.record.levels[place];
    return true;
}

void step()
{
    const double at = g_system ? g_system->getExactTime() : 0.0;
    const double passed = at - s.looked;
    if (passed >= 0.0 && passed < 1.0)
        return;
    s.looked = at;
    world::IPlayer* const player = self();
    world::PlayerScoreData* const score = player && !player->getIsAIPlayer() ? const_cast<world::PlayerScoreData*>(player->getScoreData()) : 0;
    if (!score || !hosts() || !ready())
    {
        s.meter.begins();
        return;
    }
    const int status = gameLogic->getGameStatus(), before = rankOf(s.rules, s.record.all.points);
    if (status == GameStatus_Playing)
    {
        s.ended = false;
        Numbers more = s.meter.take(told(*score), passed);
        s.rest += more.points * s.rules.share;
        more.points = s.rest / 100;
        s.rest -= more.points * 100;
        s.record.all.add(more);
        s.changed = true;
        looks(*player, more, (std::min)(passed, 5.0));
        awards(*player);
    }
    else if (status == GameStatus_EndGame && !s.ended)
    {
        s.ended = true;
        world::IScoreManager* const scores = static_cast<world::IScoreManager*>(world::scoreManager);
        ++s.record.rounds;
        s.record.won += scores && scores->getWinner() == player->getTeam() ? 1 : 0;
        s.record.best = (std::max)(s.record.best, s.meter.round().points);
        ends(*player);
        write();
    }
    const int rank = rankOf(s.rules, s.record.all.points);
    if (score->m_rank != rank)
        score->setRank(static_cast<unsigned int>(rank), player);                // what the list of the players shows
    if (rank > before)
    {
        eventManager->postEvent(ECHud, kPromotion, player, 0.0f);
        write();
    }
    if (s.changed && (at - s.written > kKept || at < s.written))
        write();
}

void did(const world::IPlayer& by, Count what)
{
    if (&by == self() && hosts() && ready())
        count(what, 1);
}

void killed(const world::IPlayer& by, const world::IPlayer& whom, const world::IObject* weapon, const world::IObject* vehicle, bool blast)
{
    if (&by != self() || by.getIsAIPlayer() || &whom == &by || whom.getTeam() == by.getTeam() || !hosts() || !ready())
        return;
    count(Kills, 1);
    const int place = by.getKit();
    if (place >= 0 && place < kClasses)
        count(static_cast<Count>(KillsAs0 + place), 1);
    const Seat seat = seatOf(vehicle);
    if (seat != OnFoot)
    {
        static const Count kCounts[] = { Kills, KillsArmour, KillsHeli, KillsAir, KillsAntiAir, KillsGround };
        if (seat <= Ground)
            count(kCounts[seat], 1);
        return;
    }
    const world::IObjectTemplate* const made = weapon ? weapon->getTemplate() : 0;
    if (!made)
        return;
    const kits::What what = kits::whatIs(made);
    const world::IObjectTemplate* const plain = kits::templateOf(what.weapon);
    const int slot = kits::slotOf(plain ? plain : made);
    if (slot == 1)
        count(KillsKnife, 1);
    else if (slot == 2)
        count(KillsPistol, 1);
    else if (blast && slot > 3)             // laid or thrown; what a rifle or a launcher shoots counts for its class
        count(KillsBlast, 1);
    if (slot >= 1)
        ++s.service.with[lower(what.weapon)];
}

bool closed(const std::string& weapon, const std::string& accessory, long& now, long& least)
{
    now = least = 0;
    if (kits::unlocks() != kits::OfCareer || !hosts() || !ready())
        return false;
    int which = 0;
    for (const kits::Accessory* const one : kits::fitting(kits::rack(), weapon))
    {
        if (one->type == "camo")            // a colour does not help anybody
        {
            if (one->name == accessory)
                return false;
            continue;
        }
        if (one->name == accessory)
        {
            const auto with = s.service.with.find(lower(weapon));
            now = with == s.service.with.end() ? 0 : with->second;
            least = forAccessory(s.book, which);
            return now < least;
        }
        ++which;
    }
    return false;
}

} // namespace career
} // namespace hfe
} // namespace dice

#endif // !DEDICATED
