// [CHOSEN, not recovered] Automatic voices for bots. See BotAutoVoice.h and docs/bot-auto-voices.md.
// The guards run in this order and the first refusal drops the message: gate and declaration,
// a body to speak from, a human who can hear it, human priority, chance, the bot's own pauses,
// the team's pause for that message, the same message nearby, the zone's density and the global
// rate.

#include "BotAutoVoice.h"

#include <algorithm>
#include <cstdarg>
#include <cstdio>
#include <cmath>
#include <deque>
#include <list>
#include <map>
#include <vector>

#include "GameLogic.h"
#include "VoiceMessages.h"
#include "../Main/Game.h"
#include "../IGame.h"
#include "../IGameLogic.h"
#include "../Objects/IObject.h"
#include "../Objects/IPlayer.h"
#include "../GameServer/ServerSettings.h"
#include "../../Core/GameLogs.h"
#include "../../Core/System.h"
#include "../../Scene/Object/PlayerManager.h"

namespace dice {
namespace hfe {
namespace botAutoVoice {

namespace {
// The server relay's TCLocalTeam reach: teammates within 100 m, enemies within 15 m. A callout
// is a shout: it is sent only if a human of either team is within g_settings.hearing.

struct Voice
{
    float chance;          // per cent
    float botCooldown;     // seconds between two of this message from one bot
    float teamCooldown;    // seconds between two of this message from one team
};

struct Said
{
    double time;
    Vec3 position;
    int team;
    std::string message;
};

struct Pending
{
    double time;
    int playerId;
    std::string message;
};

struct Settings
{
    bool enabled = false;
    float botCooldown = 8.0f;
    int zoneCount = 1;
    float zoneRadius = 30.0f;
    float zoneSeconds = 4.0f;
    float noRepeatRadius = 50.0f;
    float noRepeatSeconds = 10.0f;
    float maxPerSecond = 2.0f;
    float humanPriority = 3.0f;
    float hearing = 25.0f;              // a team-mate this close hears a callout
    float grenadeRadius = 12.0f;        // a soldier this close to a grenade's first contact
    float friendlyFireRepeat = 10.0f;   // per (victim, attacker)
    float sorryDelay = 1.5f;
    float goodToGoDelay = 2.0f;
};

Settings g_settings;
std::map<std::string, Voice> g_voices;
std::map<int, double> g_botLast;                                   // player id -> last message
std::map<std::pair<int, std::string>, double> g_botMessageLast;    // (player, message)
std::map<std::pair<int, std::string>, double> g_teamMessageLast;   // (team, message)
std::deque<Said> g_said;                                           // recent bot messages
std::deque<Said> g_humanSaid;                                      // recent human messages
std::list<Pending> g_pending;
float g_botFriendlyFire = 0.0f;
float g_playerFriendlyFire = 0.0f;
std::map<std::string, Voice> g_playerVoices;                       // chance, -, cooldown
std::map<std::string, double> g_playerLast;
std::map<std::pair<int, int>, double> g_teamDamageSaid;            // (victim, attacker)
std::map<int, bool> g_botOutside;
double g_outsideChecked = 0.0;
// A frag-grenade throw: its time, then the projectile bound to it, its launch time and warning radius.
struct Throw
{
    double time;                        // the throw (use message)
    const void* projectile;             // the grenade, as IObject*; 0 until launched
    double launched;
    float radius;                       // warning radius
    int moves;                          // ticks watched (AutoVoice.log)
    float closest;                      // closest soldier seen while it came down (AutoVoice.log)
    WeakPtr<world::IObject> object;     // read each server tick: a grenade gets no update of its own
    Vec3 last;
    double lastTime;
};
typedef std::multimap<int, Throw> Throws;                          // thrower id: several in flight
Throws g_throws;
unsigned int g_seed = 0x2545F491u;

// AutoVoice.log beside the working directory (as AutoController.log): every setting read and
// every occasion with what became of it.
bool active() { return g_settings.enabled || !g_voices.empty() || !g_playerVoices.empty(); }

// AutoVoice.log is written only once a mod declares an automatic voice or enables the bots'.
void logLine(const char* format, ...)
{
    if (!active() || !writesGameLogs())
        return;
    static std::FILE* file = 0;
    if (!file)
        file = std::fopen("AutoVoice.log", "w");
    if (!logHasRoom(file))
        return;
    std::fprintf(file, "%9.2f ", WorldPref::getWorldTime());
    va_list args;
    va_start(args, format);
    std::vfprintf(file, format, args);
    va_end(args);
    endLogLine(file);
}

const char* nameOf(world::IPlayer* player)
{
    return player ? (player->getIsAIPlayer() ? "bot" : "human") : "nobody";
}

double now()
{
    return WorldPref::getWorldTime();
}

float distance(const Vec3& a, const Vec3& b)
{
    const float dx = a.x - b.x, dy = a.y - b.y, dz = a.z - b.z;
    return std::sqrt(dx * dx + dy * dy + dz * dz);
}

// 0 <= value < 100.
float roll()
{
    g_seed = g_seed * 1664525u + 1013904223u;
    return static_cast<float>(g_seed >> 8) * (100.0f / 16777216.0f);
}

bool bodyPosition(world::IPlayer* player, Vec3& out)
{
    if (!player || !player->getIsAlive())
        return false;
    world::IObject* const body = player->getVehicle();
    if (!body)
        return false;
    out = body->getAbsolutePosition();
    return true;
}

bool lastWithin(const std::map<std::pair<int, std::string>, double>& map,
                const std::pair<int, std::string>& key, double time, float seconds)
{
    std::map<std::pair<int, std::string>, double>::const_iterator it = map.find(key);
    return it != map.end() && time - it->second < seconds;
}

void forget(double time)
{
    const float keep = std::max(std::max(g_settings.zoneSeconds, g_settings.noRepeatSeconds),
                                std::max(1.0f, g_settings.humanPriority));
    while (!g_said.empty() && time - g_said.front().time > keep)
        g_said.pop_front();
    while (!g_humanSaid.empty() && time - g_humanSaid.front().time > g_settings.humanPriority)
        g_humanSaid.pop_front();
}

// A living human who would hear a TCLocalTeam message from `position`, or the target itself.
bool someoneHears(int team, const Vec3& position, world::IPlayer* target)
{
    if (target)
        return !target->getIsAIPlayer() && target->getIsAlive();
    const std::list<world::IPlayer*>& players = world::playerManager->getPlayers();
    for (std::list<world::IPlayer*>::const_iterator it = players.begin(); it != players.end(); ++it)
    {
        world::IPlayer* const player = *it;
        if (!player || player->getIsAIPlayer())
            continue;
        Vec3 at;
        if (!bodyPosition(player, at))
            continue;
        if (distance(at, position) <= g_settings.hearing)          // a shout: either team
            return true;
    }
    return false;
}

} // namespace

void setEnabled(bool enabled)          { g_settings.enabled = enabled; logLine("autoVoiceEnabled %d", enabled ? 1 : 0); }
void setBotCooldown(float seconds)     { g_settings.botCooldown = std::max(0.0f, seconds); }
void setMaxPerSecond(float count)      { g_settings.maxPerSecond = std::max(0.0f, count); }
void setHearing(float metres)          { g_settings.hearing = std::max(0.0f, metres); logLine("autoVoiceHearing %.0f", g_settings.hearing); }
void setGrenadeRadius(float metres)    { g_settings.grenadeRadius = std::max(0.0f, metres); logLine("autoVoiceGrenadeRadius %.0f", g_settings.grenadeRadius); }
void setFriendlyFireRepeat(float s)    { g_settings.friendlyFireRepeat = std::max(0.0f, s); }
void setSorryDelay(float seconds)      { g_settings.sorryDelay = std::max(0.0f, seconds); }
void setGoodToGoDelay(float seconds)   { g_settings.goodToGoDelay = std::max(0.0f, seconds); }
float goodToGoDelay()                  { return g_settings.goodToGoDelay; }
void setHumanPriority(float seconds)   { g_settings.humanPriority = std::max(0.0f, seconds); }

void setZone(int count, float radius, float seconds)
{
    g_settings.zoneCount = std::max(0, count);
    g_settings.zoneRadius = std::max(0.0f, radius);
    g_settings.zoneSeconds = std::max(0.0f, seconds);
}

void setNoRepeat(float radius, float seconds)
{
    g_settings.noRepeatRadius = std::max(0.0f, radius);
    g_settings.noRepeatSeconds = std::max(0.0f, seconds);
}

void addVoice(const std::string& message, float chance, float botCooldown, float teamCooldown)
{
    Voice voice;
    voice.chance = std::min(100.0f, std::max(0.0f, chance));
    voice.botCooldown = std::max(0.0f, botCooldown);
    voice.teamCooldown = std::max(0.0f, teamCooldown);
    g_voices[message] = voice;
    logLine("addAIAutoVoice %s chance %.0f bot %.1f team %.1f", message.c_str(), voice.chance,
            voice.botCooldown, voice.teamCooldown);
}

void setBotFriendlyFireDamage(float percent)    { g_botFriendlyFire = std::max(0.0f, percent); }
void setPlayerFriendlyFireDamage(float percent) { g_playerFriendlyFire = std::max(0.0f, percent); }
float playerFriendlyFireDamage()                { return g_playerFriendlyFire; }

void addPlayerVoice(const std::string& message, float chance, float cooldown)
{
    Voice voice;
    voice.chance = std::min(100.0f, std::max(0.0f, chance));
    voice.botCooldown = 0.0f;
    voice.teamCooldown = std::max(0.0f, cooldown);
    g_playerVoices[message] = voice;
    logLine("addAutoVoice %s chance %.0f cooldown %.1f", message.c_str(), voice.chance, voice.teamCooldown);
}

bool handles(const std::string& message)
{
    return g_settings.enabled && g_voices.find(message) != g_voices.end();
}

namespace { bool sayChecked(world::IPlayer* bot, const std::string& message, world::IPlayer* target,
                            const char*& why); }

bool say(world::IPlayer* bot, const std::string& message, world::IPlayer* target)
{
    if (Game::everybodyGoes())
        return false;                               // docs/retail-fixes.md, "No cries as a match is left"
    const char* why = "sent";
    const bool sent = sayChecked(bot, message, target, why);
    logLine("bot %d %s: %s", bot ? bot->getId() : -1, message.c_str(), why);
    return sent;
}

namespace {
bool sayChecked(world::IPlayer* bot, const std::string& message, world::IPlayer* target, const char*& why)
{
    if (!handles(message) || !bot || !bot->getIsAIPlayer() || !game || !gameLogic)
    { why = g_settings.enabled ? "not declared" : "autoVoiceEnabled 0"; return false; }
    const Voice& voice = g_voices.find(message)->second;

    int messageId = -1;
    const std::string none;
    if (!static_cast<GameLogic*>(gameLogic)->getVoiceMessages()->namesToIds(
            &messageId, 0, 0, message, none, none))
    { why = "unknown message in the mod"; return false; }                                             // not in the mod's voices

    Vec3 position;
    if (!bodyPosition(bot, position))
    { why = "no body"; return false; }
    const int team = bot->getTeam();
    if (target && target->getIsAIPlayer())
        target = 0;                                               // no one to hear TCPlayer
    if (!someoneHears(team, position, target))
    { why = "no human in range"; return false; }

    const double time = now();
    forget(time);

    for (std::deque<Said>::const_iterator it = g_humanSaid.begin(); it != g_humanSaid.end(); ++it)
        if (distance(it->position, position) <= g_settings.zoneRadius)
        { why = "human priority"; return false; }

    if (roll() >= voice.chance)
    { why = "chance"; return false; }

    std::map<int, double>::const_iterator last = g_botLast.find(bot->getId());
    if (last != g_botLast.end() && time - last->second < g_settings.botCooldown)
    { why = "bot cooldown"; return false; }
    if (lastWithin(g_botMessageLast, std::make_pair(bot->getId(), message), time, voice.botCooldown))
    { why = "bot message cooldown"; return false; }
    if (lastWithin(g_teamMessageLast, std::make_pair(team, message), time, voice.teamCooldown))
    { why = "team cooldown"; return false; }

    int inZone = 0, inSecond = 0;
    for (std::deque<Said>::const_iterator it = g_said.begin(); it != g_said.end(); ++it)
    {
        const float away = distance(it->position, position);
        if (it->message == message && away <= g_settings.noRepeatRadius
            && time - it->time < g_settings.noRepeatSeconds)
        { why = "said nearby"; return false; }
        if (away <= g_settings.zoneRadius && time - it->time < g_settings.zoneSeconds)
            ++inZone;
        if (time - it->time < 1.0)
            ++inSecond;
    }
    if (inZone >= g_settings.zoneCount || inSecond >= g_settings.maxPerSecond)
    { why = inZone >= g_settings.zoneCount ? "zone full" : "map rate"; return false; }

    // The bot's own spam counter is left alone: these pauses replace it.
    // radioMessageFromPlayer, as the AI's own radio: it relays a bot under its own id, where
    // radioMessage relays it as the server (-1), which the relay reads as the local human player.
    const unsigned int botId = static_cast<unsigned int>(bot->getId());
    const bool sent = target
        ? game->radioMessageFromPlayer(TCPlayer, message, botId,
                                       static_cast<unsigned int>(target->getId()), false, true)
        : game->radioMessageFromPlayer(TCLocalTeam, message, botId, botId, false, true);
    if (!sent)
    { why = "radioMessage refused"; return false; }

    g_botLast[bot->getId()] = time;
    g_botMessageLast[std::make_pair(bot->getId(), message)] = time;
    g_teamMessageLast[std::make_pair(team, message)] = time;
    Said said = { time, position, team, message };
    g_said.push_back(said);
    return true;
}
} // namespace

void sayLater(world::IPlayer* bot, const std::string& message, float delay)
{
    if (!handles(message) || !bot || !bot->getIsAIPlayer())
        return;
    Pending pending = { now() + std::max(0.0f, delay), bot->getId(), message };
    g_pending.push_back(pending);
}

void noteHumanRadio(world::IPlayer* human)
{
    if (!g_settings.enabled || !human || human->getIsAIPlayer())
        return;
    Vec3 position;
    if (!bodyPosition(human, position))
        return;
    const double time = now();
    forget(time);
    Said said = { time, position, human->getTeam(), std::string() };
    g_humanSaid.push_back(said);
}


namespace {
// The local human says a declared message himself: he hears it (localPlayback) and the server
// relays it as for any of his radio messages, spam filter included.
bool playerSay(world::IPlayer* human, const std::string& message, world::IPlayer* target)
{
    std::map<std::string, Voice>::const_iterator it = g_playerVoices.find(message);
    if (it == g_playerVoices.end() || !human || !game)
        return false;
    Vec3 position;
    if (!bodyPosition(human, position))
        return false;
    const double time = now();
    std::map<std::string, double>::const_iterator last = g_playerLast.find(message);
    if (last != g_playerLast.end() && time >= last->second && time - last->second < it->second.teamCooldown)
        return false;
    if (roll() >= it->second.chance)
        return false;
    const bool sent = target
        ? game->radioMessage(TCPlayer, message, human, static_cast<unsigned int>(target->getId()), true, false)
        : game->radioMessage(TCLocalTeam, message, human, static_cast<unsigned int>(human->getId()), true, false);
    if (sent)
        g_playerLast[message] = time;
    logLine("human %s: %s", message.c_str(), sent ? "sent" : "radioMessage refused");
    return sent;
}

// A remote human on a server: his message goes out without local playback.
bool remoteSay(world::IPlayer* human, const std::string& message, world::IPlayer* target)
{
    if (g_playerVoices.find(message) == g_playerVoices.end() || !human || !game)
        return false;
    world::IPlayer* const to = target ? target : human;
    return game->radioMessage(TCPlayer, message, human, static_cast<unsigned int>(to->getId()), false, true);
}
} // namespace

void occasion(world::IPlayer* who, const std::string& message, world::IPlayer* target)
{
    if (!who || !active())
        return;
    const bool ai = who->getIsAIPlayer();
    if (ai ? !handles(message) : g_playerVoices.find(message) == g_playerVoices.end())
        return;
    logLine("occasion %s %d %s", nameOf(who), who->getId(), message.c_str());
    if (who->getIsAIPlayer())
    {
        if (gameLogic && gameLogic->isServer())
            say(who, message, target);
        return;
    }
    if (who == world::playerManager->getLocalHumanPlayer())
        playerSay(who, message, target);
}

void teamDamage(world::IPlayer* victim, world::IPlayer* attacker, float total, float maxHitPoints,
                float scoreLimit)
{
    if (!victim || !attacker || victim == attacker || victim->getTeam() != attacker->getTeam())
        return;
    static const std::string kFriendlyFire("AUTO_MOODGP_friendlyfire");
    const float setting = victim->getIsAIPlayer() ? g_botFriendlyFire : g_playerFriendlyFire;
    if (!victim->getIsAIPlayer() && setting <= 0.0f)
        return;                                                   // retail: the HUD says it
    const float percent = setting > 0.0f ? setting : scoreLimit;
    logLine("team damage %s %d -> %s %d: %.1f of %.0f (needs %.0f%%)", nameOf(attacker), attacker->getId(),
            nameOf(victim), victim->getId(), total, maxHitPoints, percent);
    if (total < maxHitPoints * percent / 100.0f)
        return;
    const double time = now();
    const std::pair<int, int> pair(victim->getId(), attacker->getId());
    std::map<std::pair<int, int>, double>::const_iterator last = g_teamDamageSaid.find(pair);
    if (last != g_teamDamageSaid.end() && time >= last->second && time - last->second < g_settings.friendlyFireRepeat)
        return;
    g_teamDamageSaid[pair] = time;

    if (victim->getIsAIPlayer())
        say(victim, kFriendlyFire, attacker);
    else if (victim == world::playerManager->getLocalHumanPlayer())
        playerSay(victim, kFriendlyFire, attacker->getIsAIPlayer() ? 0 : attacker);
    else
        remoteSay(victim, kFriendlyFire, attacker->getIsAIPlayer() ? 0 : attacker);
    if (attacker->getIsAIPlayer())
        sayLater(attacker, "PLAYER_CONFIRM_sorry", g_settings.sorryDelay);
}

namespace {
const double kGrenadeWatch = 6.0;      // s after the throw: a fuse is shorter
const double kGrenadeArming = 0.3;     // s after the launch before anyone reacts
const float kDefaultDetection = 1.5f;  // detonation.detectionRadius when a template leaves it

// The warning radius of a grenade: its detonation.detectionRadius when the tweak sets it (0: no
// warning), else aiComm.autoVoiceGrenadeRadius. Only the vehicle mine icon reads detectionRadius
// in retail, and only on a projectile with showMineIndicationIcon, which a grenade has not.
float warningRadius(float detection)
{
    return detection == kDefaultDetection ? g_settings.grenadeRadius : detection;
}

void bind(Throw& entry, world::IObject* projectile, double launched, float detection)
{
    entry.projectile = projectile;
    entry.launched = launched;
    entry.radius = warningRadius(detection);
    entry.object = projectile->getWeakPtr();
    entry.last = projectile->getAbsolutePosition();
    entry.lastTime = launched;
}
} // namespace

void grenadeThrown(world::IPlayer* thrower)
{
    if (!thrower || !active())
        return;
    const double time = now();
    Throw entry;
    entry.time = time;
    entry.projectile = 0;
    entry.launched = 0.0;
    entry.radius = 0.0f;
    entry.moves = 0;
    entry.closest = 1.0e9f;
    entry.lastTime = 0.0;
    // A new throw replaces his throw not launched yet; his grenades in flight stay watched.
    std::pair<Throws::iterator, Throws::iterator> range = g_throws.equal_range(thrower->getId());
    for (Throws::iterator it = range.first; it != range.second;)
        if (!it->second.projectile)
            g_throws.erase(it++);
        else
            ++it;
    g_throws.insert(std::make_pair(thrower->getId(), entry));
    logLine("grenade of %d thrown", thrower->getId());
}

void projectileLaunched(world::IPlayer* owner, world::IObject* projectile, const char* name, float detection)
{
    if (!owner || !projectile || g_throws.empty())
        return;
    std::pair<Throws::iterator, Throws::iterator> range = g_throws.equal_range(owner->getId());
    Throws::iterator throwIt = range.first;
    while (throwIt != range.second && throwIt->second.projectile)
        ++throwIt;
    if (throwIt == range.second)
        return;
    const double time = now();
    // The throw animation runs 1.3-2.4 s before the grenade leaves the hand; the soldier fires
    // nothing else meanwhile, so his first projectile after the throw is the grenade.
    if (time < throwIt->second.time || time - throwIt->second.time >= 4.0)
    {
        g_throws.erase(throwIt);
        return;
    }
    bind(throwIt->second, projectile, time, detection);
    logLine("grenade of %d launched %.2f s after the throw: %s, warning radius %.1f m", owner->getId(),
            time - throwIt->second.time, name ? name : "?", throwIt->second.radius);
    if (throwIt->second.radius <= 0.0f)
        g_throws.erase(throwIt);                                  // the tweak wants no warning
}

bool watchingGrenades()
{
    return !g_throws.empty();
}

void projectileGone(const void* projectile)
{
    for (Throws::iterator it = g_throws.begin(); it != g_throws.end(); ++it)
        if (it->second.projectile == projectile)
        {
            logLine("grenade of %d gone %.2f s after launch: %d moves, closest soldier %.1f m", it->first,
                    now() - it->second.launched, it->second.moves, it->second.closest);
            g_throws.erase(it);
            return;
        }
}

namespace {
// One watched grenade this tick; false once its watch is over.
bool watchGrenade(int ownerId, Throw& entry, double time)
{
    world::IPlayer* const owner = world::playerManager->getPlayerFromId(ownerId);
    world::IObject* const object = entry.object.get();
    if (!owner || !object || time < entry.time || time - entry.time >= kGrenadeWatch)
    {
        logLine("grenade of %d watch over: %d moves, closest soldier %.1f m", ownerId, entry.moves,
                entry.closest);
        return false;
    }
    const Vec3 position = object->getAbsolutePosition();
    const float dt = static_cast<float>(time - entry.lastTime);
    if (dt <= 0.0f)
        return true;
    const float mx = position.x - entry.last.x, my = position.y - entry.last.y, mz = position.z - entry.last.z;
    const float speed = std::sqrt(mx * mx + my * my + mz * mz) / dt;
    const float verticalSpeed = my / dt;
    entry.last = position;
    entry.lastTime = time;
    ++entry.moves;
    // Still rising, fast: it is flying over the heads near the thrower, not coming at them.
    if (time - entry.launched < kGrenadeArming || (verticalSpeed >= 0.0f && speed >= 5.0f))
        return true;

    // A team-mate warns of a friendly grenade only when it can hurt him (sv.soldierSplashFriendlyFire).
    const bool friendlyHurts = serverSettings && serverSettings->m_soldierSplashFriendlyFire > 0;
    world::IPlayer* nearest = 0;
    float best = entry.radius;
    const std::list<world::IPlayer*>& players = world::playerManager->getPlayers();
    for (std::list<world::IPlayer*>::const_iterator it = players.begin(); it != players.end(); ++it)
    {
        Vec3 at;
        if (!*it || *it == owner || !bodyPosition(*it, at))
            continue;
        if ((*it)->getTeam() == owner->getTeam() && !friendlyHurts)
            continue;
        const float away = distance(at, position);
        if (away < entry.closest)
            entry.closest = away;
        if (away <= best)
        {
            best = away;
            nearest = *it;
        }
    }
    if (!nearest)
        return true;
    logLine("grenade of %d near %s %d at %.1f m (%.1f m/s)", ownerId, nameOf(nearest), nearest->getId(),
            best, speed);
    static const std::string kIncoming("AUTO_MOODGP_incominggrenade");
    // The relay gives TCLocalTeam to enemies within 15 m only: a bot answering a human's
    // grenade speaks to him (TCPlayer), its own team still hears the bot's other callouts.
    if (nearest->getIsAIPlayer())
        say(nearest, kIncoming,
            owner->getIsAIPlayer() || nearest->getTeam() == owner->getTeam() ? 0 : owner);
    else if (nearest == world::playerManager->getLocalHumanPlayer())
        playerSay(nearest, kIncoming, 0);
    else
        remoteSay(nearest, kIncoming, 0);
    return false;                                                 // one warning per grenade
}

void watchGrenades()
{
    const double time = now();
    for (Throws::iterator it = g_throws.begin(); it != g_throws.end();)
    {
        // A throw not launched yet is kept until projectileLaunched binds it (or 4 s pass).
        if (!it->second.projectile)
        {
            if (time < it->second.time || time - it->second.time >= 4.0)
                g_throws.erase(it++);
            else
                ++it;
            continue;
        }
        if (watchGrenade(it->first, it->second, time))
            ++it;
        else
            g_throws.erase(it++);
    }
}
} // namespace

void update()
{
    if (!g_throws.empty())
        watchGrenades();
    const double time = now();
    // Bots that have just left the combat area, checked once a second.
    if (!g_settings.enabled)
        return;
    static const std::string kLeaving("AUTO_MOODGP_leavingcombatarea");
    if (handles(kLeaving) && (time - g_outsideChecked >= 1.0 || time < g_outsideChecked))
    {
        g_outsideChecked = time;
        const std::list<world::IPlayer*>& players = world::playerManager->getPlayers();
        for (std::list<world::IPlayer*>::const_iterator it = players.begin(); it != players.end(); ++it)
        {
            world::IPlayer* const bot = *it;
            if (!bot || !bot->getIsAIPlayer())
                continue;
            const bool outside = bot->getIsAlive() && bot->getTimeOutSideWorld() > 0.0f;
            bool& was = g_botOutside[bot->getId()];
            if (outside && !was)
                say(bot, "AUTO_MOODGP_leavingcombatarea");
            was = outside;
        }
    }
    if (g_pending.empty())
        return;
    for (std::list<Pending>::iterator it = g_pending.begin(); it != g_pending.end();)
    {
        if (it->time - time > 60.0)
        {
            it = g_pending.erase(it);                             // the clock went back: a new round
            continue;
        }
        if (it->time > time)
        {
            ++it;
            continue;
        }
        const Pending pending = *it;
        it = g_pending.erase(it);
        say(world::playerManager->getPlayerFromId(pending.playerId), pending.message);
    }
}

} // namespace botAutoVoice
} // namespace hfe
} // namespace dice
