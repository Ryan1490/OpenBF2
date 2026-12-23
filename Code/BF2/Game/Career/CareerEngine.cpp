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
#include "../GameLogic/ScoreSystem/ScoreManager.h"
#include "../GameLogic/ServerGameLogic.h"
#include "../GraphicsSettingsEngine.h"
#include "../IGameLogic.h"
#include "../Kits/KitEngine.h"
#include "../LocalProfileManager.h"
#include "../Objects/IPlayer.h"

#include <algorithm>
#include <cstdio>

namespace dice {
namespace hfe {

extern ClassManager* classManager;
namespace world { extern IBase* scoreManager; }

namespace career {

namespace {

const char kFile[] = "OpenBF2Career.txt", kBefore[] = "OpenBF2Career.before.txt";
const char kRules[] = "Menu/Career.con";    // of the mod
const double kKept = 20.0;                  // seconds between two writings
const int kPromotion = 38;                  // of ECHud: the picture, the words and the voice of the original game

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
    s.written = g_system ? g_system->getExactTime() : 0.0;
    graphics::keepProfileText(kFile, career::write(s.record));
}

// The record of the profile that is chosen now. Another player's is written before.
bool ready()
{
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
        for (const std::string& complaint : complaints)
            std::fprintf(stderr, "Career: %s, %s\n", kRules, complaint.c_str());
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

bool open(int place)
{
    if (!ready() || !career::open(s.rules, s.record, place, highest(place)))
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
    s.record = Record();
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
    }
    else if (status == GameStatus_EndGame && !s.ended)
    {
        s.ended = true;
        world::IScoreManager* const scores = static_cast<world::IScoreManager*>(world::scoreManager);
        ++s.record.rounds;
        s.record.won += scores && scores->getWinner() == player->getTeam() ? 1 : 0;
        s.record.best = (std::max)(s.record.best, s.meter.round().points);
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

} // namespace career
} // namespace hfe
} // namespace dice

#endif // !DEDICATED
