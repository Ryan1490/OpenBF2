// [CHOSEN, not recovered] docs/command-assets.md. The places that a commander jams, without the engine: Code/Tests/jam_field.cpp.
//
// A zone stands on the ground and reaches up. Whom it touches is only asked of the server; what a player is told of it is for his page and his screen.
#ifndef GAME_COMMAND_JAMFIELD_H
#define GAME_COMMAND_JAMFIELD_H

#include <algorithm>
#include <cmath>
#include <string>
#include <vector>

namespace dice {
namespace hfe {
namespace command {
namespace jam {

enum Effect
{
    Map = 1,                                // a hole in the maps of the enemy; whoever stands in it is told nothing that others have found, and the drone, the scan and the radars of his side see nothing there
    Lock = 2,                               // his missiles find no target
    Cover = 4,                              // nobody's missiles find what is in it of the side that jams
    Decoys = 8,                             // the maps of the other side show men who are not there
    Shield = Lock | Cover                   // no missile of the enemy finds a target in it, nor out of it
};
enum Who { Foot = 1, Ground = 2, Air = 4, Sea = 8, Everybody = 15 };

// Three things that he chooses from, and the first two at once. "map", "lock" and "cover" are the words of the files of before 29 December 2026. Empty: there is no such word.
inline std::string effectWord(const std::string& name)
{
    return name == "blind" || name == "map" ? "blind" : name == "shield" || name == "lock" || name == "cover" ? "shield" : name == "both" || name == "decoys" ? name : std::string();
}
inline unsigned int effectOf(const std::string& name)
{
    const std::string word = effectWord(name);
    return word == "blind" ? Map : word == "shield" ? Shield : word == "both" ? Map | Shield : word == "decoys" ? Decoys : 0u;
}
inline std::string effectName(unsigned int effect)
{
    return effect == Map ? "blind" : effect == Shield ? "shield" : effect == (Map | Shield) ? "both" : effect == Decoys ? "decoys" : "-";
}
// "all", or some of foot, ground, air and sea with a line, a comma or a space between them
inline unsigned int whoOf(const std::string& names)
{
    unsigned int all = 0;
    std::string word;
    for (std::size_t i = 0; i <= names.size(); ++i)
    {
        const char c = i < names.size() ? names[i] : ' ';
        if (c != '-' && c != ',' && c != ' ')
        {
            word += c;
            continue;
        }
        if (word.empty())
            continue;
        const unsigned int one = word == "all" ? Everybody : word == "foot" ? Foot : word == "ground" ? Ground : word == "air" ? Air : word == "sea" ? Sea : 0u;
        if (!one)
            return 0;
        all |= one;
        word.clear();
    }
    return all;
}

struct Zone
{
    int          id = 0, team = 0;          // whose it is
    unsigned int effect = 0, who = Everybody;
    float        x = 0.0f, y = 0.0f, z = 0.0f;          // y: the ground there
    float        radius = 0.0f, top = 300.0f;           // metres; top: above the ground
    float        burn = 40.0f;              // nearer than that everything works
    double       since = 0.0, until = 0.0;
    int          follows = 0;               // a squad of his; 0: it stays
};

struct Body                                 // somebody, on foot or in what he rides
{
    int          team = 0;
    unsigned int who = Foot;
    float        x = 0.0f, y = 0.0f, z = 0.0f;
};

const double kRises = 1.0;                  // seconds until it works, and as long as it fades

inline bool works(const Zone& zone, double now) { return now >= zone.since + kRises && now < zone.until; }
// 0..1, for the eye
inline float strength(const Zone& zone, double now)
{
    if (now <= zone.since || now >= zone.until)
        return 0.0f;
    const double in = (now - zone.since) / kRises, out = (zone.until - now) / kRises;
    return static_cast<float>((std::max)(0.0, (std::min)(1.0, (std::min)(in, out))));
}
inline bool inside(const Zone& zone, float x, float y, float z)
{
    const float dx = x - zone.x, dz = z - zone.z;
    return dx * dx + dz * dz <= zone.radius * zone.radius && y >= zone.y - 60.0f && y <= zone.y + zone.top;
}
inline bool touches(const Zone& zone, const Body& body, double now)
{
    return works(zone, now) && (zone.who & body.who) != 0 && inside(zone, body.x, body.y, body.z);
}

inline float between(const Body& a, const Body& b)
{
    const float x = a.x - b.x, y = a.y - b.y, z = a.z - b.z;
    return std::sqrt(x * x + y * y + z * z);
}

// Nobody tells him where the enemy is.
inline bool mapJammed(const std::vector<Zone>& zones, const Body& who, double now)
{
    for (const Zone& zone : zones)
        if ((zone.effect & Map) && zone.team != who.team && touches(zone, who, now))
            return true;
    return false;
}

// What stands there is not measured from above or by a radar of `team`. `metres`: from the antenna, below 0: it is somewhere in the sky.
inline bool hides(const std::vector<Zone>& zones, int team, float x, float y, float z, float metres, double now)
{
    for (const Zone& zone : zones)
        if ((zone.effect & Map) && zone.team != team && works(zone, now) && inside(zone, x, y, z) && !(metres >= 0.0f && metres < zone.burn))
            return true;
    return false;
}

// His missile, or the sight that looks for him, does not get that target. `metres`: how near he is who fires, not what flies: on its last metres any missile would find its target again.
inline bool refuses(const std::vector<Zone>& zones, const Body& shooter, const Body& target, double now, float metres)
{
    for (const Zone& zone : zones)
    {
        if (metres < zone.burn)
            continue;
        if ((zone.effect & Lock) && zone.team != shooter.team && touches(zone, shooter, now))
            return true;
        if ((zone.effect & Cover) && zone.team == target.team && zone.team != shooter.team && touches(zone, target, now))
            return true;
    }
    return false;
}
inline bool refuses(const std::vector<Zone>& zones, const Body& shooter, const Body& target, double now)
{
    return refuses(zones, shooter, target, now, between(shooter, target));
}

// Whether the whole other side is told where it is: only what makes a hole in all of their maps. Ryan, 29 December 2026: what the commander of the enemy has is not on the map of
// the other one. Whose missile finds nothing reads that in his sight, and of false tracks nobody tells him.
inline bool isKnown(const Zone& zone) { return (zone.effect & Map) != 0; }

// A man who is not there, at one moment: he walks from one place in the zone to the next, and stands now and then.
struct Ghost { float x = 0.0f, z = 0.0f; unsigned int number = 0; };
inline float lotOf(unsigned int a, unsigned int b)
{
    unsigned int n = (a * 2654435761u) ^ (b * 1597334677u + 3812015801u);
    n = (n ^ (n >> 15)) * 2246822519u;
    n ^= n >> 13;
    return static_cast<float>(n & 0xFFFFu) / 65535.0f;
}
inline Ghost ghostOf(const Zone& zone, int which, double now)
{
    const double each = 14.0, time = (std::max)(0.0, now - zone.since) + 3.7 * which;       // seconds from place to place, a fifth of them on the spot
    const float most = 5.5f * 0.8f * static_cast<float>(each);                              // nobody runs faster
    const unsigned int leg = static_cast<unsigned int>(time / each), me = static_cast<unsigned int>(zone.id) * 97u + static_cast<unsigned int>(which);
    float x = 0.0f, z = 0.0f;
    for (unsigned int i = 0; i <= leg + 1u; ++i)
    {
        const float turn = 6.2831853f * lotOf(me, 2u * i), away = zone.radius * 0.92f * std::sqrt(lotOf(me, 2u * i + 1u));
        float dx = away * std::cos(turn) - x, dz = away * std::sin(turn) - z;
        const float way = std::hypot(dx, dz), limit = i ? most : 1.0e6f;
        float part = way > limit ? limit / way : 1.0f;
        if (i == leg + 1u)
            part *= static_cast<float>((std::min)(1.0, (time - leg * each) / (0.8 * each)));
        x += dx * part;
        z += dz * part;
    }
    Ghost ghost;
    ghost.x = zone.x + x;
    ghost.z = zone.z + z;
    ghost.number = me;
    return ghost;
}
const int kGhosts = 5;

} // namespace jam
} // namespace command
} // namespace hfe
} // namespace dice

#endif // GAME_COMMAND_JAMFIELD_H
