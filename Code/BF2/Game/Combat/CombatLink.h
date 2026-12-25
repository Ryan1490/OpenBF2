// [CHOSEN, not recovered] docs/combat.md. What the server tells the one who has hit somebody, and the one who has been killed. Text, one fact a
// line, the first line "v 1"; a line that nobody knows is skipped, so either side may be newer than the other. Without the engine:
// Code/Tests/combat_log.cpp. A server tells only a client that has answered our blocks.
#ifndef GAME_COMBAT_COMBATLINK_H
#define GAME_COMBAT_COMBATLINK_H

#include "CombatLog.h"

#include <algorithm>
#include <iomanip>
#include <sstream>

namespace dice {
namespace hfe {
namespace combat {

const unsigned int kHitsBlock = 0x434D4248u;            // "CMBH", server to client
const unsigned int kDeathBlock = 0x434D4244u;           // "CMBD", server to client

struct Rules                                            // of the server
{
    bool numbers = false;                               // it says how much was done to whom
    int  view = 0;                                      // seconds that the dead may look at the one who killed him; 0: not at all, -1: until he is back
    bool panel = false;                                 // he is told with what, from how far, and what the two did to each other
    bool hurts = false;                                 // who is hit is told how
};

struct Hurt                                             // to whoever has been hit: nothing about who did it
{
    int   flags = 0;                                    // of CombatLog.h
    float share = 0.0f;                                 // of his life, 0 to 1
};

struct Missile                                          // that follows his vehicle now
{
    bool  there = false;
    float x = 0.0f, y = 0.0f, z = 0.0f, vx = 0.0f, vy = 0.0f, vz = 0.0f;        // metres, metres per second
};
inline std::string write(const Missile& missile)
{
    std::ostringstream out;
    out << "v 1\n" << std::fixed << std::setprecision(1) << "missile " << (missile.there ? 1 : 0);
    if (missile.there)
        out << ' ' << missile.x << ' ' << missile.y << ' ' << missile.z << ' ' << missile.vx << ' ' << missile.vy << ' ' << missile.vz;
    out << '\n';
    return out.str();
}

inline std::string write(const Rules& rules, const std::vector<Hit>& hits, const std::vector<Hurt>& hurts = std::vector<Hurt>())
{
    std::ostringstream out;
    out << "v 1\nrules " << (rules.numbers ? 1 : 0) << ' ' << rules.view << ' ' << (rules.panel ? 1 : 0) << ' ' << (rules.hurts ? 1 : 0) << '\n' << std::fixed << std::setprecision(1);
    for (const Hit& hit : hits)
        out << "hit " << hit.to << ' ' << hit.thing << ' ' << hit.damage << ' ' << hit.flags << ' ' << hit.x << ' ' << hit.y << ' ' << hit.z << '\n';
    out << std::setprecision(3);
    for (const Hurt& hurt : hurts)
        out << "hurt " << hurt.flags << ' ' << hurt.share << '\n';
    return out.str();
}

inline bool begins(std::istream& in)
{
    std::string line;
    return std::getline(in, line) && line.compare(0, 2, "v ") == 0;
}

inline bool read(const std::string& text, Rules& rules, std::vector<Hit>& hits, std::vector<Hurt>* hurts = 0, Missile* missile = 0, bool* tellsMissile = 0)
{
    std::istringstream in(text);
    if (!begins(in))
        return false;
    std::string line, what;
    while (std::getline(in, line))
    {
        std::istringstream words(line);
        what.clear();
        words >> what;
        if (what == "rules")
        {
            int numbers = 1, view = 0;
            if (words >> numbers >> view)
            {
                rules.numbers = numbers != 0;
                rules.view = view < 0 ? -1 : (std::min)(view, 60);
                int panel = 0, tells = 0;
                rules.panel = (words >> panel) && panel != 0;
                rules.hurts = (words >> tells) && tells != 0;
            }
        }
        else if (what == "missile")
        {
            Missile now;
            int     there = 0;
            words >> there;
            now.there = there != 0 && (words >> now.x >> now.y >> now.z >> now.vx >> now.vy >> now.vz);
            if (missile)
                *missile = now;
            if (tellsMissile)
                *tellsMissile = true;
        }
        else if (what == "hurt")
        {
            Hurt hurt;
            if (hurts && words >> hurt.flags >> hurt.share && hurt.share > 0.0f && hurts->size() < 32)
            {
                hurt.share = (std::min)(1.0f, hurt.share);
                hurts->push_back(hurt);
            }
        }
        else if (what == "hit")
        {
            Hit hit;
            if (words >> hit.to >> hit.thing >> hit.damage >> hit.flags >> hit.x >> hit.y >> hit.z && hit.damage > 0.0f && hits.size() < 64)
                hits.push_back(hit);
        }
    }
    return true;
}

inline void write(std::ostream& out, const char* name, const Fight& fight)
{
    if (!fight.hits)
        return;
    out << name << ' ' << static_cast<int>(fight.damage + 0.5f) << ' ' << fight.hits << ' ' << fight.heads << ' ' << static_cast<int>((fight.last - fight.first) * 10.0 + 0.5) << ' '
        << static_cast<int>(fight.metres + 0.5f) << ' ' << (fight.weapon.empty() ? "-" : fight.weapon);
    for (const int shot : fight.shots)
        out << ' ' << shot;
    out << '\n';
}
inline std::string write(const Death& death)
{
    std::ostringstream out;
    out << "v 1\nby " << death.by << ' ' << death.life << '\n';
    write(out, "got", death.got);
    write(out, "gave", death.gave);
    return out.str();
}

inline bool read(const std::string& text, Death& death)
{
    std::istringstream in(text);
    if (!begins(in))
        return false;
    Death next;
    std::string line, what;
    while (std::getline(in, line))
    {
        std::istringstream words(line);
        what.clear();
        words >> what;
        if (what == "by")
            words >> next.by >> next.life;
        else if (what == "got" || what == "gave")
        {
            Fight fight;
            int tenths = 0;
            if (!(words >> fight.damage >> fight.hits >> fight.heads >> tenths >> fight.metres >> fight.weapon))
                continue;
            fight.last = tenths / 10.0;
            if (fight.weapon == "-")
                fight.weapon.clear();
            for (int shot; fight.shots.size() < kShots && words >> shot;)
                fight.shots.push_back(shot);
            (what == "got" ? next.got : next.gave) = fight;
        }
    }
    if (next.by < 0 || next.by > 255)
        return false;
    next.life = (std::max)(0, (std::min)(100, next.life));
    death = next;
    return true;
}

} // namespace combat
} // namespace hfe
} // namespace dice

#endif // GAME_COMBAT_COMBATLINK_H
