// [CHOSEN, not recovered] Ryan1490/OpenBF2#13. Included by AbilityGLComp.cpp.
#include "AbilityRadarPolicy.h"
#include "AbilityRadarDisplay.h"
#include "../Projectiles/GenericProjectile.h"
#include "IArmorGLComp.h"
#include "../AbilityGLCompTemplate.h"
#include "../IPlayer.h"
#include "../ISoldier.h"
#include "../ObjectLayoutAccess.h"
#include "../PlayerControlObjectTemplate.h"
#include "../../IGameLogic.h"
#include "../../../Core/Ids.h"
#include "../../../Core/System.h"
#include "../../../IO/Network/INetworkable.h"
#include "../../Functions/FunctionEngine.h"
#include "../../Functions/ModLog.h"
#include "../../../Physics/IPhysicsNode.h"
#include "../../../Physics/HeightmapCluster.h"
#include "../Game/EngineBase.h"
#include "../../../Scene/Object/ObjectManager.h"
#include "../../../Scene/Object/ObjectPredicator.h"
#if __has_include("../Projectiles/SmokeClouds.h")
#include "../Projectiles/SmokeClouds.h"
#define BF2_RADAR_SMOKE 1
#endif
#if __has_include("FunctionalDamage.h")
#include "FunctionalDamage.h"
#define BF2_RADAR_SYSTEMS 1
#endif
#include "../../../Scene/Object/PlayerManager.h"
#include "../../../Scene/Object/ObjectTypes/Base/ObjectTemplateManager.h"
#include "../../../Scene/Object/ObjectTypes/Game/IPlayerControlObject.h"
#include <cstdio>
#include <cstring>
#include <set>

namespace dice { namespace hfe { namespace world {
extern IBase* heightmapCluster;
namespace radar {
namespace {
using Layout = object_detail::LayoutAccess;
struct Settings
{
    Policy policy;
    std::string text;
    bool valid = true;
    bool resolved = false;
    bool warned = false;
    std::map<const IObjectTemplate*, bool> matches;
};

struct Sample
{
    Point position;
    double time, until;
    unsigned key;
    Kind kind = Unknown;
    unsigned tone = 0;
    float heading = noHeading;
    bool facing = false;            // `heading` is where he looks, and not where he goes
    bool echo = false;              // an antenna has him
    bool mission = false;           // a mission has him
    bool plain = false;             // and shows a dot for everybody
    Course course;
    int tells() const { return heading == noHeading ? 0 : facing ? 2 : 1; }
    // Zero memory is still one 10 Hz observation, including intervening physics steps.
    double expiry() const { return time == until ? time + .1 : until; }
};

struct Source
{
    AbilityGLCompTemplate* model = nullptr;
    unsigned generation = 0;
    bool sticky = false, launched = false, deployed = false, ended = false;
    int owner = -1, camp = 0;
    double still = -1;
    IProjectileSoundComp* loop = nullptr; // bound only between activate and reset
    bool playing = false, remote = false;
    bool damaged = false;
    unsigned nextRay = 0;
    Cycle cycle;
    std::map<unsigned, Sample> contacts;
};

struct Viewer
{
    IPlayer* player;
    IObject* root;
    IPlayerControlObject* seat;
    bool driver;
};

// [CHOSEN, not recovered] #20. Sample surfaces once per target, independent of antenna count.
struct Heights
{
    double ground = NAN, sea = NAN;
};

struct Target
{
    IObject* root;
    unsigned key;
    const IObjectTemplate* model;
    Kind kind;
    int team;
    bool prone;
    double velocity;
    Heights heights;
};

using Tracks = std::map<unsigned, Sample>;
struct Channel
{
    unsigned model;
    int seat;
    double since;
    bool root, active;
    const Tracks* tracks; // borrowed only during publish()
    bool damaged = false;
};
struct Feed
{
    std::vector<Channel> channels;
    Tracks shared;
};
using Feeds = std::map<int, Feed>;
using Cell = std::pair<int, int>;
using Grid = std::map<Cell, std::vector<Target>>;
struct Registry
{
    struct Identity { const IObject* root; int team; unsigned key; };
    std::map<unsigned, Identity> identities;
    BotReader reader = nullptr;
    std::map<AbilityGLCompTemplate*, Settings> settings;
    std::map<const IObjectTemplate*, int> hud;
    std::map<AbilityGLComp*, IObject*> components;
    std::map<IObject*, Source> sources;
    unsigned generation = 0;
    double last = -1;
    unsigned rayStart = 0;
    bool warnedBudget = false;
    // [CHOSEN, not recovered] docs/ability-radar.md, Missions.
    struct Flight { Mission mission; Settings cfg; Source source; };
    std::map<unsigned, Flight> flights;
    unsigned flight = 0;
    std::map<unsigned, unsigned> ghosts; // their keys are like those of anybody else
    std::map<unsigned, Sample> ghostShown;
    Jams jams;
    std::map<std::string, double> missionSounds; // name, seconds between two
    bool original = false; // openbf2.radar.system Legacy, for this level: a server alone knows it, and tells it with its offer
};
Registry& registry() { static Registry state; return state; }

IPlayerControlObject* control(IObject* object)
{
    return object ? static_cast<IPlayerControlObject*>(object->queryInterface(IID_IPlayerControlObject)) : nullptr;
}

// [CHOSEN, not recovered] #14. Reused soldiers and vehicles retain the old
// queue marker after enableCachedObject. The parked bit is cleared on reuse.
// Projectiles reset the marker on activation and can still use it during flight.
bool unavailable(IObject* object)
{
    if (!object || object->isObjectDestroyed() || (object->getFlags() & 0x20u)) return true;
    return object->getObjectInDestroyList() &&
        (!object->getObjectCacheID() || object->queryInterface(IID_IProjectileObject));
}

bool destroyed(IObject* object)
{
    if (unavailable(object)) return true;
    auto* armor = static_cast<IArmorGLComp*>(Layout::armorComponent(object));
    return armor && (armor->isDestroyed() || armor->getStatus() != 0);
}

bool live(IPlayer* player)
{
    if (!player || player->getTeam() <= 0 || !player->getIsAlive() || player->getIsManDown()) return false;
    IObject* body = player->getDefaultVehicle();
    IObject* seat = player->getVehicle();
    return body && body->queryInterface(IID_ISoldier) && seat && seat != player->getFreeCamera() &&
        !unavailable(body) && !unavailable(seat);
}

float headingOf(const IObject* o)
{
    const auto& m = const_cast<IObject*>(o)->getAbsoluteTransformation().m;
    return static_cast<float>(std::atan2(m[8], m[10])); // as Bf2MenuMapNode::projectObject
}

void point(Sample& it, const IObject* root, Tells how)
{
    it.facing = how == Tells::Facing;
    it.heading = it.facing ? headingOf(root) : how == Tells::Moving && it.course.known ? it.course.turn : noHeading;
}

double velocity(IObject* o, bool foot)
{
    auto* node = static_cast<IPhysicsNode*>(Layout::physicsNode(o));
    if (!node) return 0;
    const Vec3& v = node->getAbsolutePositionalSpeed();
    return std::sqrt(v.x*v.x + v.z*v.z + (foot ? 0.f : v.y*v.y));
}

Heights surfaceHeights(const Vec3& p, bool groundNeeded)
{
    auto* terrain = reinterpret_cast<IHeightmapCluster*>(heightmapCluster);
    if (!terrain || !terrain->getHeightmapInWorldCoords(p.x, p.z)) return {};
    const double water = terrain->getWaterLevelInWorldCoords(p);
    if (!std::isfinite(water)) return {};
    Heights heights;
    heights.sea = p.y - water;
    if (groundNeeded)
    {
        const double ground = terrain->getHeightInWorldCoords(p);
        if (std::isfinite(ground)) heights.ground = p.y - (std::max)(ground, water);
    }
    return heights;
}

// On a ladder, a rope or a zipline, and below his parachute, a man has another object about him, and is no vehicle.
bool onlyCarries(const IObjectTemplate* model)
{
    const unsigned kind = model->getClassID();
    return kind == CID_LadderContainerTemplate || kind == CID_ParachuteTemplate || kind == CID_GrapplingHookRopeContainerTemplate || kind == CID_ZiplineContainerTemplate;
}

Kind vehicleKind(const IObjectTemplate* model)
{
    if (onlyCarries(model)) return Infantry;
    auto* type = static_cast<PlayerControlObjectTemplate*>(
        const_cast<IObjectTemplate*>(model)->queryImplementation(CID_PlayerControlObjectTemplate));
    const auto hud = registry().hud.find(model);
    return classify(hud == registry().hud.end() ? -1 : hud->second,
                    type ? type->getVehicleType() : -1, type ? type->getVehicleCategory() : -1);
}

int cell(float n) { return static_cast<int>(std::floor(n / 256.f)); }
bool usable(const Vec3& p)
{
    return std::abs(p.x) < 1000000 && std::abs(p.z) < 1000000 && std::isfinite(p.y);
}

#include "AbilityRadarEnvironment.inl"

// `antenna`: none for a mission. Its `eye` is where the visibility rays begin. `line`: a mission that has one looks by that and not by a beam.
void scan(Source& s, Settings& cfg, IObject* antenna, const Vec3 pos, const Vec3 eye, const float* m, const double radius,
          const Grid& grid, double now, unsigned& budget, const command::scan::Line* line = nullptr)
{
    const Policy& p = cfg.policy;
    const double elapsed = now - s.cycle.since - p.startup;
    const double before = s.cycle.previous;
    s.cycle.previous = elapsed;
    if (!usable(pos)) return;
    if (!(radius > 0)) return;
    const auto hides = registry().jams.hides;
    const bool spherical = p.spherical();
    std::vector<const Target*> checks;
    auto record = [&](const Target& t) {
        const Vec3& q = t.root->getAbsolutePosition();
        Sample& it = s.contacts[t.root->getObjectId()];
        Course course = it.key == t.key ? it.course : Course();
        course.found(q.x, q.z);
        it = {{q.x, q.y, q.z}, now, now + p.memory, t.key, t.kind, toneId(p.sound)};
        it.course = course;
        it.echo = antenna != nullptr || line;       // a mark that stays, and grows faint
        it.mission = !antenna;
        it.plain = line != nullptr;
        point(it, t.root, p.tells(t.kind, line ? Tells::None : antenna ? Tells::Moving : Tells::Facing));
    };
    for (const auto& bin : grid)
    {
        if (std::abs(bin.first.first - cell(pos.x)) > 1 + radius / 256 ||
            std::abs(bin.first.second - cell(pos.z)) > 1 + radius / 256) continue;
        for (const Target& t : bin.second)
        {
            if (t.team == s.cycle.team) continue;
            const Vec3& q = t.root->getAbsolutePosition();
            const double x = q.x - pos.x, y = double(q.y) - pos.y, z = q.z - pos.z;
            if (x*x + z*z + (spherical ? y*y : 0.) > radius*radius) continue;
            const double altitude = p.altitudeMode == AltitudeMode::Relative ? y :
                p.altitudeMode == AltitudeMode::SeaLevel ? t.heights.sea : t.heights.ground;
            if (!p.motion(t.kind, t.prone, t.velocity, altitude)) continue;
            auto match = cfg.matches.find(t.model);
            if (match == cfg.matches.end())
                match = cfg.matches.emplace(t.model, p.accepts(t.kind, lower(t.model->getName()))).first;
            if (!match->second) continue;
            const double right = x*m[0] + y*m[1] + z*m[2];
            const double up = x*m[4] + y*m[5] + z*m[6];
            const double front = x*m[8] + y*m[9] + z*m[10];
            if (line ? !command::scan::passes(*line, q.x, q.z, before, elapsed)
                     : !p.illuminated(right, up, front, elapsed, before, s.damaged, radius)) continue;
            if (hides && hides(s.cycle.team, {q.x, q.y, q.z}, antenna ? static_cast<float>(std::sqrt(x*x + y*y + z*z)) : -1.f)) continue;
            if (p.occlusion == Occlusion::None) record(t);
            else checks.push_back(&t);
        }
    }
    if (checks.empty()) return;
    const unsigned count = static_cast<unsigned>(checks.size());
    const unsigned steps = (std::min)(budget, (std::min)(count, 64u));
    if (steps < count && !registry().warnedBudget)
    {
        registry().warnedBudget = true;
        std::fprintf(stderr,"Ability radar visibility budget reached, skipping unchecked contacts\n");
    }
    budget -= steps;
    for (unsigned i=0; i<steps; ++i)
    {
        const Target& t = *checks[(s.nextRay+i)%count];
        if (unobstructed(eye, antenna, t, cfg)) record(t);
    }
    s.nextRay = (s.nextRay+steps)%count;
}
void scan(Source& s, Settings& cfg, IObject* antenna, const Grid& grid, double now, unsigned& budget)
{
    const Vec3 pos = antenna->getAbsolutePosition();
    scan(s, cfg, antenna, pos, pos, antenna->getAbsoluteTransformation().m,
         s.model->getRadarRadius() * (s.damaged ? cfg.policy.damagedRange : 1.), grid, now, budget);
}

template<class Alive> void forgetOld(Source& s, const Policy& p, int team, const Alive& alive, bool measure, double now)
{
    for (auto it = s.contacts.begin(); it != s.contacts.end(); )
    {
        auto target = alive.find(it->first);
        if (target == alive.end() || target->second.key != it->second.key || target->second.team == team ||
            (p.memory ? it->second.until <= now : measure))
            it = s.contacts.erase(it);
        else ++it;
    }
}

// Of several findings of one man the latest says where he is. Where he looks counts more than where he goes, and that more than nothing, whoever has measured him last.
void addTo(Tracks& result, const Tracks& contacts)
{
    for (const auto& track : contacts)
    {
        const auto old = result.find(track.first);
        if (old == result.end())
        {
            result[track.first] = track.second;
            continue;
        }
        const Sample was = old->second;
        const Sample& it = track.second;
        const bool later = it.time > was.time;
        const Sample& points = it.tells() > was.tells() || (it.tells() == was.tells() && later) ? it : was;
        if (later) old->second = it;
        old->second.heading = points.heading;
        old->second.facing = points.facing;
        old->second.echo = was.echo || it.echo;
        old->second.mission = was.mission || it.mission;
        old->second.plain = was.plain && it.plain;
    }
}

} // anonymous

void configure(AbilityGLCompTemplate* model, const char* key, const std::string& value)
{
    if (!model) return;
    functions::means(functions::RadarSystem, 1.0);
    Settings& cfg = registry().settings[model];
    cfg.matches.clear();
    cfg.resolved = false;
    if (!cfg.valid) return;
    if (!cfg.policy.configure(key, value))
    {
        const std::string option(key);
        if (option == "radarMapEffect" || option == "radarMapTexture" || option == "radarSound" ||
            option == "radarLoopSound" || option == "radarId" || option == "radarSoundCooldown" ||
            option == "radarPowerSound" || option == "radarPulseSound" ||
            option == "radarLostSound" || option == "radarFailureSound")
        {
            modlog::wrong("%s: ObjectTemplate.Ability.%s %s: not understood, this line is left out", modlog::where().c_str(), key, value.c_str());
            return;
        }
        modlog::wrong("%s: ObjectTemplate.Ability.%s %s: not understood, and so this radar is off", modlog::where().c_str(), key, value.c_str());
        cfg.valid = false;
        // Never save invalid input as executable console text or silently restore legacy scanning.
        cfg.text = "ObjectTemplate.Ability.radarShare None\n";
        return;
    }
    cfg.text += std::string("ObjectTemplate.Ability.") + key + " \"" + value + "\"\n";
}

std::string script(AbilityGLCompTemplate* model)
{
    auto it = registry().settings.find(model);
    return it == registry().settings.end() ? std::string() : it->second.text;
}
void forget(AbilityGLCompTemplate* model) { registry().settings.erase(model); }
void setBotReader(BotReader reader) { registry().reader = reader; }
void setJams(const Jams& jams) { registry().jams = jams; }

Sort sortOf(IObject* root)
{
    if (!root) return OnLand;
    if (root->queryInterface(IID_ISoldier)) return OnFoot;
    const auto* model = Layout::objectTemplate(root);
    switch (model ? vehicleKind(model) : Unknown)
    {
    case Infantry: return OnFoot;
    case Helicopter: case Aircraft: case Drone: case AirOther: return InTheAir;
    case Boat: case Ship: case SeaOther: return AtSea;
    default: return OnLand;
    }
}

unsigned beginMission(const Mission& mission, const std::vector<std::pair<std::string, std::string>>& settings)
{
    if (mission.team <= 0 || !(mission.radius > 0)) return 0;
    Registry& r = registry();
    Registry::Flight flight;
    flight.mission = mission;
    Policy& p = flight.cfg.policy;
    // As the drone of the game shows them: a beam that turns by four radians a second.
    p.share = Team;
    p.period = 1.5708;
    p.memory = 1.5;
    p.configure("radarTargets", "vehicles infantry stationaryweapon");
    for (const auto& line : settings)
        if (!p.configure(line.first, line.second))
            std::fprintf(stderr, "Ability.%s %s: no such setting for a mission, skipped\n", line.first.c_str(), line.second.c_str());
    flight.source.camp = mission.team;
    r.flights[++r.flight] = flight;
    return r.flight;
}
void moveMission(unsigned number, const Point& at)
{
    auto it = registry().flights.find(number);
    if (it != registry().flights.end()) it->second.mission.at = at;
}
void turnMission(unsigned number, float heading)
{
    auto it = registry().flights.find(number);
    if (it != registry().flights.end()) it->second.mission.heading = heading;
}
void endMission(unsigned number) { registry().flights.erase(number); }
bool missionBeam(unsigned number, unsigned& tick, double& period)
{
    const auto it = registry().flights.find(number);
    if (it == registry().flights.end() || it->second.source.cycle.since < 0) return false;
    const Policy& p = it->second.cfg.policy;
    const double ago = (WorldPref::getWorldTime() - it->second.source.cycle.since - p.startup) / WorldPref::getTickTime();
    tick = static_cast<unsigned>(static_cast<int>(WorldPref::getTickCount()) - static_cast<int>(std::floor(ago + .5)));
    period = p.sweepPeriod(false);
    return period > 0;
}
void missionSees(unsigned number, std::vector<Seen>& all)
{
    all.clear();
    auto it = registry().flights.find(number);
    if (it == registry().flights.end()) return;
    for (const auto& contact : it->second.source.contacts)
        all.push_back({contact.first, contact.second.position, contact.second.time, contact.second.kind == Infantry});
}

// [CHOSEN, not recovered] Ryan1490/OpenBF2#18. No enumeration, position
// disclosure or link from a track key to an object. Simulation thread only.
bool beaconCandidate(IPlayer* observer, IObject* object, float metres)
{
    const Registry& r = registry();
    const auto it = r.sources.find(object);
    if (it == r.sources.end() || !(metres > 0) || !std::isfinite(metres)) return false;
    const Source& s = it->second;
    if (!s.launched || !s.deployed || s.ended || s.remote || s.camp <= 0 ||
        !live(observer) || !observer->getIsAIPlayer() || observer->getTeam() == s.camp) return false;
    const auto cfg = r.settings.find(s.model);
    if (cfg == r.settings.end() || !cfg->second.valid || !cfg->second.policy.aiTarget ||
        destroyed(object) || !object->queryInterface(IID_IProjectileObject)) return false;
    auto* armor = static_cast<IArmorGLComp*>(Layout::armorComponent(object));
    if (!armor || !(armor->getMaxHitPoints() > 0 && armor->getHitPoints() > 0)) return false;
    const auto& a = observer->getVehicle()->getAbsolutePosition();
    const auto& b = object->getAbsolutePosition();
    if (!usable(a) || !usable(b)) return false;
    const double x = a.x-b.x, y = a.y-b.y, z = a.z-b.z;
    return x*x + y*y + z*z <= double(metres)*metres;
}
void vehicleType(IObjectTemplate* model, int type) { if (model) registry().hud[model] = type; }

void detach(AbilityGLComp* component)
{
    Registry& r = registry();
    auto old = r.components.find(component);
    if (old == r.components.end()) return;
    r.sources.erase(old->second);
    r.components.erase(old);
}

void attach(AbilityGLComp* component, AbilityGLCompTemplate* model, IObject* object)
{
    Registry& r = registry();
    detach(component);
    if (!object || r.original || !r.settings.count(model)) return;
    r.components[component] = object;
    Source& s = r.sources[object];
    s = Source();
    s.model = model;
}

void levelScriptsRan(bool server)
{
    Registry& r = registry();
    r.original = server && functions::has(functions::RadarSystem) && !functions::on(functions::RadarSystem);
    if (!r.original) return;
    r.sources.clear();                          // what the scripts of the level have made already
    r.components.clear();
}

// Whether the settings count here. A client goes by its server: one that offers nothing (of EA, or of another version) or says Legacy leaves
// every radar to the client, as the original game does.
static bool serverMeasures();

bool configured(IObject* o) { return o && registry().sources.count(o) && serverMeasures(); }

bool tells(IObject* vehicle, IPlayer* viewer)
{
    if (!vehicle || !viewer) return false;
    const bool aboard = viewer->getVehicle() && getRootParent(viewer->getVehicle()) == vehicle;
    if (!serverMeasures()) return aboard;
    bool own = false;
    for (const auto& item : registry().sources)
    {
        if (getRootParent(item.first) != vehicle || item.first->queryInterface(IID_IProjectileObject)) continue;
        const auto cfg = registry().settings.find(item.second.model);
        if (cfg == registry().settings.end() || !cfg->second.valid) continue;
        own = true;
        const Policy& p = cfg->second.policy;
        auto* seat = control(item.first);
        IPlayer* const operates = seat ? seat->getOccupingPlayer() : nullptr;
        if (p.permits(viewer == operates, aboard, aboard && viewer->getVehicle() == vehicle, 0, viewer->getSquadId(), operates ? operates->getSquadId() : 0, viewer->getIsCommander()))
            return true;
    }
    return !own && aboard;                      // without a line of the mod: as in the original game
}

// [CHOSEN, not recovered] #13. A new launch is the sole rearm point.
void beginProjectile(IObject* o)
{
    Registry& r = registry();
    if (r.sources.empty()) return;
    auto it = r.sources.find(o);
    if (it == r.sources.end()) return;
    Source& s = it->second;
    auto* model = s.model;
    signal(o, End);
    s = Source();
    s.model = model;
}

static void checkRest(Source& s, IObject* o, const Policy& p, double now)
{
    if (s.deployed || p.deploy != Rest) return;
    const double speed = velocity(o, false);
    if (!(speed <= p.restSpeed)) { s.still = -1; return; }
    if (s.still < 0 || now < s.still) s.still = now;
    if (now - s.still >= p.restTime) s.deployed = true;
}

void signal(IObject* o, Signal event, IPlayer* owner)
{
    auto it = registry().sources.find(o);
    if (it == registry().sources.end()) return;
    Source& s = it->second;
    if (event == End)
    {
        if (s.loop && s.playing) s.loop->reset();
        s.loop = nullptr;
        s.playing = false;
        s.ended = true;
        s.contacts.clear();
        return;
    }
    if (s.ended) return;
    if (event == HasSticky) { s.sticky = true; return; }
    auto cfg = registry().settings.find(s.model);
    if (cfg == registry().settings.end()) return;
    Trigger deploy = cfg->second.policy.deploy;
    if (deploy == Auto) deploy = s.sticky ? Sticky : Launch;
    if (event == Fired && owner && !s.launched)
    {
        s.owner = owner->getId();
        s.camp = owner->getTeam();
        // Ranked at launch, not component creation or pool checkout.
        s.generation = ++registry().generation;
        s.launched = true;
        s.deployed = deploy == Launch;
        if (s.camp <= 0 || (deploy == Sticky && !s.sticky)) { signal(o, End); return; }
        unsigned count = 0;
        IObject* oldest = o;
        unsigned generation = s.generation;
        for (auto& item : registry().sources)
        {
            Source& other = item.second;
            if (other.owner != s.owner || other.model != s.model || other.ended) continue;
            if (other.generation < generation) { generation = other.generation; oldest = item.first; }
            ++count;
        }
        if (count > cfg->second.policy.maximum) signal(oldest, End);
    }
    if (event == Hit) s.still = -1;
    if (s.launched && ((event == Hit && deploy == Impact) || (event == Stuck && deploy == Sticky)))
        s.deployed = true;
}

// [CHOSEN, not recovered] #14. DefaultProjectileSoundComp owns the one Looping sound.
bool holdLoop(IObject* o, IProjectileSoundComp* sound, bool predicted)
{
    auto it = registry().sources.find(o);
    if (it == registry().sources.end() || !serverMeasures()) return false;
    auto cfg = registry().settings.find(it->second.model);
    const auto* model = Layout::objectTemplate(o);
    if (cfg == registry().settings.end() || !model || cfg->second.policy.loop.empty() ||
        cfg->second.policy.loop != "s_" + lower(model->getName()) + "_looping") return false;
    if (!predicted) it->second.loop = sound;
    return true;
}

void replicatedLaunch(IObject* o)
{
    auto it = registry().sources.find(o);
    if (it == registry().sources.end() || !it->second.loop) return;
    Source& s = it->second;
    const auto cfg = registry().settings.find(s.model);
    if (cfg == registry().settings.end()) return;
    const Trigger trigger = cfg->second.policy.deploy;
    s.launched = s.remote = true;
    s.deployed = trigger == Launch || (trigger == Auto && !s.sticky);
}

static void playLoop(Source& s, bool active)
{
    if (!s.loop || s.playing == active) return;
    if (active) s.loop->activate();
    else s.loop->reset();
    s.playing = active;
}

void updateLoops()
{
    const double now = WorldPref::getWorldTime();
    for (auto& entry : registry().sources)
    {
        Source& s = entry.second;
        if (!s.remote || !s.loop) continue;
        auto cfg = registry().settings.find(s.model);
        if (cfg == registry().settings.end() || s.ended || destroyed(entry.first)) { playLoop(s, false); continue; }
        const Policy& p = cfg->second.policy;
        checkRest(s, entry.first, p, now);
        // Replicated physics controls audio only. It never grants a radar observation.
        playLoop(s, s.cycle.active(p, 1, s.deployed, now));
    }
}

#include "AbilityRadarLink.inl"

static bool serverMeasures()
{
    return (gameLogic && gameLogic->isServer()) || (view().session && !view().original);
}

bool delivered(int player)
{
    auto* const local = playerManager ? playerManager->getLocalHumanPlayer() : nullptr;
    if (local && local->getId() == player) return view().initialized;
    auto it = peers().find(player);
    return it != peers().end() && it->second.session && it->second.delivered;
}


void lostPlayer(IPlayer* player)
{
    if (!player) return;
    peers().erase(player->getId());
    for (auto& entry : registry().sources)
        if (entry.second.owner == player->getId()) signal(entry.first, End);
}

void shutdown()
{
    Registry& r = registry();
    for (auto& entry : r.sources) playLoop(entry.second, false);
    r.sources.clear();
    r.flights.clear();
    r.ghosts.clear();
    r.ghostShown.clear();
    r.identities.clear();
    r.reader = nullptr;
    r.components.clear();
    r.hud.clear();
    for (auto& cfg : r.settings)
    {
        cfg.second.matches.clear();
        cfg.second.resolved = false;
    }
    r.last = -1;
    r.rayStart = 0;
    r.warnedBudget = false;
    r.original = false;
    peers().clear();
    resetView();
}

void simulate()
{
    Registry& r = registry();
    if (!playerManager) return;
    std::vector<Ghost> phantoms[2];
    if (r.jams.ghosts)
        for (int team = 1; team <= 2; ++team) r.jams.ghosts(team, phantoms[team-1]);
    const bool nothing = r.sources.empty() && r.flights.empty() && phantoms[0].empty() && phantoms[1].empty();
    if (nothing && peers().empty() && !view().initialized && !r.reader) return;
    if (nothing)
    {
        r.identities.clear();
        if (r.reader)
            for (auto* player : playerManager->getPlayers())
                if (player && player->getIsAIPlayer()) r.reader(player, nullptr, 0);
        view().clear();
        for (auto& entry : peers()) queue(entry.second, nullptr, nullptr, WorldPref::getWorldTime());
        return;
    }
    const double now = WorldPref::getWorldTime();
    if (now < r.last)
    {
        for (auto& item : r.sources) { item.second.cycle = Cycle(); item.second.contacts.clear(); }
        peers().clear();
        resetView();
    }
    const bool measure = r.last < 0 || now < r.last || now - r.last >= .09999;
    if (measure) r.last = now;
    Grid grid;
    std::map<int, Viewer> viewers;
    // Reuse storage between steps. Keep dead owners until disconnect or a team change.
    static std::vector<std::pair<int,int>> teams;
    teams.clear();
    std::set<const IObject*> roots;
    auto& alive = r.identities;
    bool groundNeeded = false, seaNeeded = false;
    for (auto& item : r.settings)
    {
        Settings& cfg = item.second;
        if (!cfg.resolved && objectTemplateManager)
        {
            for (const auto* list : {&cfg.policy.include.names, &cfg.policy.exclude.names})
                for (const auto& name : *list)
                    if (!objectTemplateManager->getTemplate(name))
                        std::fprintf(stderr, "Ability radar unknown model: %s\n", name.c_str());
            cfg.resolved = true;
        }
        if (cfg.valid && (!cfg.policy.low.values.empty() || !cfg.policy.high.values.empty()))
        {
            groundNeeded |= cfg.policy.altitudeMode == AltitudeMode::Ground;
            seaNeeded |= cfg.policy.altitudeMode == AltitudeMode::SeaLevel;
        }
    }
    for (IPlayer* player : playerManager->getPlayers())
    {
        if (player) teams.emplace_back(player->getId(), player->getTeam());
        if (!live(player)) continue;
        IObject* seat = player->getVehicle();
        IObject* root = getRootParent(seat);
        IPlayerControlObject* pco = findOwningPlayerControlObject(seat);
        if (!pco || !root || destroyed(root)) continue;
        const bool foot = seat == player->getDefaultVehicle();
        if (!foot && (pco->getOccupingPlayer() != player || pco->getOccupingObject() != player->getDefaultVehicle())) continue;
        viewers.emplace(player->getId(), Viewer{player, root, pco, pco == control(root)});
        if (!roots.insert(root).second) continue;
        auto& identity = alive[root->getObjectId()];
        if (identity.root != root || identity.team != player->getTeam())
            identity = {root, player->getTeam(), ++r.generation};
        if (!measure) continue;
        const Vec3& pos = root->getAbsolutePosition();
        const auto* model = Layout::objectTemplate(root);
        if (!model || !usable(pos)) continue;
        auto* soldier = static_cast<ISoldier*>(root->queryInterface(IID_ISoldier));
        grid[{cell(pos.x), cell(pos.z)}].push_back({root, identity.key, model, soldier ? Infantry : vehicleKind(model),
            player->getTeam(), soldier && soldier->getPose() == SoldierPose_Prone, velocity(root, foot),
            groundNeeded || seaNeeded ? surfaceHeights(pos, groundNeeded) : Heights{}});
    }
    for (auto it = alive.begin(); it != alive.end(); )
    {
        if (!roots.count(it->second.root)) it = alive.erase(it);
        else ++it;
    }
    std::map<int, Tracks> filtered;
    Feeds feeds;
    unsigned budget = 256;
    unsigned masked = 0, resume = 0;
    for (auto& item : r.sources)
    {
        IObject* o = item.first;
        Source& s = item.second;
        auto cfg = r.settings.find(s.model);
        if (cfg == r.settings.end() || !cfg->second.valid || s.ended || s.model->getRadarRadius() <= 0 ||
            destroyed(o))
        {
            if (s.launched && !s.ended) signal(o, End);
            playLoop(s, false); s.contacts.clear(); s.cycle = Cycle(); continue;
        }
        const Policy& p = cfg->second.policy;
        const bool projectile = o->queryInterface(IID_IProjectileObject) != nullptr;
        IObject* root = projectile ? nullptr : getRootParent(o);
        auto* seat = control(o);
        auto* driver = control(root);
        IPlayer* owner = nullptr;
        bool occupied = false, driving = false, equipped = false;
        if (!projectile) for (const auto& v : viewers)
        {
            const Viewer& user = v.second;
            if (!projectile && !seat && user.seat->getActiveWeapon(0) == o)
            {
                equipped = true;
                owner = user.player;
                root = user.root;
                driver = control(root);
            }
            if (user.root != root) continue;
            occupied = true;
            driving |= user.driver;
            if (user.seat == seat || user.player->getDefaultVehicle() == o) owner = user.player;
        }
        int team = driver ? driver->getTeam() : 0;
        if (projectile)
        {
            if (!s.launched) continue;
            team = s.camp;
            auto camp = std::find_if(teams.begin(), teams.end(), [&](const auto& pair){ return pair.first == s.owner; });
            if (camp == teams.end() || camp->second != team) { signal(o, End); continue; }
            auto it = viewers.find(s.owner);
            if (it != viewers.end() && it->second.player->getTeam() == team) owner = it->second.player;
            checkRest(s, o, p, now);
        }
        const bool soldier = o->queryInterface(IID_ISoldier) != nullptr;
        Activation rule = p.activation;
        if (rule == Automatic)
            rule = projectile ? Deployed : soldier ? Always : !seat ? Equipped : o == root ? Occupied : SeatOccupied;
        bool eligible = rule == Always || (rule == Driver && driving) || (rule == Occupied && occupied) ||
            (rule == SeatOccupied && owner) || (rule == Equipped && equipped) || (rule == Deployed && s.deployed);
        if (projectile) eligible &= s.deployed;
        if (soldier) eligible &= owner != nullptr;
        if (root && destroyed(root)) eligible = false;
        if (owner && owner->getTeam() != team) owner = nullptr;
        if (!projectile && !seat && !equipped) eligible = false;
        if (s.cycle.team != team) s.contacts.clear();
        const auto condition = eligible ? service(root, cfg->second) : Condition::Normal;
        const bool impaired = condition == Condition::Damaged;
        if (s.damaged != impaired)
        {
            s.cycle.previous = -1;
            s.contacts.clear();
            s.damaged = impaired;
        }
        if (condition == Condition::Offline) eligible = false;
        const bool active = s.cycle.active(p, team, eligible, now);
        if (projectile && eligible && p.duration && s.cycle.since >= 0 &&
            now - s.cycle.since - p.startup >= p.duration)
        { signal(o, End); continue; }
        playLoop(s, active);
        if (!active) s.contacts.clear();
        if (!eligible || team <= 0) continue;

        forgetOld(s, p, team, alive, measure, now);
        if (active && measure)
        {
            // Resume at the first unserved source without reordering channels.
            const bool needsRay = p.occlusion != Occlusion::None;
            const bool scheduled = !needsRay || masked++ >= r.rayStart;
            if (scheduled && needsRay && !budget)
            {
                if (!resume) resume = masked - 1;
                if (!r.warnedBudget)
                {
                    r.warnedBudget = true;
                    std::fprintf(stderr,"Ability radar visibility budget reached, resuming next scan\n");
                }
            }
            else if (scheduled) scan(s, cfg->second, o, grid, now, budget);
        }
        for (const auto& v : viewers)
        {
            const Viewer& user = v.second;
            IPlayer* player = user.player;
            if (player->getTeam() != team || (player->getIsAIPlayer() && !r.reader)) continue;
            if (!p.permits(player == owner, root && user.root == root && !soldier, user.driver,
                user.seat->getPcoId(), player->getSquadId(), owner ? owner->getSquadId() : 0, player->getIsCommander())) continue;
            Tracks* result = nullptr;
            if (!player->getIsAIPlayer())
            {
                Feed& feed = feeds[v.first];
                if (seat && root == user.root && Layout::objectTemplate(o) && feed.channels.size() < 4)
                {
                    static const Tracks silence;
                    feed.channels.push_back({Layout::objectTemplate(o)->getId(), seat->getPcoId(),
                        s.cycle.since, o == root, active, r.jams.deaf && r.jams.deaf(player) ? &silence : &s.contacts, s.damaged});
                    continue;
                }
                result = &feed.shared;
            }
            else result = &filtered[v.first];
            if (!r.jams.deaf || !r.jams.deaf(player)) addTo(*result, s.contacts);
        }
    }
    // [CHOSEN, not recovered] docs/ability-radar.md, Missions.
    for (auto it = r.flights.begin(); it != r.flights.end(); )
    {
        Registry::Flight& flight = it->second;
        const Mission& mission = flight.mission;
        if (now >= mission.until) { it = r.flights.erase(it); continue; }
        Source& s = flight.source;
        const Policy& p = flight.cfg.policy;
        const bool active = s.cycle.active(p, mission.team, true, now);
        forgetOld(s, p, mission.team, alive, measure, now);
        if (active && measure)
        {
            const Vec3 pos = {mission.at.x, mission.at.y, mission.at.z}, eye = {pos.x, pos.y + mission.height, pos.z};
            const float turn = mission.heading * .017453293f, c = std::cos(turn), s_ = std::sin(turn);
            // Its right is on the left: the beam of the game goes round against the clock (0x0077B280, 0x007827A0).
            const float level[16] = {-c,0,s_,0, 0,1,0,0, s_,0,c,0, 0,0,0,1};
            scan(s, flight.cfg, nullptr, pos, eye, level, mission.radius, grid, now, budget, mission.line.on ? &mission.line : nullptr);
        }
        if (measure && mission.follows > 0)
            for (auto& contact : s.contacts)
            {
                Sample& sample = contact.second;
                const auto who = alive.find(contact.first);
                if (who == alive.end() || now - sample.time > mission.follows) continue;
                const Vec3& q = const_cast<IObject*>(who->second.root)->getAbsolutePosition();
                if (!usable(q) || (r.jams.hides && r.jams.hides(mission.team, {q.x, q.y, q.z}, -1.f))) continue;
                sample.position = {q.x, q.y, q.z};
                sample.course.found(q.x, q.z);
                point(sample, who->second.root, p.tells(sample.kind, Tells::Facing));
            }
        for (const auto& v : viewers)
        {
            IPlayer* player = v.second.player;
            if (player->getTeam() != mission.team || (player->getIsAIPlayer() && !r.reader)) continue;
            // Whoever commands has sent it up. None but he, the squad that it goes along with, or everybody.
            if (!player->getIsCommander() && p.share != Team && !(p.share == Squad && mission.squad > 0 && player->getSquadId() == mission.squad)) continue;
            Tracks& result = player->getIsAIPlayer() ? filtered[v.first] : feeds[v.first].shared;
            if (!r.jams.deaf || !r.jams.deaf(player)) addTo(result, s.contacts);
        }
        ++it;
    }
    for (const auto& v : viewers)
    {
        IPlayer* player = v.second.player;
        const int team = player->getTeam();
        if (team < 1 || team > 2 || player->getIsAIPlayer() || phantoms[team-1].empty()) continue;
        Tracks& result = feeds[v.first].shared;
        if (r.jams.deaf && r.jams.deaf(player)) continue;
        for (const Ghost& one : phantoms[team-1])
        {
            unsigned& key = r.ghosts[one.number];
            if (!key) key = ++r.generation;
            // Shown as often as a drone shows somebody, each at another moment.
            const double turn = std::fmod(now + .31*(one.number % 5u), 1.5708), time = now - turn;
            Sample& shown = r.ghostShown[one.number];
            if (shown.key != key || shown.time < time - .01) 
            {
                // He looks where he goes, or his mark would tell that he is none.
                const float dx = one.at.x - shown.position.x, dz = one.at.z - shown.position.z;
                const float turn = shown.key == key && dx*dx + dz*dz > .04f ? static_cast<float>(std::atan2(dx, dz)) : shown.key == key && shown.heading != noHeading ? shown.heading : float(one.number % 63u) * .1f;
                shown = {one.at, time, time + 1.5, key, Infantry, 0u, turn, true, false, true};     // told as one whom a drone has found
            }
            if (shown.expiry() > now) result[0x80000000u | one.number] = shown;
        }
    }
    if (phantoms[0].empty() && phantoms[1].empty()) { r.ghosts.clear(); r.ghostShown.clear(); }
    if (measure) r.rayStart = resume;
    if (r.reader)
    {
        std::vector<Reading> readings;
        for (auto* player : playerManager->getPlayers())
        {
            if (!player || !player->getIsAIPlayer()) continue;
            readings.clear();
            auto row = filtered.find(player->getId());
            if (row != filtered.end())
            {
                for (const auto& track : row->second)
                {
                    const Sample& s = track.second;
                    if (s.expiry() > now) readings.push_back({s.key, s.position, s.time, s.expiry()});
                }
                filtered.erase(row);
            }
            r.reader(player, readings.data(), static_cast<unsigned>(readings.size()));
        }
    }
    publish(viewers, feeds, now);
}

bool simulateFrame(bool playing)
{
    if (!playing)
    {
        Registry& r = registry();
        if (r.last >= 0)
        {
            for (auto& item : r.sources)
            {
                item.second.cycle = Cycle();
                playLoop(item.second, false);
                item.second.contacts.clear();
                if (item.second.launched) item.second.ended = true;
            }
            r.identities.clear();
            r.flights.clear();
            r.last = -1;
            peers().clear();
            resetView();
        }
        return false;
    }
    simulate();
    return !peers().empty();
}

} // radar
}}} // dice::hfe::world
