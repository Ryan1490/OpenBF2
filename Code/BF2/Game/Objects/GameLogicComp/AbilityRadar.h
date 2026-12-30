// [CHOSEN, not recovered] Ryan1490/OpenBF2#13. No additions to retail instance layouts.
#pragma once

#include "../../Command/ScanLine.h"

#include <string>
#include <utility>
#include <vector>

namespace dice { namespace hfe { namespace world {
class IObject;
class IObjectTemplate;
class IPlayer;
class AbilityGLComp;
class AbilityGLCompTemplate;
class IProjectileSoundComp;

namespace radar {
void configure(AbilityGLCompTemplate*, const char*, const std::string&);
std::string script(AbilityGLCompTemplate*);
void forget(AbilityGLCompTemplate*);
void vehicleType(IObjectTemplate*, int);
// openbf2.radar.system, once the scripts of a level have run: Legacy, and until its end no carrier has any setting but its radarRadius.
void levelScriptsRan(bool server);
void attach(AbilityGLComp*, AbilityGLCompTemplate*, IObject*);
void detach(AbilityGLComp*);
bool configured(IObject*);
bool tells(IObject* vehicle, IPlayer* viewer);      // whether he is told whom the radars of that vehicle find: its crew, and whoever radarShare names
void beginProjectile(IObject*);
enum Signal { HasSticky, Fired, Hit, Stuck, End };
void signal(IObject*, Signal, IPlayer* owner = nullptr);
bool simulateFrame(bool playing = true);
void shutdown();
void lostPlayer(IPlayer*);

struct Point { float x, y, z; };
const std::vector<Point>& visible();

// Optional synchronous server consumer. Replace prior observations every step.
// The array is borrowed for this call only. No target handle or network ID.
struct Reading { unsigned key; Point position; double measured, expires; };
using BotReader = void (*)(IPlayer* recipient, const Reading*, unsigned count);
void setBotReader(BotReader);
// [CHOSEN, not recovered] #18. Server only. Test a physical object already
// encountered by ordinary bot perception. Never bypass its sight/fire checks.
bool beaconCandidate(IPlayer* observer, IObject* object, float metres);

// [CHOSEN, not recovered] docs/ability-radar.md, Missions. A sensor without a carrier: what a commander sends up over a place.
// Server simulation only. It measures, forgets and is read like any other; `until` is world time.
struct Mission
{
    int team = 0, squad = 0; // squad: whose, for radarShare Squad
    Point at = {};           // the middle of what it covers, on the ground
    float radius = 0, height = 120; // height: from where it looks, for radarOcclusion
    float heading = 0;       // degrees from north, clockwise: where the middle of its sector or cone is
    double until = 0;
    // As the drone of the game: whom the beam has just gone over is shown where he is, and which way he looks, for so many seconds. Then his mark is
    // where it was until the beam comes round again.
    double follows = 0;
    // The satellite of a commander (docs/command-assets.md, "The scan"): whom its line goes over is found then, and nothing turns. His mark stays where he was, for so long as
    // radarContactTime says; it has no sign of what he rides, as in the original.
    command::scan::Line line;
};
constexpr float noHeading = -1000.f;
// `settings`: "radarTargets", "Infantry" as after ObjectTemplate.Ability. What is not there is a turning beam for the whole team.
// A line that makes no sense is told once and skipped. 0: there is no mission.
unsigned beginMission(const Mission&, const std::vector<std::pair<std::string, std::string>>& settings);
// A client knows the sounds of radars from the templates that carry them. What a mission says at a new contact it has to be told by name, once a level; "" forgets all of them.
void missionSounds(const std::string& name, double gap = .5);
void moveMission(unsigned, const Point& at);
void turnMission(unsigned, float heading);
void endMission(unsigned);
// Since when its beam goes round, in ticks of the server, and how many seconds one turn takes. From the south against the clock, as that of the game (0x0077B280).
bool missionBeam(unsigned, unsigned& tick, double& period);
double serverTicks(); // now, on a client too; below 0: it is not known yet
struct Seen { unsigned object; Point at; double measured; bool soldier; };
void missionSees(unsigned, std::vector<Seen>&); // what it knows now, by the number of the root object
// He is alive and gets measurements now: the host, or a client that has answered the offer. Nobody else may be cut off from the
// objects themselves, or he would see nothing at all.
bool delivered(int player);
enum Sort { OnFoot, OnLand, InTheAir, AtSea };
Sort sortOf(IObject* root);

// [CHOSEN, not recovered] docs/command-assets.md. What a commander jams (Game/Command/Jammer.cpp), asked for every measurement and
// every reader. hides: `metres` from the antenna, below 0 for a mission. deaf: he is told nothing. ghosts: men who are not there.
struct Ghost { unsigned number; Point at; };
struct Jams
{
    bool (*hides)(int team, const Point& at, float metres) = nullptr;
    bool (*deaf)(IPlayer*) = nullptr;
    void (*ghosts)(int team, std::vector<Ghost>&) = nullptr;
};
void setJams(const Jams&);

bool holdLoop(IObject*, IProjectileSoundComp*, bool predicted);
void replicatedLaunch(IObject*);
constexpr unsigned blockId = 0x52414432; // RAD2, private DataBlockEvent (#14)
// [CHOSEN, not recovered] #20. Reuse OpenBF2 weather's client marker
// (6e46bd914). Never send even the offer to an unmarked client. The
// marker is only a compatibility hint, never permission to see data.
inline bool compatibleClient(const unsigned char* data, unsigned size)
{
    if (!data || size < 15) return false;
    unsigned at = 0;
    for (unsigned field=0; field<3; ++field)
    {
        if (size-at < 2) return false;
        const unsigned n = unsigned(data[at]) | (unsigned(data[at+1])<<8);
        at += 2;
        if (n > size-at) return false;
        at += n;
        if (!field)
        {
            if (size-at < 8) return false;
            at += 8;
        }
    }
    if (size-at != 1) return false;
    const unsigned marker = data[at] >> 1;
    return marker==0x54 || marker==0x2b;
}
inline void markClient(std::vector<unsigned char>& bytes)
{
    if (!bytes.empty() && !(bytes.back() & 0xfe))
        bytes.back() |= 0x2b << 1; // keep VoIP and any existing weather identity
}
struct Block { unsigned char bytes[441]; unsigned size = 0; };
bool outgoing(int player, Block&);
void confirm(int player, const unsigned char*, unsigned size);
bool receive(const unsigned char*, unsigned size, Block& reply);
void resetView();
}
}}}
