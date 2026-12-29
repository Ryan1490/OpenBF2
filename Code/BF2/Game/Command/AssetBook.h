// [CHOSEN, not recovered] docs/command-assets.md. What a commander can call for, as a mod writes it beside UAVControlObject in Weapons/common/RemoteControlledObjects: the
// five of the game with other values, and its own. The original engine knows none of these lines and leaves them out. Text and numbers alone, without the engine:
// Code/Tests/asset_book.cpp.
#ifndef GAME_COMMAND_ASSETBOOK_H
#define GAME_COMMAND_ASSETBOOK_H

#include "Route.h"

#include <map>
#include <string>
#include <utility>
#include <vector>

#include "CommandLink.h"

namespace dice {
namespace hfe {
namespace command {

const int kMostAssets = 24, kMostDials = 6, kMostNotches = 8, kMostGuns = 3, kMostSteps = 400;

// The first five are the assets of the game and in their order (enum Asset).
enum AssetKind { KindScan, KindDrone, KindGuns, KindCrate, KindVehicle, KindStrike, KindDrop, KindRecon, KindJam, KindReinforce, KindAircraft, kAssetKinds };
enum AssetFrom { FromPost, FromLink, FromAnywhere };    // where the commander has to be, when the match has such a rule (Reach.h)

struct Notch { std::string name; float factor = 1.0f; };            // `factor`: how much longer until it is ready again
// A notch is a word, the number itself, or "x2": so many times what it would be by itself.
// Or it has none and is a number that goes from `least` to `most` by `step`: then it costs `low` at the one end and `high` at the other, and nothing more at `own`, what the
// asset does by itself (0: nobody has said it). `start` -1: it stands there, which need not be one of its steps.
struct Dial
{
    std::string name;
    std::vector<Notch> notches;
    int start = 0;
    float least = 0.0f, most = 0.0f, step = 0.0f, low = 1.0f, high = 1.0f, own = 0.0f;
};
inline bool goes(const Dial& dial) { return dial.step > 0.0f; }
int   placesOf(const Dial& dial);                   // how many it has to stand at
float numberAt(const Dial& dial, int place);        // of one that goes; -1: its own
int   placeOf(const Dial& dial, float number);      // the nearest
float costAt(const Dial& dial, int place);          // how much longer until it is ready again

struct Gun { std::string projectile; int shells = 1; float every = 6.0f, speed = 300.0f; };        // of an aircraft: so many shells, every so many seconds; metres a second

struct AssetSheet
{
    std::string id;
    int  kind = KindStrike;
    bool standard = false, removed = false;
    std::string name, hint, icon;           // a key of the texts, or the text itself
    std::string needs;                      // "satellite", "uav", "guns" of the game, or the template that something on the level carries; empty: nothing
    int  from = FromPost;
    std::string projectile, object[2];      // what falls, or flies; of side 1, of side 2
    std::string group;                      // no more than one of these is in the air at a time; empty: whenever it is ready
    std::string effect, targets, share, measure, mode, path, direction;     // of what jams or looks; a dial of that name goes before it. JamField.h has the words of the first two, Route.h of the last
    std::string look[2], lookColour[2];     // of what jams or looks, on the map of its side and of the other one: a word or a picture, and "#rrggbb"; empty: as the pages have it
    int   lookFrames = 1;                   // of a picture: side by side in it,
    float lookRate = 12.0f;                 // and so many a second
    std::string who, gunner;                // of men out of the sky: "squad" or "team"; of an aircraft: "commander", "auto" or "none"
    std::vector<Gun> guns;
    std::vector<std::pair<std::string, std::string> > radar;        // "radarMode", "Continuous": as after ObjectTemplate.Ability. (docs/ability-radar.md)
    // Below 0: not written. The five of the game then have their own value.
    float reloadTime = -1.0f, first = -1.0f, charges = -1.0f, duration = -1.0f, radius = -1.0f, height = -1.0f, life = -1.0f, delay = -1.0f, rhythm = -1.0f, angle = -1.0f, speed = -1.0f,
          shells = -1.0f, count = -1.0f, safe = -1.0f, minPlayers = -1.0f, order = -1.0f, team = -1.0f;
    float places = -1.0f, clear = -1.0f, glide = -1.0f; // how many men, metres without an enemy, metres ahead for each metre down
    float pace = -1.0f;                                 // of what looks: how fast its beam or its line goes, in percent of the usual
    float lying = -1.0f;                                // of a scan: from that pace on it misses whoever lies on the ground
    float circle = -1.0f, health = -1.0f;               // of an aircraft: metres from the place that it flies about; its hit points
    float follow = -1.0f, burn = -1.0f, top = -1.0f;    // follow: how much longer until it is ready again if it goes along with a squad; below 0: it cannot
    std::vector<Dial> dials;
};

class AssetBook
{
public:
    AssetBook();                            // the five of the game

    // A template and its type ("RCJammer", "SupplyObject"), and a line of it: what comes after "ObjectTemplate.asset.". Later ones go over earlier ones, so a map can
    // change what its mod has. A line that makes no sense changes nothing.
    void made(const std::string& owner, const std::string& type, const std::string& where);
    void say(const std::string& owner, const std::vector<std::string>& words, const std::string& where);
    void read(const std::string& text, const std::string& file);        // both, out of a .con or a .tweak
    static const std::vector<std::string>& lines();                     // the names of all that can be said
    // Once all of them have been read. What cannot work is taken out. Returns what was wrong, "file:line: ...", since the last time.
    std::vector<std::string> finish();

    const std::vector<AssetSheet>& all() const { return m_all; }
    const AssetSheet* find(const std::string& id) const;
    int  indexOf(const std::string& id) const;                  // in all(), -1: there is none
    bool changes() const { return m_changes; }
    void leaveOut(const std::string& id);                       // one of the mod that the game cannot make
    void without(const std::string& id);                        // any of them: nobody has it in this match
    void fit(int asset, const std::string& dial, float own);    // what it does by itself, where nobody has written that

private:
    struct Start { std::string id, dial, notch, where; };
    struct Born { std::string id, where; };
    struct Waits { std::vector<std::string> words; std::string where; };

    AssetSheet* sheet(const std::string& id);
    bool value(AssetSheet& sheet, const std::string& what, const std::vector<std::string>& words, const std::string& where, std::string& why);

    std::vector<AssetSheet>  m_all;
    std::vector<Start>       m_starts;
    std::vector<Born>        m_born;
    std::vector<std::string> m_wrong;
    std::map<std::string, std::string> m_owners;                // of a template, in small letters: the one that it is
    std::map<std::string, std::vector<Waits> > m_waits;         // lines of one whose type has not been said yet
    bool m_changes = false;
};

// Whether a side has an asset now. `why` is "" when it does, else none (it never had what that needs), destroyed, flag (it stands, at a flag that the side has lost), far,
// few (players), cooldown or empty (no more of them).
struct AssetAnswer
{
    bool ready = false;
    const char* why = "none";
    float left = 0.0f, whole = 0.0f;        // seconds until it is ready again, and from one use to the next
};
struct AssetUse { double at = -1.0e9; float wait = 0.0f; int used = 0; double barred = -1.0e9; };       // of one side in this round: the last time, until the next, how often; not before
struct AssetCase
{
    double now = 0.0, round = 0.0;          // seconds; when the round began
    int    team = 1, players = 0;
    bool   had = true, stands = true;       // the post that it needs: ever there on this map, and one of them up and in the hands of that side
    bool   cut = false;                     // none does, but one is up at a flag that the side has lost
    bool   inReach = true;                  // the commander is where he has to be for it (Reach.h)
    bool   busy = false;                    // another one of its group is in the air, for so many seconds
    float  busyFor = 0.0f;
};
// Of one of the mod.
AssetAnswer judge(const AssetSheet& sheet, const AssetUse& use, const AssetCase& now);
// Of one of the five: what the game has said, and what the mod has written beside it.
AssetAnswer limited(const AssetSheet& sheet, const AssetUse& use, const AssetCase& now, const AssetAnswer& game);

// Seconds that one of that kind is there, when nothing says for how long; 0: it is over at once.
float lastsOf(const AssetSheet& sheet);
// Seconds from one use to the next. `notches`: which one of each dial, in their order; what is missing or wrong stands where the mod has put it. `base`: what the
// game has, for one that writes nothing. `late`: seconds that a damaged post costs. `times`: how much longer it takes from where the commander is.
float reloadOf(const AssetSheet& sheet, const std::vector<int>& notches, float base, float late = 0.0f, float times = 1.0f);
// "radius", "shells" ...: what the dial of that name has been set to, else what is written, else `otherwise`.
float valueOf(const AssetSheet& sheet, const std::vector<int>& notches, const std::string& what, float otherwise);
// Likewise "effect", "targets", "share", "measure", "path", "who", "gunner".
std::string wordOf(const AssetSheet& sheet, const std::vector<int>& notches, const std::string& what, const std::string& otherwise);
// Whether it can fly along a way at all, and the dials of one that has been given none: nobody pays for what he does not get.
inline bool canRoute(const AssetSheet& sheet)
{
    if (sheet.kind != KindDrone && sheet.kind != KindRecon && sheet.kind != KindJam)
        return false;
    for (const Dial& dial : sheet.dials)
        if (dial.name == "path")
        {
            bool any = false;
            for (const Notch& one : dial.notches)
                any = any || route::endOf(one.name) != route::Still;
            return any;
        }
    return route::endOf(sheet.path) != route::Still;
}
std::vector<int> stillOf(const AssetSheet& sheet, std::vector<int> notches);

// How many times its own value: true, when that is how the dial stands.
bool timesOf(const AssetSheet& sheet, const std::vector<int>& notches, const std::string& what, float& times);

// Where the shells of a strike come from and how fast, so that each of them falls where it is wanted.
struct Shot { float x = 0.0f, y = 0.0f, z = 0.0f, vx = 0.0f, vy = 0.0f, vz = 0.0f; };
// To x, y, z, from `height` metres above it, `angle` degrees against the ground, out of the direction `turn`, at about `speed` metres a second; `gravity`: of that shell, metres a second a second.
// `least`: it begins no slower. The engine of a missile pushes it where its nose points until it is that fast (GenericProjectile): then it has nothing to add, and falls like any other.
Shot shotAt(float x, float y, float z, float height, float angle, float turn, float speed, float gravity, float least = 0.0f);
// Likewise from where something flies, to where it aims.
Shot shotFrom(float x, float y, float z, float toX, float toY, float toZ, float speed, float gravity, float least = 0.0f);
// The place of shell `number` in a circle of `radius` metres: spread evenly, and never twice the same strike.
void spread(int number, int all, float radius, unsigned int lot, float& x, float& z);

// How its circle looks to its side, or to the other one: "snow,#b28cff,1,12", with "-" for what is not written; empty: nothing is.
std::string lookOf(const AssetSheet& sheet, bool other);

// What a player is told of one, in one line, and back. Not what falls: that is the business of the server.
std::string tellOf(const AssetSheet& sheet);
bool readTold(const std::string& line, AssetSheet& sheet);

} // namespace command
} // namespace hfe
} // namespace dice

#endif // GAME_COMMAND_ASSETBOOK_H
