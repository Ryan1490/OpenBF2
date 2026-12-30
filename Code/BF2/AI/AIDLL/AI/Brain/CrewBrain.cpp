// [CHOSEN, not recovered] docs/bot-brain.md

#include "CrewBrain.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <map>

#include "BrainLog.h"
#include "BrainSettings.h"
#include "CommanderBrain.h"
#include "CrewRules.h"
#include "CrossingRules.h"
#include "DriverBody.h"
#include "Objectives.h"
#include "SniperBrain.h"
#include "SoldierBrain.h"
#include "SquadBrain.h"
#include "WayBlocks.h"
#include "WorkBrain.h"
#include "../AIBot/BotMain.h"
#include "../AIBotBehaviour/BoatUse.h"
#include "../AIBot/BotNavigation.h"
#include "../AIBot/CommunicationAgent.h"
#include "../AIBot/SquadCoordinator.h"
#include "../AIBot/SquadMember.h"
#include "../AIBot/WaypointList.h"
#include "../AIKnowledge/BFInformationEnvironment.h"
#include "../AIKnowledge/IPIArmament.h"
#include "../AIKnowledge/IPIControlInfo.h"
#include "../AIKnowledge/IPIMobile.h"
#include "../AIKnowledge/IPIPhysical.h"
#include "../AIKnowledge/IPIUnit.h"
#include "../AIKnowledge/Information.h"
#include "../AIKnowledge/WeaponInfo.h"
#include "../AIPlanInterpreter/MouseControl.h"
#include "../AIUtils/WeaponInfoManager.h"
#include "../Main/CommonSingletonServer.h"
#include "../Main/IBotManager.h"
#include "../Main/InformationManager.h"
#include "../Navmesh/NavmeshSystem.h"
#include "../../../AIInterface/BFKnowledge/BFGameEffector.h"
#include "../../../AIInterface/BFKnowledge/AIPlayer.h"
#include "../../../AIInterface/BFKnowledge/AIPlayerFactory.h"
#include "../../../AIInterface/BFKnowledge/BFGame.h"
#include "../../../AIInterface/BFKnowledge/IAIObject.h"
#include "../../../../Game/Command/CommandDesk.h"
#include "../../../../IO/Input/PlayerInput.h"
#include "../../../../Math/Mat4.h"

namespace dice {
namespace hfe {
namespace ai {
namespace brain {

namespace {

const double kEvery = 0.4;                  // seconds between two looks at every ride
const double kOffers = 1.2;                 // and between two at the vehicles nobody uses
const double kWritten = 2.0;                // and between two lines about each driver
const unsigned int kAsks = 0x20000;         // the ways of rides; below it are those of the bots and the squads
const float kLane = 4.4f;                   // metres: the widest vehicle, and a hand's breadth on each side
const float kAsideMost = 5.0f;              // metres off its way
const int kWalks = 400000;                  // who asks for the way of a man to his seat, and his number
const float kRuns = 4.5f;                   // metres a second, on such a way
const float kThere = 7.0f;                  // metres from its stop
const double kStays = 10.0;                 // seconds one who is to get off may still sit there
const double kUnled = 30.0;                 // seconds a vehicle is left to the original when nothing comes of a ride
const double kApart = 20.0;                 // seconds before he gets back into what he has left
const float kCalled = 90.0f;                // metres from which those who got off it come back when it goes on
const int kThrough = 0x40000;               // the ways through what stops a passage up
const int kShores = 0x60000;                // and from the water to where they go
const float kBlast = 14.0f;                 // metres round a wreck where nobody of ours may stand when it is shot at
const double kClears = 60.0;                // seconds at most
const float kMoves = 40.0f;                 // metres to something in the way that a man goes to move

// A bot who is alive.
struct Man
{
    BotMain* bot = 0;
    Information* own = 0;                   // the soldier, or the seat
    unsigned int id = 0;
    int side = 0, key = 0;
    Vec3 at = {0.0f, 0.0f, 0.0f};
    bool foot = false;                      // on foot, and the brain may send him
    unsigned int vehicle = kNobody, seat = kNobody;
};

struct Seat
{
    unsigned int handle = kNobody;
    SeatOffer offer;
    unsigned int bot = kNobody;             // whose it is
    bool taken = false;                     // he sits in it
    bool leaves = false;                    // he is to get off
    bool closed = false;                    // somebody else sits there
    double since = 0.0;
    // the way he has to walk to it
    bool walked = false;                    // it is known
    float metres = 0.0f;
    double due = 0.0;                       // when he should be there
    Vec3 was = {0.0f, 0.0f, 0.0f};          // where he was a moment ago, and when he last got on
    double movedAt = 0.0;
};

struct Ride
{
    int number = 0, side = 0, key = 0;      // the squad whose goal it has
    unsigned int vehicle = kNobody, object = 0;
    std::string name;
    std::vector<Seat> seats;                // the wheel first
    RideMind mind;
    Vec3 at = {0.0f, 0.0f, 0.0f};
    float half = 1.0f;
    int body = -1;
    bool boat = false;
    bool armour = false;                    // the driver has a gun: its crew stays
    double began = 0.0, pressedAt = -1000.0;
    float reach = 20.0f;                    // seconds he has to get to the wheel
    bool given = false;                     // up: everyone out, at once
    // where it goes
    bool hasGoal = false, owned = false;
    Vec3 goal = {0.0f, 0.0f, 0.0f};
    float radius = 10.0f;
    Vec3 post = {0.0f, 0.0f, 0.0f};         // on its round while everything is ours
    int round = 0;
    double postAt = 0.0;
    // its way there
    std::vector<Vec3> way;
    float length = 0.0f, along = 0.0f;
    bool asks = false, noWay = false;
    double noWayAt = -1000.0, wayAt = 0.0;
    float before = -1.0f;                   // metres it had to go when something stopped its way up, < 0 for nothing
    double goalAt = 0.0;                    // when it last had a goal
    int guard = -1;                         // of a car: the seat of the one who stays at the gun while the others take the flag
    double coversAt = 0.0, dangerAt = 0.0;  // when he last had somebody to cover, and an enemy on the way
    bool idle = false;                      // nobody for a while
    std::vector<unsigned int> off;          // those who got off where it stands
    double calledAt = -1000.0;              // when it called them back
    int lifts = -1;                         // the human it goes to pick up, by his number
    bool liftThere = false;                 // it is where he is
    double liftAt = -1000.0;
    // what stops a passage up on its way
    unsigned int clears = 0;                // it gets that out of the way, 0 for nothing
    ClearWay how = ClearNone;
    unsigned int tries = 0;                 // it looks for the way through that one
    int step = 0, from = 0;                 // of that; the side it comes from
    float sides[2] = {0.0f, 0.0f};          // metres to either side, < 0 for no way
    std::vector<Vec3> toSides[2];
    double nextTry = 0.0, workAt = 0.0, movedAt = 0.0, doneAt = -1.0;
    bool blocks = false;                    // it stands in a passage itself, and stops the way up
    bool makesWay = false;                  // it goes to where it does not: there
    Vec3 aside = {0.0f, 0.0f, 0.0f};
    Vec3 was = {0.0f, 0.0f, 0.0f}, last = {0.0f, 0.0f, 0.0f};       // where that stood, and stands
    int shots = 0;
    bool vain = false;                      // it has pushed for nothing
    double shotAt = 0.0;
    float yawError = 0.0f, pitchError = 0.0f;
    double givenAt = 0.0;
    Vec3 wayTo = {0.0f, 0.0f, 0.0f}, wayEnd = {0.0f, 0.0f, 0.0f};       // the goal, and how near it gets
    // of a boat: where its people go ashore
    int seeks = 0;                          // that is looked for: 1 from the water next to the goal, 2 from where it lies
    Vec3 offing = {0.0f, 0.0f, 0.0f}, shore = {0.0f, 0.0f, 0.0f};
    Vec3 mast = {0.0f, 0.0f, 0.0f};         // the pole of the flag, else the goal
    float ashore = 0.0f;                    // metres to go on foot from there
    double adrift = -1.0;                   // since when it knows no way, < 0: it does
    // and where on it it stops
    bool hasStop = false, letsOff = false;  // at this one the passengers get off, and armour goes on
    MissionKind told = MissionNone;         // what a player has told them
    bool early = false;                     // for an enemy on the way
    bool views = false;                     // its gun has the flag in sight from there
    Vec3 stop = {0.0f, 0.0f, 0.0f};
    float best = 1e9f;                      // metres to it: the least so far
    double bestAt = 0.0;
    // armour that has taken much
    bool mends = false;                     // it falls back, or stands there until it is mended
    double mendsAt = 0.0, mendedAt = -1000.0;
    Vec3 refuge = {0.0f, 0.0f, 0.0f};
    // caught somewhere
    std::vector<Vec3> trail;                // where it has driven, a place every four metres
    Vec3 caught = {0.0f, 0.0f, 0.0f};
    int frees = 0;                          // tries to get away from there
    double freesAt = -1000.0;               // when the last one began
    bool wasAhead = true;                   // it was going forward
    bool backs = false, shifts = false;     // it goes to the refuge first; to shoot from there
    double backsUntil = 0.0;
};

typedef std::pair<unsigned int, double> Left;       // an object, and when
typedef std::pair<unsigned int, double> Wish;       // a seat, and until when

std::map<unsigned int, Ride> rides;         // by object
std::map<unsigned int, unsigned int> riders;        // by bot: the object of his ride
std::map<unsigned int, Left> lefts;         // by bot: what he got out of last
struct Landing { double time; Vec3 at; };
std::map<unsigned int, Landing> landed;     // by bot: when and where a boat has put him ashore
std::vector<Vec3> berths;                   // where a boat has lain and waited for somebody: there comes another
std::map<unsigned int, Wish> wishes;        // by bot: what else he has set out for
std::map<unsigned int, double> calls;       // by bot: until when he is to wait for a seat in what has brought him
struct Shy { double until = -1000.0, last = -1000.0; int times = 0; };
std::map<unsigned int, Shy> shies;          // by object: nobody has got to it, or it is no good
std::map<unsigned int, double> unled;       // by object: left to the original, whoever sits in it, until when
std::map<unsigned int, double> kept;        // by object: for those whom their leader sends into it, until when
std::map<std::pair<unsigned int, unsigned int>, double> gaveUp;     // by vehicle and what stops the way up, until when
std::map<std::pair<unsigned int, int>, double> cutOff;     // by vehicle and squad: no way from there to near its goal, until when
std::map<unsigned int, double> unwanted;    // by object: it stops the way up, somebody should drive it off; until when
std::map<int, double> answered;             // by human: when a driver said that he would come for him, or not
std::map<unsigned int, double> written;     // by bot: his last line in Vehicle.log
std::vector<Man> men;
struct Birth { Vec3 at; double time; int side; };
std::vector<Birth> births;                  // where they came to life lately
std::map<unsigned int, bool> lives;         // by bot
std::map<unsigned int, double> banned;      // by primary seat: a bot was stuck in it, and the engine lets no other in; when
struct Over { double since = -1000.0, seen = -1000.0, said = -1000.0; };
std::map<unsigned int, Over> over;          // by bot: what he does not jump onto out of an aircraft
struct Return { int group = 0; double until = -1000.0; };
std::map<unsigned int, Return> returns;     // by bot: where he comes back to life
double lastTime = 0.0, nextThink = 0.0, nextOffer = 0.0;
int lastNumber = 0;

IAIPlayerFactory* players() { return static_cast<IAIPlayerFactory*>(CommonSingletonServer::m_iaiPlayerFactory); }
Information* infoOf(unsigned int handle) { return handle == kNobody ? 0 : informationManager->getInformation(handle); }
bool isUpset(Information* vehicle) { return vehicle->getTransformation().m[5] < 0.2f; }
float healthOf(Information* vehicle) { return vehicle->getPhysical() ? static_cast<float>(vehicle->getPhysical()->getHealth()) : 0.0f; }
float bail() { return IBotManager::instance->getVehicleBailValue(); }

float lineOf(Information* seat) { return seat && seat->getUnit() ? seat->getUnit()->getBailOutHealth() : -1.0f; }

// The share of its health below which he gets out.
float shareOf(unsigned int bot, Information* seat, Information* primary, bool atWheel)
{
    return getsOutBelow(lineOf(seat), lineOf(primary), atWheel, bail(),
                        std::max(-kNerves, std::min(kNerves, (0.5f - personalityOf(bot).courage) * 0.16f)));
}

// The seats of a vehicle, the wheel first.
std::vector<unsigned int> seatsOf(Information* primary, int side)
{
    std::vector<unsigned int> seats(1, primary->getHandle());
    int iterator = 0;
    for (unsigned int seat = primary->getFirstSecondaryObject(iterator, side); infoOf(seat);
         seat = primary->getSecondaryObject(iterator, side))
        seats.push_back(seat);
    return seats;
}

// Something that rolls, and that the mesh knows; by its primary seat.
const NavmeshVehicle* wheelsOf(Information* primary)
{
    if (!primary || !primary->isPrimary() || primary->isOfType(ITSoldier) || primary->isOfType(ITAir) || primary->isOfType(ITNaval)
        || primary->isOfType(ITFixed) || !primary->getMobile() || !primary->getUnit() || !primary->getPhysical() || !primary->getAIObject())
        return 0;
    NavmeshSystem& mesh = NavmeshSystem::instance();
    const NavmeshVehicle* const vehicle = mesh.vehicle(primary->getObjectId());
    const int body = vehicle && !vehicle->wreck ? mesh.bodyOf(*vehicle) : -1;
    return body == BodyJeep || body == BodyArmour || body == BodyTank ? vehicle : 0;
}

// Something that sails, on water that the mesh knows; by its primary seat.
const NavmeshVehicle* hullOf(Information* primary)
{
    if (!(tuning().Cross_active > 0.0f) || !primary || !primary->isPrimary() || primary->isOfType(ITFixed) || !water::isBoat(primary) || !primary->getMobile()
        || !primary->getUnit() || !primary->getPhysical() || !primary->getAIObject())
        return 0;
    NavmeshSystem& mesh = NavmeshSystem::instance();
    const NavmeshVehicle* const vehicle = mesh.vehicle(primary->getObjectId());
    return vehicle && !vehicle->wreck && mesh.bodyOf(*vehicle) == BodyBoat ? vehicle : 0;
}

// Whatever a squad rides in.
const NavmeshVehicle* riddenOf(Information* primary)
{
    const NavmeshVehicle* const wheels = wheelsOf(primary);
    return wheels ? wheels : hullOf(primary);
}

float gunOf(Information* seat)
{
    IPIUnit* const unit = seat->getUnit();
    float best = 0.0f;
    for (int i = 0; unit && seat->hasArmament() && i < 3 && i < unit->getNBattleStrengths(); ++i)
        best = std::max(best, unit->getBattleStrengths()[i]);
    return best;
}

float arcOf(Information* seat)
{
    const IPIControlInfo* const control = seat->getControlInfo();
    return control ? control->getCameraRelativeMaxRotation().x - control->getCameraRelativeMinRotation().x : 0.0f;
}

const Man* manOf(unsigned int bot)
{
    for (std::size_t i = 0; i < men.size(); ++i)
        if (men[i].id == bot)
            return &men[i];
    return 0;
}

Ride* rideOf(unsigned int bot)
{
    const std::map<unsigned int, unsigned int>::const_iterator it = riders.find(bot);
    if (it == riders.end())
        return 0;
    const std::map<unsigned int, Ride>::iterator ride = rides.find(it->second);
    return ride == rides.end() ? 0 : &ride->second;
}

Seat* seatOf(Ride& ride, unsigned int bot)
{
    for (std::size_t i = 0; i < ride.seats.size(); ++i)
        if (ride.seats[i].bot == bot)
            return &ride.seats[i];
    return 0;
}

int crewOf(const Ride& ride, bool aboard)
{
    int count = 0;
    for (std::size_t i = 0; i < ride.seats.size(); ++i)
        count += ride.seats[i].bot != kNobody && (!aboard || ride.seats[i].taken) ? 1 : 0;
    return count;
}

// By the object, which stays the same: what a side knows about a vehicle is thrown away and made anew, with another handle, when
// someone gets in or out.
unsigned int objectOf(unsigned int primary)
{
    Information* const info = infoOf(primary);
    return info ? info->getObjectId() : kNobody;
}

bool hasJustLeft(unsigned int bot, unsigned int primary, double time)
{
    const std::map<unsigned int, Left>::const_iterator was = lefts.find(bot);
    return was != lefts.end() && was->second.first != kNobody && was->second.first == objectOf(primary) && time - was->second.second < kApart;
}

// Nobody goes to it for a while, twice as long each time.
void shun(unsigned int object, double time)
{
    Shy& shy = shies[object];
    shy.times = time - shy.last > 300.0 ? 0 : std::min(shy.times + 1, 4);
    shy.last = time;
    shy.until = time + 30.0 * (1 << shy.times);
}

void tell(const Ride& ride, const char* what)
{
    say(LogSquad, "ride %d of squad %d: %s at %.0f/%.0f: %s", ride.number, ride.key, ride.name.c_str(), ride.at.x, ride.at.z, what);
}

// ---- who there is

void muster(double time)
{
    men.clear();
    std::map<unsigned int, bool> before;
    before.swap(lives);
    const int count = IBotManager::instance->getBotCount();
    for (int i = 0; i < count; ++i)
    {
        BotMain* const bot = static_cast<BotMain*>(IBotManager::instance->getBotFromId(i));
        if (!bot || !leads(bot) || bot->isDeactivated() || bot->isDead() || bot->getManDown() || !bot->getPlayer()
            || !bot->getPlayer()->getIsAlive() || (bot->getSide() != 1 && bot->getSide() != 2) || (ledByPlayer(bot) && !toldOf(bot))
            || isPosted(bot))
            continue;
        Information* const own = selfOf(bot);
        if (!own)
            continue;
        Man man;
        man.bot = bot;
        man.own = own;
        man.id = bot->getBotId();
        man.side = bot->getSide();
        man.key = isOnHisOwn(bot) ? 200000 + static_cast<int>(man.id) : squadKey(bot);
        man.at = own->getPosition();
        if (own->isOfType(ITSoldier))
            man.foot = isFree(bot, own) && !keepsOff(bot, 0) && !isNested(bot) && !(swims(own) && wantedSeat(man.id) != kNobody);      // to the boat beside him
        else
        {
            man.seat = own->getHandle();
            man.vehicle = own->isPrimary() ? man.seat : own->getPrimaryObject(man.side);
        }
        men.push_back(man);
        lives[man.id] = true;
        if (!before.count(man.id) && !before.empty())
        {
            const Birth birth = {man.at, time, man.side};
            births.push_back(birth);
        }
    }
    while (!births.empty() && (time - births.front().time > 40.0 || births.front().time > time))
        births.erase(births.begin());
}

// Whether a human sits in it, or somebody of the other side. What has just been destroyed has no seat left to look at.
// `players`: whether a player of his own side counts, whose vehicle the squads leave alone; `key`: unless he is of that squad.
bool isOthers(Information* primary, int side, bool players = true, int key = -1)
{
    const std::vector<unsigned int> seats = seatsOf(primary, side);
    for (std::size_t i = 0; i < seats.size(); ++i)
    {
        Information* const one = infoOf(seats[i]);
        IAIObject* const seat = one ? one->getAIObject() : 0;
        const int player = seat ? seat->getPlayerId() : -1;
        IAIPlayer* const who = player < 0 ? 0 : brain::players()->getPlayerFromId(player);
        // One of the squad that rides in it is with them, as long as he leaves the wheel to them.
        const bool mate = who && key > 0 && i > 0 && who->getSide() == side && desk() && side * 1000 + desk()->squadOf(player) - 1 == key;
        if (who && ((players && !who->getIsAIPlayer() && !mate) || who->getSide() != side))
            return true;
    }
    return false;
}

// Metres to the nearest human of the side who is on foot close by, < 0 without one.
float humanNear(const Vec3& at, int side, float within)
{
    float best = -1.0f;
    const std::vector<IAIPlayer*>& all = players()->getAllPlayers();
    for (std::size_t i = 0; i < all.size(); ++i)
    {
        if (!all[i] || all[i]->getIsAIPlayer() || all[i]->getSide() != side || !all[i]->getIsAlive() || all[i]->isManDown())
            continue;
        IAIObject* const object = all[i]->getCurrentVehicle();
        Information* const info = object ? infoOf(object->getInformation(side)) : 0;
        const float away = info && info->isOfType(ITSoldier) ? flat(info->getPosition(), at) : 1e9f;
        if (away < within && (best < 0.0f || away < best))
            best = away;
    }
    return best;
}

// ---- rides

bool isCalled(const Ride& ride, const Man& man, double time)
{
    return man.key == ride.key && time - ride.calledAt < 60.0 && std::find(ride.off.begin(), ride.off.end(), man.id) != ride.off.end();
}

// Whether one of those it has called back may still come: he is on foot, not too far, and has a long way to go. One who fights
// may be done with it in a moment.
bool mayComeBack(const Ride& ride, const Man& man, double time)
{
    if (!ride.hasGoal || !isCalled(ride, man, time) || !man.own->isOfType(ITSoldier) || riders.count(man.id) || hasJustLeft(man.id, ride.vehicle, time))
        return false;
    const float away = flat(man.at, ride.at);
    Information* const primary = infoOf(ride.vehicle);
    if (!primary || !(healthOf(primary) > boardsAbove(primary, ride.side)))
        return false;                       // he would get out again at once
    return away < kCalled && rideGain(flat(man.at, ride.goal) * 1.2f, away, flat(ride.at, ride.goal) * 1.2f, tuning().Crew_dismount) > tuning().Crew_gain;
}

int comeBack(const Ride& ride, double time)
{
    int count = 0;
    for (std::size_t i = 0; i < ride.off.size(); ++i)
        if (const Man* const man = manOf(ride.off[i]))
            count += mayComeBack(ride, *man, time) ? 1 : 0;
    return count;
}

void release(Ride& ride, Seat& seat, const char* why, double time)
{
    if (seat.bot == kNobody)
        return;
    const std::map<unsigned int, unsigned int>::iterator mine = riders.find(seat.bot);
    if (mine != riders.end() && mine->second == ride.object)
        riders.erase(mine);
    if (why)
        say(LogSquad, "ride %d: bot %u: %s", ride.number, seat.bot, why);
    seat.bot = kNobody;
    seat.taken = seat.leaves = false;
    seat.since = time;
}

void promise(Ride& ride, Seat& seat, unsigned int bot, double time)
{
    seat.bot = bot;
    seat.taken = seat.leaves = false;
    seat.since = time;
    riders[bot] = ride.object;
    wishes.erase(bot);
    calls.erase(bot);
    const Man* const man = manOf(bot);
    seat.walked = false;
    seat.metres = man ? flat(man->at, ride.at) * 1.3f : 0.0f;
    seat.due = time + 5.0 + seat.metres / kRuns;
    seat.was = man ? man->at : ride.at;
    seat.movedAt = time;
    if (seat.offer.wheel)
        ride.reach = static_cast<float>(time - ride.mind.since) + 8.0f + seat.metres / 2.5f;
}

bool isDeep(const Vec3& at) { return isWet(at, kWades); }

// How far it really is for those who are on their way to it: there may be a wall between. Who would take too long gets no seat.
void walkUp(Ride& ride, double time)
{
    const Seat& wheel = ride.seats[0];
    for (std::size_t i = 0; i < ride.seats.size(); ++i)
    {
        Seat& seat = ride.seats[i];
        const Man* const man = seat.bot == kNobody || seat.taken ? 0 : manOf(seat.bot);
        if (!man || !man->own->isOfType(ITSoldier))
            continue;
        if (flat(man->at, seat.was) > 1.5f)
        {
            seat.was = man->at;
            seat.movedAt = time;
        }
        if (seat.walked)
            continue;
        const Vec3 from = standsAt(man->own);
        Vec3 to = ride.at;
        std::vector<Vec3> way;
        bool failed = false;
        MeshNavigator feet;
        if (!ride.boat && !feet.settle(from, to))       // a boat is afloat: the way ends in the water beside it
            failed = true;
        else if (!feet.route(kWalks + static_cast<int>(man->id), from, to, way, failed) && !failed)
            continue;
        seat.walked = true;
        // Nobody swims to the other shore for the boat that is to take him there.
        failed = failed || (ride.boat && !isDeep(from) && swimOf(way, isDeep).longest > tuning().Cross_swims);
        if (!failed)
        {
            seat.metres = routeLength(way);
            seat.due = time + 4.0 + seat.metres / kRuns;
        }
        const double start = wheel.taken ? ride.mind.since : std::max(wheel.due, time);
        if (failed || (ride.boat ? seat.metres > tuning().Cross_reach * 1.6f
                       : i ? seat.due > start + tuning().Crew_wait * (isCalled(ride, *man, time) ? 2.0 : 1.5)
                           : seat.metres > tuning().Board_furthest * 1.5f))
        {
            lefts[man->id] = Left(objectOf(ride.vehicle), time);
            if (!i)
                shun(ride.object, time);
            char text[80];
            std::snprintf(text, sizeof(text), failed ? "no way to it on foot" : "a way of %.0f m to it, too long", seat.metres);
            release(ride, seat, text, time);
        }
        else if (!i)
            ride.reach = static_cast<float>(seat.since - ride.mind.since) + 8.0f + seat.metres / 2.5f;
    }
}

Ride& begin(Information* primary, const NavmeshVehicle& vehicle, const Man& man, double time)
{
    Ride& ride = rides[primary->getObjectId()];
    ride = Ride();
    ride.number = ++lastNumber;
    ride.side = man.side;
    ride.key = man.key;
    ride.vehicle = primary->getHandle();
    ride.object = primary->getObjectId();
    ride.name = primary->getName();
    ride.at = primary->getPosition();
    ride.half = std::max(std::fabs(vehicle.low.x), std::fabs(vehicle.high.x));
    ride.body = NavmeshSystem::instance().bodyOf(vehicle);
    ride.began = ride.goalAt = time;
    ride.blocks = wayBlock(ride.object) != 0 || unwanted.count(ride.object) != 0;
    ride.aside = ride.at;
    const std::vector<unsigned int> handles = seatsOf(primary, man.side);
    std::vector<SeatOffer> offers;
    for (std::size_t i = 0; i < handles.size(); ++i)
    {
        SeatOffer offer;
        offer.wheel = i == 0;
        offer.gun = gunOf(infoOf(handles[i]));
        offer.arc = arcOf(infoOf(handles[i]));
        offers.push_back(offer);
    }
    ride.boat = ride.body == BodyBoat;
    ride.armour = !ride.boat && offers[0].gun > 0.0f;
    const std::vector<int> order = seatOrder(offers);
    for (std::size_t i = 0; i < order.size(); ++i)
    {
        Seat seat;
        seat.handle = handles[order[i]];
        seat.offer = offers[order[i]];
        ride.seats.push_back(seat);
    }
    enterPhase(ride.mind, RideGather, time, "");
    return ride;
}

void end(Ride& ride, const char* why, double time)
{
    char text[160];
    std::snprintf(text, sizeof(text), "over after %.0f s: %s", time - ride.began, why);
    tell(ride, text);
    for (std::size_t i = 0; i < ride.seats.size(); ++i)
        release(ride, ride.seats[i], 0, time);
    ride.mind.phase = RideOver;
}

// The one a seat was promised to does not sit in it.
void missing(Ride& ride, Seat& seat, bool sat, double time)
{
    const Man* const his = manOf(seat.bot);
    if (!his)
        release(ride, seat, "is dead", time);
    else if (his->vehicle != kNobody && his->vehicle != ride.vehicle)
        release(ride, seat, "sits in something else", time);
    else if (sat && his->vehicle == kNobody)
    {
        const bool told = seat.leaves;
        lefts[his->id] = Left(objectOf(ride.vehicle), time);
        if (ride.boat && told)
            landed[his->id] = Landing{time, his->at};
        say(LogBot, "bot %u: out of %s%s, back to his order: %s, %.0f m left", his->id, ride.name.c_str(),
            told ? "" : " by himself", !ride.hasGoal ? "none" : ride.owned ? "to hold" : "to take", flat(his->at, ride.goal));
        if (told && std::find(ride.off.begin(), ride.off.end(), his->id) == ride.off.end())
            ride.off.push_back(his->id);
        release(ride, seat, told ? "is out" : "got out by himself", time);
    }
    else if (seat.closed)
        release(ride, seat, "his seat is taken", time);
}

// Who sits where, who has died, and who has got in by himself.
void lookInside(Ride& ride, double time)
{
    for (std::size_t i = 0; i < ride.seats.size(); ++i)
    {
        Seat& seat = ride.seats[i];
        const Man* sits = 0;
        for (std::size_t j = 0; j < men.size() && !sits; ++j)
            if (men[j].seat == seat.handle && men[j].side == ride.side)
                sits = &men[j];
        if (!sits)
        {
            Information* const info = infoOf(seat.handle);
            const bool sat = seat.taken;
            seat.closed = !info || !info->getUnit() || info->getUnit()->isOccupied();
            seat.taken = false;
            if (seat.bot != kNobody)
                missing(ride, seat, sat, time);
            continue;
        }
        seat.closed = false;
        if (seat.bot != sits->id)
        {
            Ride* const other = rideOf(sits->id);
            Seat* const before = other ? seatOf(*other, sits->id) : 0;
            if (before && other == &ride && !before->taken && time - before->since < 3.0)
            {
                seat.taken = false;         // about to move over to that one: this one is as good as free
                continue;
            }
            release(ride, seat, "somebody else sits there", time);
            const bool leaves = before && other == &ride && before->leaves;
            if (before)
                release(*other, *before, 0, time);
            promise(ride, seat, sits->id, time);
            seat.leaves = leaves;
        }
        if (!seat.taken)
        {
            seat.taken = true;
            if (seat.offer.wheel && !comeBack(ride, time))
                ride.key = sits->key;
            say(LogBot, "bot %u: in %s, %s", sits->id, ride.name.c_str(),
                seat.offer.wheel ? "at the wheel" : seat.offer.gun > 0.0f ? "at a gun" : "as a passenger");
        }
    }
    // Somebody takes the wheel when it is free: a passenger before a gunner, who waits for one of those who come back.
    Seat& wheel = ride.seats[0];
    if (wheel.bot != kNobody || wheel.closed || ride.given || ride.mind.phase == RideUnload || ride.mind.phase == RidePost
        || (ride.mind.phase == RideGather && time - ride.calledAt < tuning().Crew_wait && comeBack(ride, time)))
        return;
    for (std::size_t i = ride.seats.size(); i-- > 1;)
        if (ride.seats[i].taken)
        {
            const unsigned int bot = ride.seats[i].bot;
            release(ride, ride.seats[i], "takes the wheel", time);
            promise(ride, wheel, bot, time);
            return;
        }
}

// ---- where it goes

void setGoal(Ride& ride, const Man& lead, double time)
{
    const float patrol = tuning().Crew_patrol;
    SquadPlan plan;
    int goal = -1;
    // While one covers the others from its gun, what they are on, whichever squad he is of; and when it takes them on.
    // Not when he who drives it has been told something himself: that is where it goes, and they stay without it.
    const Man* whose = &lead;
    const bool his = isOnHisOwn(lead.bot);
    for (std::size_t i = 0; i < ride.off.size() && whose->key != ride.key && !his; ++i)
        if (const Man* const man = manOf(ride.off[i]))
            whose = man->key == ride.key ? man : whose;
    // A mere seat does not move by itself: then what it is in, or was promised to him.
    Information* const goes = whose == &lead && lead.own->getMobile() ? lead.own : infoOf(ride.vehicle);
    const bool has = goes && goalOf(whose->bot, goes, plan, goal);
    const Told* const word = toldOf(whose->bot);
    const bool keeps = word && word->rank > RankBrain;          // a player has put it there: it makes no round
    ride.told = has && keeps ? plan.told : MissionNone;
    if (has && plan.told == MissionBoard)   // it stays where it is until his leader says where it goes
    {
        ride.hasGoal = false;
        ride.owned = true;
        ride.goal = ride.at;
        ride.goalAt = time;
        ride.postAt = 0.0;
        return;
    }
    // Nothing to take: armour makes the round of what they will come for next.
    if (ride.armour && (!has || plan.owned) && !keeps && ride.mind.phase == RidePost && time - ride.mind.since > patrol && time - ride.postAt > patrol)
    {
        const std::vector<Objective>& all = objectives();
        std::vector<int> ours;
        for (std::size_t i = 0; i < all.size(); ++i)
            if (isFor(all[i], ride.side) && isOurs(all[i], ride.side) && flat(all[i].place, ride.at) > 60.0f)
                ours.push_back(static_cast<int>(i));
        if (!ours.empty())
        {
            const Objective& next = all[ours[(ride.number + ride.round++) % ours.size()]];
            ride.post = next.place;
            ride.postAt = time;
            char text[160];
            std::snprintf(text, sizeof(text), "nothing to take: goes round to %s", next.name.c_str());
            tell(ride, text);
        }
    }
    const bool rounds = ride.postAt > 0.0 && (!has || plan.owned) && !keeps;
    if (!rounds)
        ride.postAt = 0.0;
    const Vec3 to = rounds ? ride.post : has ? plan.objective : ride.at;
    ride.hasGoal = has || rounds;
    ride.owned = rounds || plan.owned;
    ride.goal = to;
    ride.mast = has && !rounds && plan.flag ? plan.pole : to;
    ride.radius = has && !rounds ? plan.radius : 10.0f;
}

// The ground it stands on: of what is next to it the largest that hangs together, -1 for none.
int groundOf(const NavmeshStore& store, const Vec3& from)
{
    const std::vector<int> zones = store.around(from, 8.0f, 4.0f, 6.0f);
    int zone = -1;
    for (std::size_t i = 0; i < zones.size(); ++i)
        if (zone < 0 || store.areaOfZone(zones[i]) > store.areaOfZone(zone))
            zone = zones[i];
    return zone;
}

// The nearest place to its goal that it gets to from where it stands: a flag may be on a wall, or in a house.
bool nearGoal(int body, const Vec3& from, const Vec3& goal, Vec3& at)
{
    const NavmeshStore& store = NavmeshSystem::instance().store(body);
    const int zone = groundOf(store, from);
    static const float kReaches[] = {2.0f, 8.0f, 20.0f, 45.0f, 90.0f};
    NavmeshSpot spot;
    for (std::size_t i = 0; zone >= 0 && i < sizeof(kReaches) / sizeof(kReaches[0]); ++i)
        if (store.find(goal, kReaches[i], 4.0f + kReaches[i] * 0.4f, 6.0f + kReaches[i] * 0.4f, zone, spot))
        {
            at = spot.at;
            return true;
        }
    return false;
}

// Whether it may stand so far along its way, and where: beside it, with a lane left free, and not just before or after a
// narrow place either.
bool parks(const Ride& ride, float along, float room, Vec3& at)
{
    NavmeshSystem& mesh = NavmeshSystem::instance();
    const NavmeshWays& ways = mesh.ways(ride.body);
    const float keep = ride.body == BodyJeep ? 1.2f : ride.body == BodyArmour ? 1.6f : 2.0f;
    for (int i = -1; i <= 1; ++i)
    {
        const float on = std::max(0.0f, std::min(ride.length, along + 7.0f * i));
        const Vec3 here = routeAt(ride.way, on), next = routeAt(ride.way, std::min(ride.length, on + 2.0f)),
                   last = routeAt(ride.way, std::max(0.0f, on - 2.0f));
        const float metres = flat(last, next);
        NavmeshSpot spot;
        if (metres < 0.2f || !mesh.store(ride.body).find(here, 1.0f, 3.0f, 3.0f, -1, spot))
            return false;
        const float x = (next.x - last.x) / metres, z = (next.z - last.z) / metres, most = kAsideMost + 4.0f;
        float free[2];
        for (int side = 0; side < 2; ++side)
        {
            const float sign = side ? 1.0f : -1.0f;
            const Vec3 to = {here.x + z * sign * most, here.y, here.z - x * sign * most};
            NavmeshSpot stops;
            free[side] = ways.straight(spot, to, false, stops) ? most : flat(spot.at, stops.at);
        }
        float aside = 0.0f;
        if (!besideWay(free[0], free[1], ride.half, keep, kLane, room, kAsideMost, aside))
            return false;
        if (i != 0)
            continue;
        const Vec3 place = {spot.at.x + z * aside, spot.at.y, spot.at.z - x * aside};
        NavmeshSpot stands;
        if (!mesh.store(ride.body).find(place, 0.6f, 3.0f, 3.0f, -1, stands))
            return false;
        at = stands.at;
    }
    return true;
}

// How many metres of ground there are where it stands, across the way it faces: what is left of it for the others.
float widthAt(const Ride& ride, Information* primary)
{
    NavmeshSystem& mesh = NavmeshSystem::instance();
    const int body = navmeshBodyFor(BodyJeep, mesh.settings.layers);        // the narrowest the level has
    const float keep = body == BodyJeep ? 1.2f : body == BodyArmour ? 1.6f : 2.0f, most = 12.0f;
    NavmeshSpot spot;
    if (body < 0 || !mesh.store(body).find(ride.at, 6.0f, 3.0f, 4.0f, -1, spot))
        return 0.0f;
    const Mat4& points = primary->getTransformation();
    const float x = points.m[8], z = points.m[10], length = std::max(0.1f, std::sqrt(x * x + z * z));
    float width = 2.0f * keep + flat(spot.at, ride.at);
    for (int side = -1; side <= 1; side += 2)
    {
        const Vec3 to = {spot.at.x + z / length * side * most, spot.at.y, spot.at.z - x / length * side * most};
        NavmeshSpot stops;
        width += mesh.ways(body).straight(spot, to, false, stops) ? most : flat(spot.at, stops.at);
    }
    return width;
}

// The first metre of its way ahead that lies within `range` of an enemy who was seen a moment ago; < 0 without one.
float dangerAhead(const Ride& ride, const Man& driver, float range)
{
    std::vector<Contact> threats;
    contactsOf(driver.bot, ride.at, threats, 6.0, 200.0f, 6);
    const float end = std::min(ride.length, ride.along + 160.0f);
    for (float on = ride.along; !threats.empty() && on < end; on += 5.0f)
        for (std::size_t i = 0; i < threats.size(); ++i)
            if (threats[i].sure && flat(threats[i].place, routeAt(ride.way, on)) < (threats[i].armoured ? range * 1.6f : range))
                return on;
    return -1.0f;
}

// Whether the gun of a car that stands there has the goal in sight, or most of what lies round it.
bool viewsGoal(const Ride& ride, const Vec3& at)
{
    Information* const primary = infoOf(ride.vehicle);
    const Vec3 gun = above(at, kTurret);
    const float off = std::min(ride.radius * 0.6f, 8.0f);
    int seen = 0;
    for (int i = 0; i < 5; ++i)
    {
        const Vec3 aim = {ride.goal.x + (i == 1 ? off : i == 2 ? -off : 0.0f), ride.goal.y + 1.3f,
                          ride.goal.z + (i == 3 ? off : i == 4 ? -off : 0.0f)};
        seen += clearLine(gun, aim, primary ? primary->getAIObject() : 0) ? 1 : 0;
    }
    return seen >= 3;
}

// Of a car: the best gun somebody sits at, or the best that is free; -1 without.
int gunnerOf(const Ride& ride, bool free = false)
{
    for (std::size_t i = 1; i < ride.seats.size() && !ride.armour; ++i)     // the best gun comes first
        if (ride.seats[i].offer.gun > 0.0f && !ride.seats[i].closed && (ride.seats[i].bot == kNobody) == free)
            return static_cast<int>(i);
    return -1;
}

// Whether somebody else goes for the place where it stops, and is there or will be soon.
bool hasOthers(const Ride& ride, unsigned int bot)
{
    for (std::size_t i = 0; i < men.size(); ++i)
        if (men[i].side == ride.side && men[i].id != bot && men[i].vehicle == kNobody
            && flat(men[i].at, ride.goal) < (men[i].key == ride.key ? 160.0f : 80.0f))
            return true;
    return false;
}

void setStop(Ride& ride, float before, const char* why, bool letsOff, double time, bool early = false)
{
    const float from = std::min(ride.length, ride.along + 6.0f);
    Vec3 at = ride.at;
    // On open ground if there is some not far back; else wherever the others still get past.
    float found = -1.0f;
    const bool guns = letsOff && (gunnerOf(ride) >= 0 || gunnerOf(ride, true) >= 0);
    if (guns && !early)                     // where its gun covers those who get off
        found = stopAlong(ride.length, before, from, 40.0f,
                          [&](float on) { return parks(ride, on, tuning().Crew_room, at) && viewsGoal(ride, at); });
    ride.views = found >= 0.0f;
    if (found < 0.0f)
        found = stopAlong(ride.length, before, from, 40.0f, [&](float on) { return parks(ride, on, tuning().Crew_room, at); });
    if (found < 0.0f)
        found = stopAlong(ride.length, before, from, 80.0f, [&](float on) { return parks(ride, on, 0.0f, at); });
    const float along = found < 0.0f ? std::max(from, ride.length - before) : found;
    ride.hasStop = true;
    ride.letsOff = letsOff;
    ride.stop = found < 0.0f ? routeAt(ride.way, along) : at;
    ride.best = 1e9f;
    ride.bestAt = time;
    ride.early = early;
    ride.views = ride.views || (guns && (early || viewsGoal(ride, ride.stop)));
    char text[200];
    std::snprintf(text, sizeof(text), "stops at %.0f/%.0f, %.0f m before %s, %.0f m from here: %s%s%s", ride.stop.x, ride.stop.z,
                  ride.length - along, ride.owned ? "its post" : "the objective", along - ride.along, why,
                  ride.views ? ", in sight of the gun" : "", found < 0.0f ? ", no room beside the way" : "");
    tell(ride, text);
}

// What stands in a passage does not stay there because its goal is next to it: the nearest open ground, for all the others too.
bool clearOf(const Ride& ride, Vec3& at)
{
    NavmeshSystem& mesh = NavmeshSystem::instance();
    const NavmeshStore& store = mesh.store(ride.body);
    const int zone = groundOf(store, ride.at);
    const std::vector<NavmeshVehicle>& all = mesh.vehicles();
    float least = 1e9f;
    for (int i = 0; i < 80 && zone >= 0; ++i)
    {
        const float off = 14.0f + 8.0f * (i / 16), angle = 6.2831853f * (i % 16) / 16.0f;
        const Vec3 place = {ride.at.x + std::sin(angle) * off, ride.at.y, ride.at.z + std::cos(angle) * off};
        NavmeshSpot spot;
        bool free = store.find(place, 1.5f, 4.0f, 5.0f, zone, spot);
        for (std::size_t j = 0; j < all.size() && free; ++j)
            free = all[j].object == ride.object || flat(all[j].at, spot.at) > 9.0f;
        int open = 0;
        for (int j = 0; j < 8 && free; ++j)
        {
            const Vec3 to = {spot.at.x + std::sin(0.7853982f * j) * 7.0f, spot.at.y, spot.at.z + std::cos(0.7853982f * j) * 7.0f};
            NavmeshSpot stops;
            open += mesh.ways(ride.body).straight(spot, to, false, stops) ? 1 : 0;
        }
        if (!free || open < 6)
            continue;
        NavmeshSpot stops;
        const bool straight = mesh.ways(ride.body).straight(spot, ride.at, false, stops) || flat(stops.at, ride.at) < 7.0f;
        const float cost = off + (straight ? 0.0f : 30.0f) + 5.0f * (8 - open) + (ride.hasGoal ? 0.4f * flat(spot.at, ride.goal) : 0.0f);
        if (cost >= least)
            continue;
        least = cost;
        at = spot.at;
    }
    return least < 1e8f;
}

void makeWay(Ride& ride, double time)
{
    ride.blocks = false;
    if (!clearOf(ride, ride.aside))
        return;
    ride.makesWay = true;
    ride.hasStop = false;
    ride.way.clear();
    ride.noWayAt = time - 100.0;
    char text[160];
    std::snprintf(text, sizeof(text), "stops the way up there: first to %.0f/%.0f, %.0f m away", ride.aside.x, ride.aside.z, flat(ride.at, ride.aside));
    tell(ride, text);
}

// Where armour stands to cover a place, in metres before the end of its way.
float coverOf(const Ride& ride) { return ride.owned ? 8.0f : std::max(4.0f, ride.radius * 0.5f); }

// The nearest place to that on the water it lies on.
bool nearWater(const Vec3& from, const Vec3& to, float most, Vec3& at)
{
    const NavmeshStore& store = NavmeshSystem::instance().store(BodyBoat);
    const int zone = groundOf(store, from);
    static const float kReaches[] = {6.0f, 15.0f, 30.0f, 60.0f, 120.0f, 250.0f};
    NavmeshSpot spot;
    for (std::size_t i = 0; zone >= 0 && i < sizeof(kReaches) / sizeof(kReaches[0]) && kReaches[i] <= most; ++i)
        if (store.find(to, kReaches[i], 100.0f, 100.0f, zone, spot))
        {
            at = spot.at;
            return true;
        }
    return false;
}

void noWater(Ride& ride, const char* why, double time)
{
    ride.seeks = 0;
    ride.asks = false;
    ride.noWay = true;
    ride.noWayAt = time;
    ride.adrift = ride.adrift < 0.0 ? time : ride.adrift;
    tell(ride, why);
}

// Of a boat: a swimmer beside the goal comes out of the water at the foot of the ladder, or on the beach. There it puts them ashore.
void sail(Ride& ride, double time)
{
    if (flat(ride.wayTo, ride.goal) > 8.0f || (ride.way.empty() && !ride.asks && !ride.seeks && time - ride.noWayAt > 20.0))
    {
        ride.wayTo = ride.goal;
        ride.noWay = ride.asks = ride.hasStop = false;
        ride.way.clear();
        ride.seeks = nearWater(ride.at, ride.goal, 250.0f, ride.offing) ? 1 : 2;
    }
    if (ride.seeks)
    {
        Vec3 from = ride.seeks == 1 ? ride.offing : ride.at;
        from.y = static_cast<const IAITerrain*>(CommonSingletonServer::m_iaiTerrain)->getWaterLevel(from.x, from.z) - 1.0f;
        // The place of an order may be up on a roof, or in a wall: the nearest one that they get to out of the water.
        Vec3 to = ride.goal, mast = ride.mast;
        MeshNavigator feet;
        if (!feet.settle(from, to))
            to = feet.settle(from, mast) ? mast : ride.goal;
        std::vector<WayPoint> points;
        const NavmeshWays::Answer answer = NavmeshSystem::instance().ways(BodySoldier).ask(kShores + ride.number, from, to, points);
        if (answer == NavmeshWays::Searching)
            return;
        if (answer != NavmeshWays::Found)
        {
            if (ride.seeks == 2)
                return noWater(ride, "nobody gets from the water to its goal", time);
            ride.seeks = 2;
            return;
        }
        std::vector<Vec3> way(1, from);
        for (std::size_t i = 0; i < points.size(); ++i)
            if (flat(points[i].at, way.back()) > 0.3f || std::fabs(points[i].at.y - way.back().y) > 0.3f)
                way.push_back(points[i].at);
        const Swim swim = swimOf(way, isDeep);
        ride.shore = swim.last < 0.0f ? way.front() : routeAt(way, swim.last);
        ride.ashore = routeLength(way) - std::max(0.0f, swim.last);
        if (!nearWater(ride.at, ride.shore, 120.0f, ride.wayEnd))
        {
            // The water ends before it: from the last place that it gets to, then from where it is.
            if (ride.seeks++ == 1)
                return;
            return noWater(ride, "it does not get near the shore there", time);
        }
        ride.seeks = 0;
        ride.asks = true;
    }
    if (ride.asks)
    {
        std::vector<WayPoint> points;
        const NavmeshWays::Answer answer = NavmeshSystem::instance().ways(BodyBoat).ask(kAsks + ride.number, ride.at, ride.wayEnd, points);
        if (answer == NavmeshWays::Searching)
            return;
        if (answer != NavmeshWays::Found)
            return noWater(ride, "no way over the water to its goal", time);
        ride.asks = false;
        ride.adrift = -1.0;
        ride.way.assign(1, ride.at);
        for (std::size_t i = 0; i < points.size(); ++i)
            if (flat(points[i].at, ride.way.back()) > 0.5f)
                ride.way.push_back(points[i].at);
        if (ride.way.size() < 2)
            ride.way.push_back(ride.wayEnd);
        ride.length = routeLength(ride.way);
        ride.along = 0.0f;
        ride.hasStop = ride.letsOff = true;
        ride.early = ride.views = false;
        ride.stop = ride.way.back();
        ride.best = 1e9f;
        ride.bestAt = time;
        char text[200];
        std::snprintf(text, sizeof(text), "puts them ashore at %.0f/%.0f, %.0f m over the water, %.0f m from the goal on foot, %.0f m to swim", ride.shore.x, ride.shore.z,
                      ride.length, ride.ashore, flat(ride.stop, ride.shore));
        tell(ride, text);
    }
    if (!ride.way.empty())
        ride.along = std::max(ride.along, routeProgress(ride.way, ride.at));
}

// Its way to the goal, and where on it it stops.
void lookAhead(Ride& ride, const Man& driver, double time)
{
    const Tuning& t = tuning();
    if (!ride.hasGoal)
        return;
    if (ride.boat)
        return sail(ride, time);
    ride.blocks = ride.blocks && flat(ride.at, ride.aside) < 12.0f;
    const Vec3& goal = ride.makesWay ? ride.aside : ride.goal;
    const bool elsewhere = !ride.clears && flat(ride.wayTo, goal) > 1.0f;
    if (elsewhere || (ride.way.empty() && !ride.asks && time - ride.noWayAt > 20.0))
    {
        ride.wayTo = goal;
        ride.noWay = !nearGoal(ride.body, ride.at, goal, ride.wayEnd);
        ride.asks = !ride.noWay;
        ride.hasStop = ride.hasStop && ride.lifts >= 0;     // not the one by a human who wants a lift
        ride.early = false;
        ride.way.clear();
        if (ride.noWay)
        {
            ride.noWayAt = time;
            tell(ride, "nothing it gets to near its goal");
        }
    }
    if (ride.asks)
    {
        ride.wayAt = time;
        std::vector<WayPoint> points;
        const NavmeshWays::Answer answer = NavmeshSystem::instance().ways(ride.body).ask(kAsks + ride.number, ride.at, ride.wayEnd, points);
        if (answer == NavmeshWays::Found)
        {
            ride.asks = false;
            ride.way.assign(1, ride.at);
            for (std::size_t i = 0; i < points.size(); ++i)
                if (flat(points[i].at, ride.way.back()) > 0.5f)
                    ride.way.push_back(points[i].at);
            if (ride.way.size() < 2)
                ride.way.push_back(ride.wayEnd);
            ride.length = routeLength(ride.way);
            ride.along = 0.0f;
            ride.hasStop = ride.hasStop && ride.lifts >= 0;
            ride.early = false;
            if (ride.before >= 0.0f)
            {
                char text[160];
                std::snprintf(text, sizeof(text), "goes round by another way, %.0f m instead of %.0f m", ride.length, ride.before);
                tell(ride, text);
                ride.before = -1.0f;
            }
        }
        else if (answer == NavmeshWays::None)
        {
            ride.asks = false;
            ride.noWay = true;
            ride.noWayAt = time;
            tell(ride, "no way to its goal");
        }
    }
    if (ride.way.empty())
        return;
    ride.along = std::max(ride.along, routeProgress(ride.way, ride.at));
    if (ride.clears || ride.lifts >= 0)
        return;
    // Something has come to stop its way up since it was looked for.
    for (std::size_t i = 0; i < wayBlocks().size() && ride.mind.phase == RideRoll && !ride.makesWay; ++i)
    {
        const WayBlock& block = wayBlocks()[i];
        const float on = routeProgress(ride.way, block.at);
        if (block.since <= ride.wayAt || !(block.bodies >> ride.body & 1) || on <= ride.along || flat(routeAt(ride.way, on), block.at) > block.half + 2.0f)
            continue;
        ride.before = ride.length - ride.along;
        ride.wayTo.x += 50.0f;              // its goal again, by another way
        char text[160];
        std::snprintf(text, sizeof(text), "%s stops its way up, %.0f m ahead", block.name.c_str(), on - ride.along);
        tell(ride, text);
        return;
    }
    bool passengers = false;
    for (std::size_t i = 1; i < ride.seats.size(); ++i)
        passengers = passengers || (ride.seats[i].bot != kNobody && !keepsSeat(ride.seats[i].offer));
    if (!ride.hasStop && ride.mind.phase != RideUnload && ride.mind.phase != RidePost)
    {
        const float off = std::max(t.Crew_dismount, ride.radius + 20.0f);
        if (ride.makesWay)
            setStop(ride, 0.0f, "out of the way there", true, time);
        else if (ride.armour && (ride.owned || !passengers || ride.length < off + 15.0f))       // their leader wants men there, and not a full carrier
            setStop(ride, coverOf(ride), "covers the place", passengers && (ride.told == MissionWatch || ride.told == MissionRush), time);
        else
            setStop(ride, ride.owned ? 14.0f : off, ride.owned ? "they hold it on foot" : "on foot from there", true, time);
        if (ride.blocks && flat(ride.stop, ride.at) < 12.0f)
            return makeWay(ride, time);
    }
    // An enemy on the way: what has no armour does not drive into his fire, unless there is a long way to go still.
    if (ride.hasStop && ride.mind.phase == RideRoll && !ride.armour && !ride.early && ride.length - ride.along < t.Crew_daring)
    {
        const float danger = dangerAhead(ride, driver, t.Crew_danger);
        if (danger >= 0.0f && danger < routeProgress(ride.way, ride.stop) - 10.0f)
        {
            setStop(ride, ride.length - std::max(danger, ride.along), "an enemy on the way", true, time, true);
        }
    }
}

// ---- what a human says

// Of AIRadioMessages.ai: "req_pickup", "roger", "negative", "PLAYER_TACTICS_gogogo".
enum { kSaysPickUp = 2, kSaysRoger = 6, kSaysNegative = 7, kSaysGo = 11 };
const float kLifts = 70.0f;                 // metres to who asks for a lift

// The human of its side on foot whose message its driver has just heard, 0 without one; and when he said it.
IAIPlayer* callerOf(const Man& driver, int message, float within, Vec3& at, double& said)
{
    const std::list<AIRadioMessageInfo>& heard = driver.bot->getCommunicationAgent()->getReceivedMessages(static_cast<AIRadioMessageType>(message));
    for (std::list<AIRadioMessageInfo>::const_iterator it = heard.begin(); it != heard.end(); ++it)
    {
        IAIPlayer* const who = players()->getPlayerFromId(it->m_senderPlayerId);
        IAIObject* const object = who && !who->getIsAIPlayer() && who->getIsAlive() && !who->isManDown() && who->getSide() == driver.side
                                      ? who->getCurrentVehicle() : 0;
        Information* const info = object ? infoOf(object->getInformation(driver.side)) : 0;
        if (!info || !info->isOfType(ITSoldier) || flat(info->getPosition(), driver.at) > within)
            continue;
        at = info->getPosition();
        said = it->m_time;
        return who;
    }
    return 0;
}

// He has got in, or is gone, or it takes too long: fifty metres off can be three hundred by the road.
void dropsLift(Ride& ride, double time)
{
    IAIPlayer* const who = ride.lifts < 0 ? 0 : players()->getPlayerFromId(ride.lifts);
    if (ride.lifts < 0 || (who && who->getIsAlive() && time - ride.liftAt < 75.0))
        return;
    ride.lifts = -1;
    ride.liftThere = false;
    ride.hasStop = false;
}

// Whether it can go there and has a seat for him.
bool canLift(const Ride& ride, const Vec3& his, Vec3& at)
{
    return ride.lifts < 0 && !ride.given && !ride.clears && !ride.makesWay && (ride.mind.phase == RideRoll || ride.mind.phase == RideLoad)
           && crewOf(ride, false) < static_cast<int>(ride.seats.size()) && nearGoal(ride.body, ride.at, his, at) && flat(at, his) < 15.0f;
}

void answers(const Man& driver, int message)
{
    driver.bot->getCommunicationAgent()->enqueueRadioMessage(static_cast<AIRadioMessageType>(message), static_cast<AIRadioChannelType>(6), 3, 1.0f, -1);
}

// Humans who want a lift: the nearest of those who hear him and have a seat goes to him and waits there for a moment. One of
// them answers, once.
void answerCalls(double time)
{
    std::map<int, Ride*> takes, nearest;
    std::map<int, Vec3> places, stops;
    std::map<int, bool> fetched;            // somebody is on his way to him
    for (std::map<unsigned int, Ride>::const_iterator it = rides.begin(); it != rides.end(); ++it)
        if (it->second.lifts >= 0)
            fetched[it->second.lifts] = true;
    for (std::map<unsigned int, Ride>::iterator it = rides.begin(); it != rides.end(); ++it)
    {
        Ride& ride = it->second;
        const Man* const driver = ride.seats[0].taken && !ride.given ? manOf(ride.seats[0].bot) : 0;
        Vec3 his = {0.0f, 0.0f, 0.0f}, at = {0.0f, 0.0f, 0.0f};
        double said = 0.0;
        IAIPlayer* const who = driver ? callerOf(*driver, kSaysPickUp, kLifts, his, said) : 0;
        const std::map<int, double>::const_iterator last = who ? answered.find(who->getId()) : answered.end();
        if (!who || fetched.count(who->getId()) || (last != answered.end() && said <= last->second && time >= last->second))
            continue;                       // one answer to each call
        const int id = who->getId();
        places[id] = his;
        Ride*& near = nearest[id];
        near = !near || flat(ride.at, his) < flat(near->at, his) ? &ride : near;
        Ride*& best = takes[id];
        if ((!best || flat(ride.at, his) < flat(best->at, his)) && canLift(ride, his, at))
        {
            best = &ride;
            stops[id] = at;
        }
    }
    for (std::map<int, Ride*>::const_iterator it = nearest.begin(); it != nearest.end(); ++it)
    {
        Ride* const ride = takes[it->first];
        const Vec3 his = places[it->first];
        answered[it->first] = time;
        answers(*manOf((ride ? ride : it->second)->seats[0].bot), ride ? kSaysRoger : kSaysNegative);
        IAIPlayer* const who = players()->getPlayerFromId(it->first);
        char text[160];
        std::snprintf(text, sizeof(text), ride ? "%s asks for a lift, %.0f m away: goes there" : "%s asks for a lift, %.0f m away: no seat, or no way there",
                      who ? who->getName().c_str() : "somebody", flat(his, (ride ? ride : it->second)->at));
        tell(ride ? *ride : *it->second, text);
        if (!ride)
            continue;
        ride->lifts = it->first;
        ride->liftAt = time;
        ride->liftThere = false;
        ride->hasStop = true;
        ride->letsOff = ride->early = ride->views = false;
        ride->stop = stops[it->first];
        ride->best = 1e9f;
        ride->bestAt = time;
    }
}

// ---- what stops a passage up

// The gun of the one at the wheel that breaks a wreck, -1 without one: made against armour, by its strength in the mod's files, or
// with a blast.
int cannonOf(Information* seat)
{
    IPIArmament* const arms = seat && seat->hasArmament() ? seat->getArmament() : 0;
    int best = -1;
    float most = 2.5f;
    for (int i = 0; arms && i < static_cast<int>(arms->getWeapons().size()); ++i)
    {
        WeaponInfo* const one = WeaponInfoManager::m_instance->getInformation(arms->getWeapon(i));
        if (!one || one->getIsThrown() || one->getIndirect() || one->getWeaponGuidanceType() > 0 || one->getAmmo() + one->getCurrentAmmo() <= 0)
            continue;
        const float breaks = std::max(static_cast<float>(std::max(one->getStrength(1), one->getStrength(2))),      // light and heavy armour
                                      one->getExplosionRadius() > 0.5f ? 3.0f : 0.0f);
        if (breaks <= most)
            continue;
        most = breaks;
        best = i;
    }
    return best;
}

// Somebody of its side near what it would shoot at, on foot or in something else.
bool isFriendNear(const Ride& ride, const Vec3& at)
{
    const std::vector<IAIPlayer*>& all = players()->getAllPlayers();
    for (std::size_t i = 0; i < all.size(); ++i)
    {
        IAIObject* const object = all[i] && all[i]->getSide() == ride.side && all[i]->getIsAlive() ? all[i]->getCurrentVehicle() : 0;
        Information* const info = object ? infoOf(object->getInformation(ride.side)) : 0;
        Information* const in = !info || info->isOfType(ITSoldier) || info->isPrimary() ? info : infoOf(info->getPrimaryObject(ride.side));
        if (in && in->getHandle() != ride.vehicle && flat(in->getPosition(), at) < kBlast)
            return true;
    }
    return false;
}

// Whether one of that side may get in and drive it off.
bool mayMove(unsigned int object, int side)
{
    std::vector<unsigned int> handles;
    static_cast<IAIInformationEnvironment*>(AISingletonServer::m_iaiInformationEnvironment)->getAllInformation(handles, side, true, 0, 0);
    for (std::size_t i = 0; i < handles.size(); ++i)
    {
        Information* const primary = infoOf(handles[i]);
        if (primary && primary->getObjectId() == object && wheelsOf(primary))
            return primary->getAIObject()->getIsAllowedByBots() && primary->getUnit()->isTeamLocked(side) && !isUpset(primary)
                   && healthOf(primary) > boardsAbove(primary, side);
    }
    return false;
}

ClearFacts clearFactsOf(const Ride& ride, const WayBlock& block, double time)
{
    ClearFacts facts;
    facts.wreck = block.wreck;
    Information* const own = infoOf(ride.vehicle);
    const NavmeshVehicle* const vehicle = NavmeshSystem::instance().vehicle(ride.object);
    facts.mass = block.mass;
    facts.own = vehicle ? vehicle->mass : 0.0f;
    facts.cannon = cannonOf(own) >= 0;
    facts.friends = isFriendNear(ride, block.at);
    facts.vain = ride.vain ? 1000.0f : ride.how == ClearPushes && ride.workAt > 0.0 ? static_cast<float>(time - std::max(ride.workAt, ride.movedAt)) : 0.0f;
    facts.ours = !block.wreck && mayMove(block.object, ride.side);
    return facts;
}

void giveUp(Ride& ride, unsigned int object, const char* why, double time)
{
    gaveUp[std::make_pair(ride.object, object)] = time + 120.0;
    char text[160];
    std::snprintf(text, sizeof(text), "does not get through there: %s", why);
    tell(ride, text);
    ride.clears = ride.tries = 0;
    ride.how = ClearNone;
}

bool isClaimed(unsigned int object)
{
    for (std::map<unsigned int, Ride>::const_iterator it = rides.begin(); it != rides.end(); ++it)
        if (it->second.clears == object)
            return true;
    return false;
}

// One of those who wait before it gets out to move it: a passenger before a gunner before the driver.
void sendsOne(Ride& ride, double time)
{
    if (rides.count(ride.clears))
        return;                             // somebody is on his way to it
    unwanted[ride.clears] = std::max(unwanted[ride.clears], time + 10.0);
    for (std::size_t i = 0; i < men.size(); ++i)
        if (men[i].side == ride.side && men[i].foot && !riders.count(men[i].id) && flat(men[i].at, ride.last) < kMoves && !busyFor(men[i].bot, 10.0f, true))
            return;                         // somebody on foot is as near
    for (std::size_t i = 0; i < ride.seats.size(); ++i)
        if (ride.seats[i].leaves)
            return;
    int which = -1;
    for (std::size_t i = 0; i < ride.seats.size(); ++i)
        if (ride.seats[i].taken && (which < 1 || !(ride.armour ? keepsSeat(ride.seats[i].offer) : ride.seats[i].offer.gun > 0.0f)))
            which = static_cast<int>(i);
    if (which < 0)
        return;
    ride.seats[which].leaves = true;
    char text[96];
    std::snprintf(text, sizeof(text), "bot %u gets out to move what stops the way up", ride.seats[which].bot);
    tell(ride, text);
}

// Whether the way through a passage that something stops up is so much shorter that it is worth clearing; and how.
void seekThrough(Ride& ride, double time)
{
    if (ride.clears || !ride.hasGoal || ride.owned || ride.asks || (ride.way.empty() && !ride.noWay) || ride.mind.phase != RideRoll)
        return;
    const float rest = ride.noWay ? -1.0f : ride.length - ride.along, foot = ride.noWay ? flat(ride.at, ride.goal) : flat(ride.wayEnd, ride.goal);
    if (!ride.tries)
    {
        if (time < ride.nextTry)
            return;
        ride.nextTry = time + 3.0;
        float most = tuning().Crew_detour;  // another way first, as long as that is not much longer
        const std::vector<WayBlock>& all = wayBlocks();
        for (std::size_t i = 0; i < all.size(); ++i)
        {
            const std::map<std::pair<unsigned int, unsigned int>, double>::const_iterator refused = gaveUp.find(std::make_pair(ride.object, all[i].object));
            if (!(all[i].bodies >> ride.body & 1) || isClaimed(all[i].object) || (refused != gaveUp.end() && time < refused->second))
                continue;
            const float saves = savesBy(rest, foot, (flat(ride.at, all[i].at) + flat(all[i].at, ride.goal)) * 1.1f, 0.0f);
            if (saves <= most)
                continue;
            most = saves;
            ride.tries = all[i].object;
            ride.step = 0;
        }
        if (!ride.tries)
            return;
    }
    const WayBlock* const block = wayBlock(ride.tries);
    if (!block)
    {
        ride.tries = 0;
        return;
    }
    // To either side of it, then on from the other one.
    NavmeshWays& ways = NavmeshSystem::instance().ways(ride.body);
    Vec3 from = ride.at, to = block->sides[ride.step & 1];
    if (ride.step == 2)
    {
        from = block->sides[1 - ride.from];
        if (!nearGoal(ride.body, from, ride.goal, to))
            return giveUp(ride, ride.tries, "it leads nowhere", time);
    }
    std::vector<WayPoint> points;
    const NavmeshWays::Answer answer = ways.ask(kThrough + ride.number * 4 + ride.step, from, to, points);
    if (answer == NavmeshWays::Searching)
        return;
    std::vector<Vec3> way(1, from);
    for (std::size_t i = 0; i < points.size(); ++i)
        if (flat(points[i].at, way.back()) > 0.5f)
            way.push_back(points[i].at);
    if (way.size() < 2)
        way.push_back(to);
    // What does not get there ends at the nearest place to it.
    const float length = answer == NavmeshWays::Found && flat(way.back(), to) < 2.5f ? routeLength(way) : -1.0f;
    if (ride.step < 2)
    {
        ride.sides[ride.step] = length;
        ride.toSides[ride.step].swap(way);
        if (++ride.step < 2)
            return;
        if (ride.sides[0] < 0.0f && ride.sides[1] < 0.0f)
            return giveUp(ride, ride.tries, "it does not even get there", time);
        ride.from = ride.sides[1] < 0.0f || (ride.sides[0] >= 0.0f && ride.sides[0] <= ride.sides[1]) ? 0 : 1;
        return;
    }
    const float gap = flat(block->sides[0], block->sides[1]);
    if (length < 0.0f || savesBy(rest, foot, ride.sides[ride.from] + gap + length, flat(to, ride.goal)) < tuning().Crew_detour)
        return giveUp(ride, ride.tries, "the way round is not much longer", time);
    ClearFacts facts = clearFactsOf(ride, *block, time);
    facts.friends = false;
    const ClearWay how = clearsBy(facts);
    if (how == ClearYields)
        return giveUp(ride, ride.tries, "too heavy, and no cannon", time);
    if (isClaimed(ride.tries))
    {
        ride.tries = 0;                     // another one does it, or is on its way to
        return;
    }
    ride.clears = ride.tries;
    ride.tries = 0;
    ride.how = how;
    ride.workAt = ride.movedAt = 0.0;
    ride.doneAt = -1.0;
    ride.shots = 0;
    ride.vain = false;
    ride.was = ride.last = block->at;
    ride.way = ride.toSides[ride.from];
    ride.length = routeLength(ride.way);
    ride.along = 0.0f;
    ride.noWay = false;
    // Right up to it to push it; to shoot it, or to wait, from some way off with it in sight.
    float on = ride.length;
    const Vec3 middle = above(block->at, 1.0f);
    for (float off = how == ClearPushes ? 0.0f : 26.0f; off >= 0.0f && how != ClearPushes; off -= 4.0f)
    {
        on = std::max(0.0f, ride.length - off);
        const Vec3 gun = above(routeAt(ride.way, on), kTurret);
        const float away = std::max(0.1f, flat(gun, middle)), share = std::max(0.0f, away - block->reach - 1.5f) / away;
        const Vec3 near = {gun.x + (middle.x - gun.x) * share, gun.y + (middle.y - gun.y) * share, gun.z + (middle.z - gun.z) * share};
        Information* const own = infoOf(ride.vehicle);
        if (clearLine(gun, near, own ? own->getAIObject() : 0))
            break;
    }
    ride.hasStop = true;
    ride.letsOff = ride.early = ride.views = false;
    ride.stop = routeAt(ride.way, on);
    if (how == ClearMoves)                  // where it stops nothing up itself, if there is such a place
    {
        Vec3 beside = ride.stop;
        const float back = stopAlong(ride.length, 9.0f, 0.0f, 40.0f, [&](float along) { return parks(ride, along, 0.0f, beside); });
        ride.stop = back < 0.0f ? ride.stop : beside;
        on = back < 0.0f ? on : back;
        unwanted[block->object] = time + 60.0;
    }
    ride.best = 1e9f;
    ride.bestAt = time;
    char text[240];
    std::snprintf(text, sizeof(text), "%s %s (%.0f kg) at %.0f/%.0f stops the way up: %s, from %.0f/%.0f, %.0f m from here; saves %.0f m",
                  block->wreck ? "wreck of" : "empty", block->name.c_str(), block->mass, block->at.x, block->at.z, clearWayName(how), ride.stop.x,
                  ride.stop.z, on, savesBy(rest, foot, ride.sides[ride.from] + gap + length, flat(to, ride.goal)));
    tell(ride, text);
}

// It is at it. The way is asked for again a moment after that is gone: the mesh has to close the hole first.
void clear(Ride& ride, double time)
{
    Vec3 at = ride.last;
    const bool stands = standsNow(ride.clears, at);
    const WayBlock* const block = wayBlock(ride.clears);
    if (ride.workAt <= 0.0)
        ride.workAt = ride.movedAt = time;
    if (stands && flat(at, ride.last) > 0.4f)
    {
        ride.last = at;
        ride.movedAt = time;
    }
    const float moved = flat(at, ride.was);
    if (ride.doneAt < 0.0 && (!stands || (ride.how != ClearPushes && !block && moved > 1.0f) || moved > 14.0f
                              || (ride.how == ClearPushes && !block && time - ride.movedAt > 3.0 && moved > 1.0f)))
    {
        ride.doneAt = time;
        char text[200];
        std::snprintf(text, sizeof(text), "the way is free after %.0f s: %s, %.1f m from where it stood, %d shots", time - ride.workAt,
                      stands ? "it lies elsewhere" : "it is gone", moved, ride.shots);
        tell(ride, text);
    }
    if (ride.doneAt >= 0.0)
    {
        if (time - ride.doneAt < 3.0)
            return;
        unwanted.erase(ride.clears);
        ride.clears = 0;
        ride.how = ClearNone;
        ride.way.clear();
        ride.hasStop = false;
        ride.noWay = false;
        ride.wayTo = above(ride.goal, 100.0f);
        ride.wayTo.x += 50.0f;              // another goal, as far as it is concerned: it looks for its way anew
        return;
    }
    const char* fails = time - ride.workAt > kClears ? "it takes too long" : 0;
    if (block)
    {
        const ClearFacts facts = clearFactsOf(ride, *block, time);
        const ClearWay how = clearsBy(facts);
        if (how != ride.how)
        {
            char text[160];
            std::snprintf(text, sizeof(text), "%s: %s now, it has moved %.1f m", clearWayName(ride.how), clearWayName(how), moved);
            tell(ride, text);
            ride.vain = ride.vain || (ride.how == ClearPushes && how != ClearMoves);
            ride.how = how;
            ride.movedAt = time;
        }
        if (how == ClearYields)
            fails = "too heavy, and no cannon";
        else if (how == ClearMoves && time - ride.workAt > 45.0)
            fails = "nobody drives it off";
        else if (how == ClearMoves)
            sendsOne(ride, time);
    }
    if (fails)
    {
        giveUp(ride, ride.clears, fails, time);
        ride.way.clear();
        ride.hasStop = false;
        ride.wayTo.x += 50.0f;
    }
}

// ---- who gets a seat

// Metres he has to go on foot, and where to; false without anything to do.
bool goesTo(const Man& man, float& left, Vec3& goal)
{
    const SquadPlan* const plan = knownPlan(man.bot);
    if (!plan || !plan->hasObjective)
        return false;
    left = std::max(plan->length - routeProgress(plan->route, man.at), flat(man.at, plan->objective));
    goal = plan->objective;
    if (plan->told != MissionWatch)
        return true;
    left -= tuning().Orders_coverFar;       // from there he has it in sight: nobody drives up to it
    return left > 25.0f;
}

// Nobody drives off in a car while the others of his squad fight, or are about to.
bool isInFight(const Man& man)
{
    const SquadPlan* const plan = knownPlan(man.bot);
    return plan && plan->members > 1 && (plan->mode == SquadBounds || plan->mode == SquadCapture);
}

const float kRushWaits = 6.0f;              // seconds, on an order to be there at once

// How far off somebody still gets a seat in it.
float reachOf(const Man& man, int key) { return tuning().Crew_reach * (man.key == key ? 1.0f : 0.7f); }

// What a seat is looked for in.
struct Trip
{
    int key;                                // the squad whose mission it is on
    unsigned int vehicle;
    Vec3 at, to;
    bool holds;                             // what is ours already
    bool rounds;                            // it has no mission: from one flag of ours to the next
    bool boat;
};

Trip tripOf(const Ride& ride)
{
    const Trip trip = {ride.key, ride.vehicle, ride.at, ride.goal, ride.owned, ride.postAt > 0.0, ride.boat};
    return trip;
}

// Why he gets no seat in it; 0 = he may have one. `called`: it has brought him, and is about to go on.
const char* refusal(const Trip& trip, const Man& man, bool gun, double time, bool called = false, float reach = 0.0f)
{
    const float away = flat(man.at, trip.at);
    float left = 0.0f;
    Vec3 goal = {0.0f, 0.0f, 0.0f};
    if (!man.foot)
        return "not on his feet";
    if (riders.count(man.id))
        return "has a seat already";
    const bool crosses = trip.boat && man.key == trip.key;                  // over the water nobody comes after them on foot
    if (away > (crosses ? tuning().Cross_reach : called ? kCalled : reach > 0.0f ? reach : reachOf(man, trip.key)))
        return "too far off";
    if (hasJustLeft(man.id, trip.vehicle, time))
        return "has just got out of it";
    const bool knows = goesTo(man, left, goal);
    if (man.key == trip.key && !trip.rounds && (!knows || flat(goal, trip.to) > 30.0f))
    {
        goal = trip.to;                     // his squad's mission is that of the ride, whatever he is still at
        left = flat(man.at, trip.to) * 1.2f;
    }
    else if (!knows)
        return "has nowhere to go";
    if (const char* const busy = busyFor(man.bot, away, called))
        return busy;
    if (trip.boat)
    {
        const SquadPlan* const plan = knownPlan(man.bot);
        const bool wide = plan && plan->swim.longest > tuning().Cross_swims, near = away < reachOf(man, trip.key);
        if (!crosses && flat(goal, trip.to) > 60.0f)
            return "goes elsewhere";
        return wide || (crosses && (near || !plan || !plan->hasObjective)) ? 0 : "has no water to cross";
    }
    if (!gun && !called && isInFight(man))
        return "his squad fights";
    const float after = flat(trip.to, goal), off = trip.holds ? 14.0f : tuning().Crew_dismount;
    const float gain = rideGain(left, away, flat(trip.at, trip.to) * 1.2f, after + off);
    if (after > 80.0f && gain < tuning().Crew_gain)
        return "goes elsewhere";
    return !gun && gain < 0.0f ? "is as fast on foot" : 0;
}

// Whether somebody may still come along for one who sits in it alone: somebody a little further off who goes the same way, or
// whoever comes to life here.
bool hasHopes(const Ride& ride, double time)
{
    if (crewOf(ride, false) < static_cast<int>(ride.seats.size()) && comeBack(ride, time))
        return true;
    if (crewOf(ride, false) != 1 || ride.seats.size() < 2 || ride.seats[1].closed)
        return false;
    int alive = 0;
    for (std::size_t j = 0; j < men.size(); ++j)
    {
        alive += men[j].side == ride.side ? 1 : 0;
        if (men[j].side == ride.side && !refusal(tripOf(ride), men[j], true, time, false, 130.0f))
            return true;
    }
    int all = 0;
    for (int i = 0; i < IBotManager::instance->getBotCount(); ++i)
    {
        Bot* const bot = IBotManager::instance->getBotFromId(i);
        all += bot && !bot->isDeactivated() && bot->getSide() == ride.side ? 1 : 0;
    }
    for (std::size_t i = 0; i < births.size() && alive < all; ++i)
        if (births[i].side == ride.side && flat(births[i].at, ride.at) < 60.0f)
            return true;
    return false;
}

// The free seats go to whoever is close by and goes the same way; the wheel only to one of those who come back to it.
void offer(Ride& ride, double time)
{
    Information* const primary = infoOf(ride.vehicle);
    if (ride.given || !ride.hasGoal || (ride.mind.phase != RideGather && ride.mind.phase != RideLoad) || !primary)
        return;
    for (std::size_t i = ride.mind.phase == RideGather && time - ride.calledAt < tuning().Crew_wait ? 0 : 1; i < ride.seats.size(); ++i)
    {
        Seat& seat = ride.seats[i];
        Information* const place = infoOf(seat.handle);
        if (seat.bot != kNobody || seat.closed || !place || !(healthOf(primary) > boardsAbove(place, ride.side)))
            continue;
        const bool gun = seat.offer.gun > 0.0f;
        const Man* best = 0;
        float least = 1e9f;
        for (std::size_t j = 0; j < men.size(); ++j)
        {
            const float away = flat(men[j].at, ride.at);
            const bool called = isCalled(ride, men[j], time);
            if (men[j].side != ride.side || away >= least || (!i && !called)
                || refusal(tripOf(ride), men[j], gun, time, called))
                continue;
            least = away;
            best = &men[j];
        }
        if (!best)
            continue;
        promise(ride, seat, best->id, time);
        say(LogSquad, "ride %d: bot %u of squad %d gets a seat%s in %s, %.0f m away%s", ride.number, best->id, best->key,
            !i ? " at the wheel" : gun ? " at a gun" : "", ride.name.c_str(), least, isCalled(ride, *best, time) ? ", called back" : "");
    }
}

// Whoever stays behind, and why.
void leftBehind(const Ride& ride, double time)
{
    int free = 0;
    bool guns = true;
    for (std::size_t i = 1; i < ride.seats.size(); ++i)
        if (!ride.seats[i].taken && !ride.seats[i].closed)
        {
            ++free;
            guns = guns && ride.seats[i].offer.gun > 0.0f;
        }
    for (std::size_t j = 0; j < men.size() && free; ++j)
    {
        const Man& man = men[j];
        const float away = flat(man.at, ride.at);
        if (man.side != ride.side || !man.own->isOfType(ITSoldier) || away > 40.0f)
            continue;
        const char* const why = refusal(tripOf(ride), man, guns, time, isCalled(ride, man, time));
        say(LogSquad, "ride %d: %d free, bot %u of squad %d stays behind, %.0f m away: %s", ride.number, free, man.id, man.key, away,
            why ? why : "did not come in time");
    }
}

// ---- a look at one ride

// Nothing more to be done with it here: the original has whoever sits in it, for a while.
void letGo(Ride& ride, const char* why, double time)
{
    unled[ride.object] = time + kUnled;
    end(ride, why, time);
}

const char* ruin(Information* primary, const Man* driver)
{
    return isUpset(primary) ? "it lies on its side" : driver && driver->bot->isBotStuck() ? "it is stuck" : 0;
}

// Not a tank that is left at the first shots, nor one that fights on until it burns: it goes back out of their sight, stands there until it is whole enough, by itself or by
// the wrench of somebody beside it, and comes again. Who sits in it with a wrench and does not drive gets off for that.
void fallsBack(Ride& ride, Information* primary, const Man* driver, double time)
{
    const float line = tuning().Crew_mends, health = healthOf(primary);
    if (ride.mends)
    {
        const bool whole = health >= std::min(0.95f, line + 0.35f), stands = flat(ride.at, ride.refuge) < 25.0f;
        if (stands && driver)
            for (std::size_t i = 1; i < ride.seats.size(); ++i)
                if (const Man* const man = ride.seats[i].taken && !ride.seats[i].leaves ? manOf(ride.seats[i].bot) : 0)
                    ride.seats[i].leaves = hasTool(man->bot, MissionRepair);
        if (!whole && driver && line > 0.0f && time - ride.mendsAt < (stands ? 60.0 : 40.0))
            return;
        ride.mends = false;
        ride.mendedAt = ride.calledAt = time;
        char text[120];
        std::snprintf(text, sizeof(text), "%s, %.0f %% of its health: goes on", whole ? "mended" : "has waited long enough", health * 100.0f);
        tell(ride, text);
        return;
    }
    if (!driver || !ride.armour || !(line > 0.0f) || !(health < line) || ride.noWay || ride.clears || ride.makesWay || ride.lifts >= 0 || time - ride.mendedAt < 45.0)
        return;
    std::vector<Contact> threats;
    contactsOf(driver->bot, ride.at, threats, 15.0, 250.0f, 8);
    const auto seen = [&](const Vec3& at) {
        int count = 0;
        for (std::size_t i = 0; i < threats.size(); ++i)
            count += clearLine(above(threats[i].place, 1.5f), above(at, kTurret), primary->getAIObject()) ? 1 : 0;
        return count;
    };
    const auto nearest = [&](const Vec3& at) {
        float least = 300.0f;
        for (std::size_t i = 0; i < threats.size(); ++i)
            least = std::min(least, flat(threats[i].place, at));
        return least;
    };
    Vec3 best = ride.at;
    const int now_ = seen(ride.at);
    float least = 7.0f * now_ - 0.05f * nearest(ride.at) + 6.0f;       // to stay where it is
    for (float away = 35.0f; away < 140.0f; away += 30.0f)
        for (int i = 0; i < 12; ++i)
        {
            const float angle = 0.52359878f * i;
            const Vec3 there = {ride.at.x + std::cos(angle) * away, ride.at.y, ride.at.z + std::sin(angle) * away};
            Vec3 at = there;
            if (!nearGoal(ride.body, ride.at, there, at) || flat(at, there) > 20.0f)
                continue;
            const float cost = 7.0f * seen(at) - 0.05f * nearest(at) + 0.08f * away;
            if (cost < least)
            {
                least = cost;
                best = at;
            }
        }
    ride.mends = true;
    ride.mendsAt = time;
    ride.refuge = best;
    ride.hasStop = false;
    char text[200];
    std::snprintf(text, sizeof(text), "%.0f %% of its health left: falls back to %.0f/%.0f, %.0f m away, to be mended; %d of %d saw it", health * 100.0f, best.x, best.z,
                  flat(ride.at, best), now_, static_cast<int>(threats.size()));
    tell(ride, text);
}

// What is whole is not left where it is caught: it works itself free, each time in another way (`freeKeys`), goes back along its trail and looks for its way
// from there. False when that has been in vain, or there is nobody to do it.
bool worksFree(Ride& ride, Information* primary, const Man* driver, const char* what, double time)
{
    if (!driver || isUpset(primary))
        return false;
    if (time - ride.freesAt < kFrees + 3.0) // this one is not over yet
    {
        driver->bot->setBotStuck(false);
        driver->bot->getBotNavigation()->clearProgress();
        return true;
    }
    if (flat(ride.at, ride.caught) > 25.0f || time - ride.freesAt > 180.0)
        ride.frees = 0;
    const bool done = ride.frees >= kMostFrees;
    std::vector<Contact> threats;
    if (done)
    {
        if (ride.armour)
            contactsOf(driver->bot, ride.at, threats, 10.0, 150.0f, 1);
        if (threats.empty() || time - ride.freesAt > 60.0)
            return false;                   // else its gun is worth more than two men on foot
    }
    driver->bot->setBotStuck(false);
    driver->bot->getBotNavigation()->clearProgress();
    primary->getAIObject()->setIsAllowedByBots(true);
    banned.erase(ride.vehicle);
    if (done)
        return true;
    ++ride.frees;
    ride.caught = ride.at;
    ride.freesAt = time;
    const NavmeshVehicle* const vehicle = NavmeshSystem::instance().vehicle(ride.object);
    const int came = backAlong(ride.trail, ride.at, 3.0f), to = backAlong(ride.trail, ride.at, 5.0f + 10.0f * ride.frees);
    ride.wasAhead = !vehicle || came < 0
        || (ride.at.x - ride.trail[came].x) * vehicle->forward.x + (ride.at.z - ride.trail[came].z) * vehicle->forward.z >= 0.0f;
    ride.backs = to >= 0;
    ride.shifts = false;
    ride.backsUntil = time + kFrees + 12.0;
    if (ride.backs)
        ride.refuge = ride.trail[to];
    ride.hasStop = false;
    ride.wayTo.x += 50.0f;                  // its way anew
    char text[200];
    std::snprintf(text, sizeof(text), "%s, %.0f %% of its health: works itself free, %d of %d, back to %.0f/%.0f", what, healthOf(primary) * 100.0f, ride.frees, kMostFrees,
                  ride.refuge.x, ride.refuge.z);
    tell(ride, text);
    return true;
}

// Its guns do not reach somebody from where it stands: he is at its feet, below the edge of the mound that it stands on, or behind a corner. A few dozen metres on they do.
void shifts(Ride& ride, Information* primary, const Man& driver, double time)
{
    Information* const target = informationManager->getInformation(driver.bot->getFiringTarget());
    if (!target)
        return;
    const Vec3& his = target->getPosition();
    Vec3 best = ride.at;
    float least = 8.0f;
    for (float away = 30.0f; away < 46.0f; away += 15.0f)
        for (int i = 0; i < 12; ++i)
        {
            const float angle = 0.52359878f * i;
            const Vec3 there = {ride.at.x + std::cos(angle) * away, ride.at.y, ride.at.z + std::sin(angle) * away};
            Vec3 at = there;
            if (!nearGoal(ride.body, ride.at, there, at) || flat(at, there) > 12.0f || flat(at, his) < 15.0f)
                continue;
            const float metres = flat(at, his), down = std::fabs(at.y + kTurret - his.y) / metres;
            const float cost = 0.08f * std::fabs(metres - 40.0f) + (down > 0.2f ? 10.0f : 0.0f)
                + (clearLine(above(at, kTurret), above(his, 1.2f), primary->getAIObject()) ? 0.0f : 10.0f);
            if (cost < least)
            {
                least = cost;
                best = at;
            }
        }
    ride.freesAt = time - kFrees - 1.0;     // not again at once, found or not
    if (flat(best, ride.at) < 15.0f)
        return;
    ride.backs = ride.shifts = true;
    ride.backsUntil = time + 30.0;
    ride.refuge = best;
    ride.hasStop = false;
    char text[200];
    std::snprintf(text, sizeof(text), "does not get at %s, %.0f m away: shoots from %.0f/%.0f", target->getName().c_str(), flat(ride.at, his), best.x, best.z);
    tell(ride, text);
}

// What it has taken: each gets out below his own share of its health. True when that is the end of the ride: nobody drives it.
bool takesTooMuch(Ride& ride, Information* primary)
{
    const float health = healthOf(primary);
    bool all = false;
    for (std::size_t i = 0; i < ride.seats.size(); ++i)
    {
        Seat& seat = ride.seats[i];
        Information* const info = seat.taken ? infoOf(seat.handle) : 0;
        float below = info ? shareOf(seat.bot, info, primary, i == 0) : 0.0f;
        if (ride.armour && !ride.noWay && tuning().Crew_stays > 0.0f && !(desk() && desk()->burns(ride.object)))
            below = std::min(below, tuning().Crew_stays);           // it drives, and does not burn: nobody leaves it to the enemy
        if (!info || !(health < below))
            continue;
        if (!seat.leaves)
            say(LogSquad, "ride %d: bot %u gets out of %s, it has %.0f %% of its health left, his limit is %.0f %%%s", ride.number, seat.bot,
                ride.name.c_str(), health * 100.0f, below * 100.0f, lineOf(info) < 0.0f && lineOf(primary) < 0.0f ? " (the original's)" : "");
        seat.leaves = true;
        all = all || !i;
    }
    return all;
}

void leaveAtOnce(Ride& ride, double time)
{
    for (std::size_t i = 0; i < ride.seats.size(); ++i)
        if (ride.seats[i].taken)
            ride.seats[i].leaves = true;
        else
            release(ride, ride.seats[i], 0, time);
    if (!crewOf(ride, true))
        end(ride, "given up", time);
    else if (time - ride.givenAt > kStays)
        letGo(ride, "somebody does not get off", time);
}

double lasted(const Ride& ride, double time) { return time - ride.mind.since; }

RideFacts factsOf(Ride& ride, Information* primary, const Man* driver, double time)
{
    RideFacts facts;
    facts.time = time;
    facts.driver = driver != 0;
    facts.pressed = time - ride.pressedAt < 1.5;
    facts.hasStop = ride.hasStop;
    if (ride.mind.phase == RideRoll && ride.hasStop)
    {
        const float speed = static_cast<float>(primary->getMobile()->getSpeedMagnitude()), left = flat(ride.at, ride.stop);
        if (left < ride.best - 2.0f)
        {
            ride.best = left;
            ride.bestAt = time;
        }
        facts.there = speed < 2.0f && (left < (ride.boat ? 11.0f : kThere) || (left < 25.0f && time - ride.bestAt > 4.0));
        if (!facts.there && time - ride.bestAt > 45.0)
        {
            tell(ride, "gets no nearer to its stop");       // nobody sits in it for good, wherever that is
            facts.there = true;
        }
    }
    // Out at sea nobody gets out because there is no way on.
    else if (ride.mind.phase == RideRoll && ride.noWay && ride.boat && ride.trail.size() > 5)
        facts.hasStop = false;
    else if (ride.mind.phase == RideRoll && ride.noWay && !ride.tries && !(time - ride.noWayAt < 6.0 && !wayBlocks().empty()))
        facts.hasStop = facts.there = ride.letsOff = true;  // on foot, then
    for (std::size_t i = 0; i < ride.seats.size(); ++i)
    {
        const Seat& seat = ride.seats[i];
        const Man* const man = seat.bot == kNobody ? 0 : manOf(seat.bot);
        facts.leaving += seat.taken && seat.leaves ? 1 : 0;
        if (!man || seat.taken)
            continue;
        ++facts.awaited;
        facts.due = std::max(facts.due, seat.due);
        facts.coming = facts.coming || time - seat.movedAt < 1.5 || flat(man->at, ride.at) < 5.0f;
        facts.close = facts.close || flat(man->at, ride.at) < 8.0f;
    }
    const float human = ride.mind.phase == RideLoad && crewOf(ride, false) < static_cast<int>(ride.seats.size())
                            ? humanNear(ride.at, ride.side, 20.0f) : -1.0f;
    if (human >= 0.0f)
    {
        ++facts.awaited;
        facts.coming = true;
        facts.close = facts.close || human < 8.0f;
    }
    facts.stays = ride.armour && !ride.noWay;
    const Seat* const guard = ride.guard >= 0 ? &ride.seats[ride.guard] : 0;
    const Man* const his = guard && guard->bot != kNobody && !guard->leaves ? manOf(guard->bot) : 0;
    facts.guard = his && (guard->taken || his->vehicle == ride.vehicle);        // he may be on his way from the wheel
    facts.idle = ride.idle;
    facts.clears = ride.clears != 0;
    facts.lifts = ride.lifts >= 0;
    facts.waits = driver && boardsWhich(driver->bot) == ride.vehicle;
    Vec3 where = {0.0f, 0.0f, 0.0f};
    double said = 0.0;
    facts.told = driver && ride.mind.phase == RideLoad && lasted(ride, time) > 1.0 && callerOf(*driver, kSaysGo, 40.0f, where, said) != 0
                 && said > ride.mind.since;
    facts.onward = ride.hasGoal && !ride.way.empty() && !ride.hasStop && ride.length - ride.along > 25.0f;
    return facts;
}

// One at the gun of a car, the others on foot: as long as there is somebody to cover, or a place to hold. With nobody left he
// goes himself. Stopped before an enemy it goes on once the way is clear, and in any case with the others.
void cover(Ride& ride, const Man& lead, double time)
{
    const unsigned int his = ride.seats[ride.guard].bot;
    bool others = hasOthers(ride, his) || (ride.owned && !ride.early);
    for (std::size_t i = 0; i < men.size() && ride.early && !others; ++i)
        others = men[i].side == ride.side && men[i].id != his && men[i].vehicle == kNobody && flat(men[i].at, ride.at) < 60.0f;
    if (others)
        ride.coversAt = time;
    ride.idle = time - ride.coversAt > 15.0;
    if (!ride.early || !ride.hasStop)
        return;
    if (dangerAhead(ride, lead, tuning().Crew_danger) >= 0.0f)
        ride.dangerAt = time;
    if (time - ride.dangerAt > 6.0)
    {
        ride.hasStop = ride.early = false;
        tell(ride, "the way is clear");
    }
}

// Who stays at the gun of a car while the others take the flag: whoever sits there, or one of those who would get off; the
// driver when he is alone in it and others are there already.
int guardOf(Ride& ride, double time)
{
    if (!ride.views || !ride.letsOff || ride.noWay || ride.armour || ride.boat)
        return -1;
    const int crew = crewOf(ride, true), gunner = gunnerOf(ride);
    if (gunner >= 0)
        return crew > 1 || hasOthers(ride, ride.seats[gunner].bot) ? gunner : -1;
    const int gun = gunnerOf(ride, true);
    int from = -1;
    for (std::size_t i = 0; i < ride.seats.size(); ++i)
        from = ride.seats[i].taken ? static_cast<int>(i) : from;
    if (gun < 0 || from < 0 || (crew == 1 && !hasOthers(ride, ride.seats[from].bot)))
        return -1;
    const unsigned int bot = ride.seats[from].bot;
    release(ride, ride.seats[from], "moves over to the gun", time);
    promise(ride, ride.seats[gun], bot, time);
    return gun;
}

void update(Ride& ride, double time)
{
    const Tuning& t = tuning();
    Information* const primary = infoOf(ride.vehicle);
    if (!primary || primary->getObjectId() != ride.object || !riddenOf(primary) || !(healthOf(primary) > 0.0f))
        return end(ride, "it is gone", time);
    if (isOthers(primary, ride.side, true, ride.key))
        return end(ride, "somebody else has it", time);
    ride.at = primary->getPosition();
    lookInside(ride, time);
    walkUp(ride, time);
    const Man* const driver = ride.seats[0].taken ? manOf(ride.seats[0].bot) : 0;
    const Man* lead = driver;
    for (std::size_t i = 0; i < ride.seats.size() && !lead; ++i)
        lead = ride.seats[i].bot == kNobody ? 0 : manOf(ride.seats[i].bot);
    if (!lead)
    {
        char text[96];
        std::snprintf(text, sizeof(text), "%s; %.0f m wide there", ride.mind.phase == RideUnload ? "everyone is off"
                      : ride.given ? "given up" : "nobody has a seat in it any more", widthAt(ride, primary));
        return end(ride, text, time);
    }
    if (ride.trail.empty() || flat(ride.at, ride.trail.back()) > 4.0f)
    {
        if (ride.trail.size() > 40)
            ride.trail.erase(ride.trail.begin());
        ride.trail.push_back(ride.at);
    }
    if (time - ride.freesAt < kFrees && flat(ride.at, ride.caught) > 6.0f)
        ride.freesAt = time - kFrees;       // it is off it
    if (ride.backs && (time > ride.backsUntil || (!ride.shifts && flat(ride.at, ride.refuge) < 8.0f)))
    {
        ride.backs = ride.hasStop = false;
        ride.wayTo.x += 50.0f;
    }
    if (!ride.given && !ride.boat && driver && driver->bot->isBotStuck())
        worksFree(ride, primary, driver, "caught", time);
    const char* const why = ride.given ? 0 : takesTooMuch(ride, primary) ? "it has taken too much" : ruin(primary, driver);
    if (why)
    {
        ride.given = true;
        ride.givenAt = time;
        shun(ride.object, time);
        if (driver)
            driver->bot->setBotStuck(false);
        primary->getAIObject()->setIsAllowedByBots(true);           // `shun` keeps them off for a while: not for the rest of the round
        banned.erase(ride.vehicle);
        char text[96];
        std::snprintf(text, sizeof(text), "everyone out: %s", why);
        tell(ride, text);
    }
    if (ride.given)
        return leaveAtOnce(ride, time);
    if (lead->bot->getIncommingFireTotalStrengthAgainstSelf() > 0.0f)
        ride.pressedAt = time;
    fallsBack(ride, primary, driver, time);
    if (driver && ride.armour && !ride.mends && !ride.backs && ride.mind.phase == RidePost && time - ride.freesAt > 20.0 && aimsInVain(driver->bot))
        shifts(ride, primary, *driver, time);
    setGoal(ride, *lead, time);
    // Who sits in it and has been told to be somewhere else gets off, and goes there.
    for (std::size_t i = 1; i < ride.seats.size() && ride.hasGoal && !ride.mends && !ride.backs; ++i)
        if (const Man* const man = ride.seats[i].taken && !ride.seats[i].leaves ? manOf(ride.seats[i].bot) : 0)
            if (const Told* const told = isOnHisOwn(man->bot) ? toldOf(man->bot) : 0)
                if (told->mission.kind != MissionTransport && told->mission.kind != MissionFollow && flat(told->mission.place, ride.goal) > 60.0f)
                {
                    ride.seats[i].leaves = true;
                    say(LogSquad, "ride %d: bot %u gets out, he has been told to go elsewhere", ride.number, ride.seats[i].bot);
                }
    if (ride.mends || ride.backs)           // that before anything else, and it stays there
    {
        ride.goal = ride.refuge;
        ride.hasGoal = ride.owned = true;
        ride.radius = 10.0f;
    }
    // Who has been sent into another one gets out of this one.
    for (std::size_t i = 0; i < ride.seats.size(); ++i)
        if (const Man* const man = ride.seats[i].taken && !ride.seats[i].leaves ? manOf(ride.seats[i].bot) : 0)
        {
            const unsigned int other = boardsWhich(man->bot);
            if (other == kNobody || other == ride.vehicle)
                continue;
            say(LogSquad, "ride %d: bot %u gets out, his leader has sent him into another vehicle", ride.number, ride.seats[i].bot);
            if (i == 0)
            {
                ride.given = true;
                ride.givenAt = time;
            }
            ride.seats[i].leaves = true;
        }
    if (ride.hasGoal || !driver)
        ride.goalAt = time;
    else if (time - ride.goalAt > 15.0)
        return letGo(ride, "nothing to do for it", time);
    if (driver || (ride.mind.phase == RidePost && ride.guard >= 0))
        lookAhead(ride, *lead, time);
    if (ride.boat && ride.adrift >= 0.0 && time - ride.adrift > 50.0)
        return letGo(ride, "no shore for it anywhere", time);
    // It has driven to where its mesh has no ground: pushed there, or slid. That is no reason to go on foot. What has never moved stands on a ship, or shut in.
    if (ride.noWay && !ride.boat && ride.noWayAt == time && driver && ride.trail.size() > 3 && groundOf(NavmeshSystem::instance().store(ride.body), ride.at) < 0
        && worksFree(ride, primary, driver, "off its ground", time))
        ride.noWay = false;
    if (ride.mind.phase == RidePost && ride.guard >= 0)
        cover(ride, *lead, time);
    if (driver)
        dropsLift(ride, time);
    if (driver && ride.lifts < 0 && !ride.boat)
        seekThrough(ride, time);
    if (driver && ride.mind.phase == RideClear)
        clear(ride, time);
    if (ride.mind.phase == RideLoad || time - ride.calledAt < 60.0)
        offer(ride, time);                  // to the last moment

    RideFacts facts = factsOf(ride, primary, driver, time);
    facts.hopes = ride.mind.phase == RideLoad && (ride.lifts < 0 || ride.liftThere) && hasHopes(ride, time);
    RideRules rules;
    rules.wait = ride.boat ? t.Cross_wait : t.Crew_wait;
    rules.lonely = comeBack(ride, time) ? std::max(t.Crew_lonely, t.Crew_wait) : t.Crew_lonely;
    rules.reach = ride.reach;
    Bot* const drives = ride.seats[0].bot != kNobody ? IBotManager::instance->getBotFromId(ride.seats[0].bot) : 0;
    const SquadPlan* const his = drives ? knownPlan(static_cast<BotMain*>(drives)) : 0;
    if (his && his->told == MissionRush)    // there at once: only for those who are a few steps from it
    {
        rules.wait = std::min(rules.wait, kRushWaits);
        rules.lonely = std::min(rules.lonely, 0.5f * kRushWaits);
    }
    const RidePhase before = ride.mind.phase;
    if (!advance(facts, rules, ride.mind))
        return;
    if (before == RideUnload && facts.leaving)
        return letGo(ride, "somebody does not get off", time);
    if (before == RideGather && ride.mind.phase == RideOver)
    {
        // Something keeps him from it, or his mod keeps him from ever getting in: somebody else, or something else.
        shun(ride.object, time);
        if (ride.seats[0].bot != kNobody)
            lefts[ride.seats[0].bot] = Left(objectOf(ride.vehicle), time);
    }
    char text[200];
    std::snprintf(text, sizeof(text), "%s -> %s: %s; %d aboard of %d seats, %.0f m to the goal", ridePhaseName(before),
                  ridePhaseName(ride.mind.phase), ride.mind.why, crewOf(ride, true), static_cast<int>(ride.seats.size()),
                  flat(ride.at, ride.goal));
    tell(ride, text);
    if (before == RidePost && ride.mind.phase != RideUnload)    // it goes on: whoever got off it here gets in again
    {
        for (std::map<unsigned int, Left>::iterator it = lefts.begin(); it != lefts.end();)
            if (it->second.first == ride.object)
                it = lefts.erase(it);
            else
                ++it;
        ride.calledAt = time;
        ride.reach = t.Crew_wait + 12.0f;   // for the wheel, until it is known who comes
        offer(ride, time);
        for (std::size_t i = 0; i < ride.off.size(); ++i)
            if (const Man* const man = manOf(ride.off[i]))
            {
                const char* const busy = riders.count(man->id) ? 0 : refusal(tripOf(ride), *man, true, time, true);
                const bool waits = busy && mayComeBack(ride, *man, time);
                if (waits)
                    calls[man->id] = time + t.Crew_wait;
                if (busy)
                    say(LogSquad, "ride %d: %s bot %u, %.0f m away: %s", ride.number, waits ? "waits for" : "goes on without", man->id,
                        flat(man->at, ride.at), busy);
            }
    }
    if (ride.mind.phase != RidePost && ride.mind.phase != RideUnload)
        ride.guard = -1;
    ride.liftThere = ride.liftThere || (ride.lifts >= 0 && before == RideRoll && ride.mind.phase == RideLoad);
    if (ride.mind.phase == RideRoll)
    {
        for (std::size_t i = 0; i < ride.seats.size(); ++i)
            if (!ride.seats[i].taken)
                release(ride, ride.seats[i], "it leaves without him", time);
        leftBehind(ride, time);
        if (before == RideLoad && ride.liftThere)
        {
            ride.lifts = -1;                // he is in, or does not come
            ride.liftThere = ride.hasStop = false;
        }
        for (std::size_t i = 0; i < ride.off.size(); ++i)
            calls.erase(ride.off[i]);
        ride.off.clear();
        ride.calledAt = -1000.0;
        ride.best = 1e9f;
        ride.bestAt = time;
    }
    else if (ride.mind.phase == RideUnload)
    {
        if (ride.noWay)
            shun(ride.object, time);
        if (ride.makesWay)
        {
            ride.makesWay = false;
            ride.wayTo.x += 50.0f;          // its goal again, for what goes on
        }
        ride.guard = before == RideRoll ? guardOf(ride, time) : -1;
        ride.coversAt = ride.dangerAt = time;
        ride.idle = false;
        for (std::size_t i = 0; i < ride.seats.size(); ++i)
            ride.seats[i].leaves = ride.seats[i].taken && static_cast<int>(i) != ride.guard
                                   && (!ride.armour || ride.noWay || (ride.letsOff && !keepsSeat(ride.seats[i].offer)));
    }
    else if (ride.mind.phase == RidePost && ride.letsOff && ride.armour)
    {
        enterPhase(ride.mind, RideRoll, time, "goes on to cover them");
        setStop(ride, coverOf(ride), "goes on to cover them", false, time);
    }
    else if (ride.mind.phase == RideOver)
        end(ride, ride.mind.why, time);
}

// ---- who gets a seat

struct Chance
{
    Information* primary;
    const NavmeshVehicle* vehicle;
    float gun;
    int seats;
    bool boat;
};

// Nothing without the navigation mesh: it says whether one can drive away from there, and the crews need it to drive.
std::vector<Chance> unused(int side, double time)
{
    std::vector<Chance> free;
    if (!crewsServe())
        return free;
    std::vector<unsigned int> handles;
    static_cast<IAIInformationEnvironment*>(AISingletonServer::m_iaiInformationEnvironment)->getAllInformation(handles, side, true, 0, 0);
    NavmeshSystem& mesh = NavmeshSystem::instance();
    for (std::size_t i = 0; i < handles.size(); ++i)
    {
        Information* const primary = infoOf(handles[i]);
        const NavmeshVehicle* const vehicle = riddenOf(primary);
        if (!vehicle || rides.count(primary->getObjectId()) || !primary->getAIObject()->getIsAllowedByBots()
            || !primary->getUnit()->isTeamLocked(side) || primary->getUnit()->isOccupied() || isUpset(primary)
            || !(healthOf(primary) > boardsAbove(primary, side)) || primary->getMobile()->getSpeedMagnitude() > 1.0f || isOthers(primary, side))
            continue;
        const std::map<unsigned int, double>::const_iterator his = kept.find(primary->getObjectId());
        if (his != kept.end() && time < his->second)
            continue;
        const std::map<unsigned int, Shy>::const_iterator shy = shies.find(primary->getObjectId());
        NavmeshSpot spot;
        if ((shy != shies.end() && time < shy->second.until && !unwanted.count(primary->getObjectId()))
            || !mesh.store(mesh.bodyOf(*vehicle)).find(vehicle->at, 6.0f, 3.0f, 4.0f, -1, spot))
            continue;
        const Chance one = {primary, vehicle, gunOf(primary), static_cast<int>(seatsOf(primary, side).size()),
                            mesh.bodyOf(*vehicle) == BodyBoat};
        free.push_back(one);
        bool known = !one.boat;
        for (std::size_t b = 0; b < berths.size() && !known; ++b)
            known = flat(berths[b], vehicle->at) < 25.0f;
        if (!known && berths.size() < 64)
            berths.push_back(vehicle->at);
    }
    return free;
}

// What a vehicle is worth to a man, in seconds; `mates`: how many get in with him.
float worth(const Chance& one, const Man& man, float away, float left, const Vec3& goal, int mates)
{
    const Tuning& t = tuning();
    float gain = rideGain(left, away, flat(one.primary->getPosition(), goal) * 1.2f, t.Crew_dismount);
    if (away < kMoves && unwanted.count(one.primary->getObjectId()))
        return 200.0f - away;               // it stops the way up for one of ours
    if (one.gun > 0.0f)                     // a gun is worth more than the way
        gain = std::max(gain, 0.0f) + (left > 40.0f ? 25.0f : 0.0f) - away / 6.0f;
    else if (!mates && left < t.Crew_alone)
        return -1.0f;
    return gain + 4.0f * std::min(mates, one.seats - 1);
}

// What a boat is worth to one whose way leads through water that is too wide to swim, in seconds; < 0: nothing. `mates`: who sails with him.
float worthOfBoat(const Chance& one, const Man& man, float away, const Vec3& place, Vec3& goal, int& mates)
{
    const SquadPlan* const plan = knownPlan(man.bot);
    if (!plan || !plan->hasObjective || !(plan->swim.longest > tuning().Cross_swims) || away > tuning().Cross_reach)
        return -1.0f;
    goal = plan->objective;
    mates = 0;
    for (std::size_t k = 0; k < men.size(); ++k)
        mates += &men[k] != &man && men[k].side == man.side && men[k].key == man.key && men[k].foot && !riders.count(men[k].id)
                 && flat(men[k].at, place) < tuning().Cross_reach ? 1 : 0;
    const float walked = std::max(0.0f, plan->whole - plan->swim.metres);
    return sailGain(SailFacts(plan->swim.metres, walked, away * 1.2f, flat(place, goal) * 1.1f, 50.0f)) + 4.0f * std::min(mates, one.seats - 1);
}

// The vehicles nobody uses: each to the man it serves best, and his squad gets in with him.
void begins(int side, double time)
{
    std::vector<Chance> free = unused(side, time);
    for (int turn = 0; turn < 3 && !free.empty(); ++turn)
    {
        const Man* best = 0;
        std::size_t which = 0;
        float most = tuning().Crew_gain, his = 0.0f;
        for (std::size_t j = 0; j < men.size(); ++j)
        {
            const Man& man = men[j];
            if (man.side != side || !man.foot || riders.count(man.id))
                continue;
            for (std::size_t i = 0; i < free.size(); ++i)
            {
                const Vec3 place = free[i].primary->getPosition();
                const float away = flat(man.at, place);
                float left = 0.0f;
                Vec3 goal = {0.0f, 0.0f, 0.0f};
                const bool wanted = away < kMoves && unwanted.count(free[i].primary->getObjectId()) != 0;
                const std::map<std::pair<unsigned int, int>, double>::const_iterator cut =
                    cutOff.find(std::make_pair(free[i].primary->getObjectId(), man.key));
                if (!wanted && cut != cutOff.end() && time < cut->second)
                    continue;
                if (free[i].boat)
                {
                    int mates = 0;
                    const float value = hasJustLeft(man.id, free[i].primary->getHandle(), time) || busyFor(man.bot, away, true)
                                            ? -1.0f : worthOfBoat(free[i], man, away, place, goal, mates);
                    if (value <= most)
                        continue;
                    most = value;
                    best = &man;
                    which = i;
                    his = away;
                    continue;
                }
                const SquadPlan* const known = knownPlan(man.bot);
                if (!wanted && known && known->swim.longest > tuning().Cross_swims)
                    continue;               // no wheels take him over there
                if (away > tuning().Board_furthest || hasJustLeft(man.id, free[i].primary->getHandle(), time)
                    || !goesTo(man, left, goal) || busyFor(man.bot, away, wanted) || (!wanted && !(free[i].gun > 0.0f) && isInFight(man)))
                    continue;
                int mates = 0;              // who would get in with him
                const Trip trip = {man.key, free[i].primary->getHandle(), place, goal, false, false, false};
                for (std::size_t k = 0; k < men.size(); ++k)
                    mates += &men[k] != &man && men[k].side == side && !refusal(trip, men[k], false, time);
                const float value = worth(free[i], man, away, left, goal, mates);
                if (value <= most)
                    continue;
                most = value;
                best = &man;
                which = i;
                his = away;
            }
        }
        if (!best)
            return;
        // Nothing with wheels gets to a ship, or over a river: he looks for something else then.
        const unsigned int object = free[which].primary->getObjectId();
        const SquadPlan* const plan = knownPlan(best->bot);
        Vec3 end = {0.0f, 0.0f, 0.0f};
        if (plan && plan->hasObjective && !unwanted.count(object)
            && !(free[which].boat ? nearWater(free[which].primary->getPosition(), plan->lands, 60.0f, end)
                                  : nearGoal(NavmeshSystem::instance().bodyOf(*free[which].vehicle), free[which].primary->getPosition(), plan->objective, end)))
        {
            cutOff[std::make_pair(object, best->key)] = time + 30.0;
            say(LogSquad, "squad %d: %s leads to nothing near its objective, %.0f m away: not that one", best->key,
                free[which].primary->getName().c_str(), flat(free[which].primary->getPosition(), plan->objective));
            continue;
        }
        Ride& ride = begin(free[which].primary, *free[which].vehicle, *best, time);
        promise(ride, ride.seats[0], best->id, time);
        setGoal(ride, *best, time);
        char text[200];
        std::snprintf(text, sizeof(text), "bot %u goes to its wheel, %.0f m away, %.0f m to the goal (worth %.0f)", best->id, his,
                      flat(best->at, ride.goal), most);
        tell(ride, text);
        offer(ride, time);
        free.erase(free.begin() + which);
    }
}

// Whoever sits in something that rolls without a ride: he was born at its wheel, or his ride is over.
void adopt(double time)
{
    for (std::size_t i = 0; i < men.size(); ++i)
    {
        const Man& man = men[i];
        if (man.vehicle == kNobody || riders.count(man.id))
            continue;
        Information* const primary = infoOf(man.vehicle);
        const NavmeshVehicle* const vehicle = riddenOf(primary);
        const std::map<unsigned int, double>::const_iterator free = vehicle ? unled.find(primary->getObjectId()) : unled.end();
        if (!vehicle || rides.count(primary->getObjectId()) || isOthers(primary, man.side, true, man.key) || (free != unled.end() && time < free->second))
            continue;
        Ride& ride = begin(primary, *vehicle, man, time);
        for (std::size_t j = 0; j < ride.seats.size(); ++j)
            if (ride.seats[j].handle == man.seat)
                promise(ride, ride.seats[j], man.id, time);
        tell(ride, "somebody sits in it already");
    }
}

// Vehicle.log: each driver, every other second.
void write(double time)
{
    for (std::size_t i = 0; i < men.size() && tuning().Log_every > 0.0f; ++i)
    {
        const Man& man = men[i];
        if (man.seat == kNobody || man.seat != man.vehicle || !man.own->getMobile())
            continue;
        double& last = written[man.id];
        if (time - last < kWritten && time >= last)
            continue;
        last = time;
        const Ride* const ride = rideOf(man.id);
        float left = 0.0f;
        int bumps = 0;
        const char* const state = man.bot->getBotNavigation()->roadState(left, bumps);
        Vec3 goal = {0.0f, 0.0f, 0.0f};
        const bool sent = man.bot->getWaypoints() && man.bot->getWaypoints()->getGoalPoint(goal);
        const bool stops = ride && ride->hasStop;
        say(LogVehicle, "bot %u side %d %s at %.1f/%.1f/%.1f %.1f m/s, ride %d %s (%s), crew %d, order %s, %.0f m to the goal, "
                        "stop %.1f/%.1f, road %s %.0f m, waypoint %s %.1f/%.1f",
            man.id, man.side, man.own->getName().c_str(), man.at.x, man.at.y, man.at.z,
            static_cast<float>(man.own->getMobile()->getSpeedMagnitude()), ride ? ride->number : 0,
            ride ? ridePhaseName(ride->mind.phase) : "none", ride ? ride->mind.why : "", ride ? crewOf(*ride, true) : 0,
            !ride ? orderOf(man.bot) : !ride->hasGoal ? "none" : ride->postAt > 0.0 ? "round" : ride->owned ? "hold" : "take",
            ride ? flat(ride->at, ride->goal) : 0.0f, stops ? ride->stop.x : 0.0f, stops ? ride->stop.z : 0.0f, state, left,
            sent ? "at" : "none", goal.x, goal.z);
    }
}

// His ride, when he sits at its wheel.
Ride* drivenBy(Bot* bot)
{
    Ride* const ride = crewsServe() ? rideOf(bot->getBotId()) : 0;
    return ride && ride->seats[0].taken && ride->seats[0].bot == bot->getBotId() ? ride : 0;
}

} // namespace

bool crewsServe()
{
    const Tuning& t = tuning();
    return t.Crew_active > 0.0f && t.Arbiter_active > 0.0f && advanced(LayerSquad) && MeshNavigator::serves()
           && NavmeshSystem::instance().settings.Drive >= 1.0f;
}

void forgetCrews()
{
    rides.clear();
    riders.clear();
    lefts.clear();
    wishes.clear();
    calls.clear();
    shies.clear();
    unled.clear();
    kept.clear();
    landed.clear();
    berths.clear();
    gaveUp.clear();
    cutOff.clear();
    unwanted.clear();
    banned.clear();
    answered.clear();
    forgetBlocks();
    written.clear();
    men.clear();
    births.clear();
    over.clear();
    returns.clear();
    lives.clear();
    nextThink = nextOffer = 0.0;
}

void thinkCrews()
{
    const double time = now();
    if (time < lastTime - 1.0)
        forgetCrews();
    lastTime = time;
    if (time < nextThink)
        return;
    nextThink = time + kEvery;
    if (!crewsServe())
    {
        if (!rides.empty())
            forgetCrews();
        return;
    }
    lookForBlocks(time);
    for (std::map<unsigned int, double>::iterator it = unwanted.begin(); it != unwanted.end();)
        if (time > it->second)
            unwanted.erase(it++);
        else
            ++it;
    for (std::map<unsigned int, double>::iterator it = banned.begin(); it != banned.end();)
    {
        Information* const vehicle = infoOf(it->first);
        if (vehicle && time - it->second < 90.0)
        {
            ++it;
            continue;
        }
        if (vehicle && vehicle->getAIObject())
            vehicle->getAIObject()->setIsAllowedByBots(true);
        it = banned.erase(it);
    }
    muster(time);
    adopt(time);
    for (std::map<unsigned int, Ride>::iterator it = rides.begin(); it != rides.end();)
    {
        update(it->second, time);
        if (it->second.mind.phase == RideOver)
            it = rides.erase(it);
        else
            ++it;
    }
    answerCalls(time);
    if (time >= nextOffer)
    {
        nextOffer = time + kOffers;
        for (std::map<unsigned int, Ride>::iterator it = rides.begin(); it != rides.end(); ++it)
            offer(it->second, time);
        begins(1, time);
        begins(2, time);
    }
    write(time);
}

void setsOutFor(BotMain* bot, unsigned int handle, double until)
{
    if (crewsServe() && !hasSeat(bot))
        wishes[bot->getBotId()] = Wish(handle, until);
}

namespace {

SeatWord wishOf(Bot* bot, unsigned int& seat)
{
    const std::map<unsigned int, Wish>::iterator wish = wishes.find(bot->getBotId());
    if (wish == wishes.end())
        return SeatOriginal;
    Information* const own = selfOf(bot);
    Information* const wanted = infoOf(wish->second.first);
    // A seat has no health of its own: the whole of it counts.
    Information* const whole = !wanted || wanted->isPrimary() ? wanted : infoOf(wanted->getPrimaryObject(bot->getSide()));
    if (now() < wish->second.second && own && own->isOfType(ITSoldier) && controls(static_cast<BotMain*>(bot)) && wanted
        && wanted->getUnit() && !wanted->getUnit()->isOccupied() && whole && !isGone(whole))
    {
        seat = wish->second.first;
        return SeatTake;
    }
    wishes.erase(wish);
    return SeatOriginal;
}

} // namespace

SeatWord seatFor(Bot* bot, unsigned int& seat)
{
    if (!crewsServe())
        return SeatOriginal;
    Ride* const ride = rideOf(bot->getBotId());
    const Seat* const his = ride ? seatOf(*ride, bot->getBotId()) : 0;
    if (!his && isPosted(bot))              // he is on foot, beside his installation: what he has come to life in is for the others
    {
        Information* const sits = selfOf(bot);
        if (sits && !sits->isOfType(ITSoldier) && !sits->isOfType(ITAir))
            return SeatLeave;
    }
    if (!his)
        return wishOf(bot, seat);
    Information* const own = his ? selfOf(bot) : 0;
    Information* const wanted = own ? infoOf(his->handle) : 0;
    if (!wanted || !wanted->getUnit())
        return SeatOriginal;
    seat = his->handle;
    if (own->isOfType(ITSoldier))
        return !controls(static_cast<BotMain*>(bot)) || his->leaves || wanted->getUnit()->isOccupied() ? SeatOriginal : SeatTake;
    if ((own->isPrimary() ? own->getHandle() : own->getPrimaryObject(bot->getSide())) != ride->vehicle)
        return SeatOriginal;
    if (his->leaves)
        return SeatLeave;
    return own->getHandle() == his->handle || wanted->getUnit()->isOccupied() ? SeatKeep : SeatTake;
}

bool refusesVehicle(Bot* bot, Information* vehicle)
{
    if (!crewsServe() || !leads(bot))
        return false;
    const std::map<unsigned int, double>::const_iterator call = calls.find(bot->getBotId());
    if (call != calls.end() && now() < call->second)
        return true;
    // Whoever flies a transport helicopter alone gets out this near a flag to take (BBChangeLandingCraft): he does not get in there.
    const SquadMember* const member = bot->getSquadMember();
    if (vehicle->isOfType(ITHelicopter) && !vehicle->hasArmament() && member && member->isCloseToNonOwnedTarget(625.0f, 10000.0f))
        return true;
    return hasJustLeft(bot->getBotId(), vehicle->getHandle(), now())
           || (!ledByPlayer(bot) && wheelsOf(vehicle) && !isOthers(vehicle, bot->getSide()));
}

int spawnsAt(BotMain* bot)
{
    const int side = bot->getSide();
    // docs/command-assets.md: his commander has opened one for his squad, where he wants to have them.
    if (command::IDesk* const has = desk())
        if (const int landing = has->landingFor(side, has->squadOf(bot->getPlayer()->getId())))
            if (static_cast<IAIGame*>(CommonSingletonServer::m_iaiGame)->isEligibleSpawnpoint(side, landing))
                return landing;
    SquadCoordinator* const squad = squadOf(bot);
    // Who has a mission of his own, the commander among them, comes back near it.
    const Told* const told = isOnHisOwn(bot) ? toldOf(bot) : 0;
    const SquadPlan* const plan = told ? 0 : missionPlan(squadKey(bot));
    if (!crewsServe() || !(tuning().Squad_together > 0.0f) || !leads(bot) || !squad || (ledByPlayer(bot) && !told) || !(plan || told))
        return 0;
    const Vec3 goal = told ? told->mission.place : plan->objective;
    IAIGame* const game = static_cast<IAIGame*>(CommonSingletonServer::m_iaiGame);
    const double time = now();
    // Beside his leader, who moves, he is asked again and again until he is back.
    Return& mine = returns[bot->getBotId()];
    if (mine.group && time < mine.until && time > mine.until - 3.0 && game->isEligibleSpawnpoint(side, mine.group))
        return mine.group;
    const bool anew = time > mine.until + 5.0 || time < mine.until - 3.0;
    const std::list<int>& groups = game->getSpawnPointList(side);
    const std::vector<Chance> free = unused(side, time);
    std::vector<Contact> threats;
    int best = 0;
    float least = 1e9f;
    SpawnFacts why;
    for (std::list<int>::const_iterator it = groups.begin(); it != groups.end(); ++it)
    {
        if (*it <= 0 || !game->isEligibleSpawnpoint(side, *it) || (*it > 191 && game->isVehicleSpawnGroup(*it)))
            continue;
        // Beside the leader of another squad ServerGameLogic::spawnPlayer refuses him, each time, and he stays dead.
        const int theirs = static_cast<IAIGameEffector*>(CommonSingletonServer::m_iaiGameEffector)->squadOfSpawnGroup(*it);
        if (theirs > 0 && theirs != squadKey(bot) % 1000)
            continue;
        const Vec3 at = game->getSpawnPointPosition(*it);
        SpawnFacts facts;
        facts.away = flat(at, goal);
        for (int i = 0; i < squad->getNumberOfSquadMembers(); ++i)
        {
            SquadMember* const member = squad->getSquadMember(i);
            BotMain* const mate = member && member->isBot() ? static_cast<BotMain*>(member->getBot()) : 0;
            if (!mate || mate == bot)
                continue;
            const Man* const alive = manOf(mate->getBotId());
            facts.mates += alive ? alive->foot && flat(alive->at, at) < 70.0f
                                 : mate->getPlayer() && !mate->getPlayer()->getIsAlive() && mate->getPlayer()->getSpawnGroup() == *it;
        }
        const bool sails = plan && plan->swim.longest > tuning().Cross_swims;
        for (std::size_t i = 0; i < free.size(); ++i)
            facts.seats += free[i].boat == sails && flat(free[i].primary->getPosition(), at) < (sails ? 120.0f : 60.0f) ? free[i].seats : 0;
        contactsOf(bot, at, threats, 8.0, 40.0f, 1);
        facts.hot = !threats.empty();
        const float cost = spawnCost(facts);
        if (cost >= least)
            continue;
        least = cost;
        best = *it;
        why = facts;
    }
    if (best && (anew || best != mine.group))
        say(LogSquad, "squad %d: bot %u comes back at group %d, %.0f m from the objective, with %d of his squad, %d seats%s", squadKey(bot),
            bot->getBotId(), best, why.away, why.mates, why.seats, why.hot ? ", an enemy there" : "");
    mine.group = best;
    mine.until = time + 2.0;
    return best;
}

void hasLeft(Bot* bot, unsigned int primary)
{
    if (!crewsServe())
        return;
    lefts[bot->getBotId()] = Left(objectOf(primary), now());
    wishes.erase(bot->getBotId());          // what he set out for is behind him
}

bool leftJustNow(Bot* bot, Information* vehicle)
{
    return crewsServe() && vehicle && hasJustLeft(bot->getBotId(), vehicle->isPrimary() ? vehicle->getHandle() : vehicle->getPrimaryObject(bot->getSide()), now());
}

bool keepsAboard(Bot* bot, Information* aircraft)
{
    if (!crewsServe() || !bot || !aircraft || !aircraft->isOfType(ITHelicopter) || !leads(bot) || !aircraft->getPhysical()
        || !(healthOf(aircraft) > bail() + 0.1f) || isUpset(aircraft))
        return false;
    const NavmeshSystem& mesh = NavmeshSystem::instance();
    const NavmeshStore& store = mesh.store(BodySoldier);
    const Vec3 at = aircraft->getPosition();
    NavmeshSpot below;
    const bool lands = store.find(at, 6.0f, 1.0f, 500.0f, -1, below);
    if (lands && at.y - below.at.y < 4.0f)
        return false;                       // it has touched down
    const int zone = lands ? store.zoneOf(below.polygon) : -1, flags = mesh.zoneOfFlags(BodySoldier);
    const double time = now();
    const std::map<unsigned int, Over>::iterator known = over.find(bot->getBotId());
    SquadPlan plan;
    int goal = -1;
    // No better place to come down than where the flag he is sent for is taken, be it a roof or a deck.
    NavmeshSpot pole;
    const bool takes = lands && zone != flags && aircraft->getMobile() && goalOf(static_cast<BotMain*>(bot), aircraft, plan, goal) && plan.flag
                       && !isWet(below.at, kWades)
                       && ((flat(below.at, plan.pole) < plan.radius && std::fabs(below.at.y + 1.0f - plan.pole.y) < plan.radius)
                           || (flat(below.at, plan.pole) < 60.0f && store.find(plan.pole, 3.0f, 2.5f, 3.0f, -1, pole) && store.zoneOf(pole.polygon) == zone));
    if (lands && (zone == flags || takes))
    {
        if (known != over.end())
        {
            say(LogBot, "bot %u: open ground below %s now, %.0f m down, after %.0f s", bot->getBotId(), aircraft->getName().c_str(), at.y - below.at.y,
                time - known->second.since);
            over.erase(known);
        }
        return false;
    }
    Over& mine = over[bot->getBotId()];
    if (time - mine.seen > 5.0 || time < mine.seen)
        mine.since = time;                  // another flight
    mine.seen = time;
    const bool leaves = lands && store.leads(zone, flags);      // off a roof, by its stairs or over its edge
    if (time - mine.said > 10.0 || time < mine.said)
    {
        mine.said = time;
        say(LogBot, "bot %u: stays in %s at %.0f/%.0f, %.0f m up: %s", bot->getBotId(), aircraft->getName().c_str(), at.x, at.z,
            lands ? at.y - below.at.y : 0.0f, leaves ? "a roof below" : lands ? "no way leads away from below" : "nothing to stand on below");
    }
    // The one who flies it does not circle over a ship for good.
    const bool flies = bot->getCurrentEquipment() == aircraft->getHandle();
    return leaves ? time - mine.since < 10.0 : !flies || time - mine.since < 30.0;
}

bool wheelsTo(Bot* bot, Vec3& to, float& near)
{
    const Ride* const ride = drivenBy(bot);
    if (!ride)
        return false;
    near = ride->boat ? 6.0f : 4.0f;
    // `holdsWheels` stops what rolls; who steers a boat is told to be where he is.
    const bool lies = ride->boat && (ride->mind.phase != RideRoll || ride->given);
    to = ride->hasStop && !lies ? ride->stop : ride->at;
    return true;
}

bool holdsWheels(Bot* bot)
{
    const Ride* const ride = drivenBy(bot);
    return ride && (ride->mind.phase == RideLoad || ride->mind.phase == RideUnload || ride->mind.phase == RideClear || ride->given || !ride->hasStop);
}

bool drivesRide(Bot* bot) { return drivenBy(bot) != 0; }

bool sailsRide(Bot* bot)
{
    const Ride* const ride = drivenBy(bot);
    return ride && ride->boat;
}

bool mustDrive(Bot* bot)
{
    const Ride* const ride = drivenBy(bot);
    return ride && (ride->mends || ride->backs) && flat(ride->at, ride->refuge) > 8.0f;
}

void caughtWith(Information* primary)
{
    if (primary && crewsServe())
        banned[primary->getHandle()] = now();
}

// He has got something in front of him that stops the way up: straight on against it, or his gun on it. Or he is caught, and works himself free.
void worksAtBlock(BotMain* bot, io::PlayerInput* input)
{
    Ride* const ride = drivenBy(bot);
    Vec3 at = {0.0f, 0.0f, 0.0f};
    const double since = ride ? now() - ride->freesAt : -1.0;
    if (ride && input && since >= 0.0 && since < kFrees && !ride->given && flat(ride->at, ride->caught) <= 6.0f)
    {
        Information* const own = selfOf(bot);
        IPIControlInfo* const controls = own ? own->getControlInfo() : 0;
        float throttle = 0.0f, turn = 0.0f;
        freeKeys(ride->frees, since, ride->wasAhead, throttle, turn);
        if (!controls)
            return;
        input->setInput(controls->getDriveTurnControl(), turn);
        input->setInput(controls->getDriveThrottleControl(), throttle);
        if (IAIObjectPhysical* const object = own->getAIObject()->getPhysical())
        {
            object->enablePhysics(1);
            object->enablePhysics(2);
        }
        return;
    }
    if (!ride || !input || ride->mind.phase != RideClear || !ride->clears || ride->doneAt >= 0.0 || !standsNow(ride->clears, at))
        return;
    Information* const own = selfOf(bot);
    const NavmeshVehicle* const vehicle = NavmeshSystem::instance().vehicle(ride->object);
    IPIControlInfo* const controls = own ? own->getControlInfo() : 0;
    const WayBlock* const block = wayBlock(ride->clears);
    if (!vehicle || !controls)
        return;
    if (ride->how == ClearPushes)
    {
        const Vec3 beyond = block ? block->sides[1 - ride->from] : at;
        const float toX = beyond.x - vehicle->at.x, toZ = beyond.z - vehicle->at.z;
        const float ahead = toX * vehicle->forward.x + toZ * vehicle->forward.z, right = toX * vehicle->right.x + toZ * vehicle->right.z;
        const float wrong = std::atan2(right, ahead);
        const bool turns = vehicle->tracked && std::fabs(wrong) > 0.5f;
        input->setInput(controls->getDriveTurnControl(), std::max(-1.0f, std::min(1.0f, wrong * 2.0f)));
        input->setInput(controls->getDriveThrottleControl(), turns ? 0.1f : 1.0f);
        if (IAIObjectPhysical* const object = own->getAIObject()->getPhysical())
        {
            object->enablePhysics(1);
            object->enablePhysics(2);
        }
        return;
    }
    const int which = ride->how == ClearShoots && bot->getFiringTarget() == static_cast<unsigned int>(-1) ? cannonOf(own) : -1;
    WeaponInfo* const gun = which < 0 ? 0 : WeaponInfoManager::m_instance->getInformation(own->getArmament()->getWeapon(which));
    if (!gun)
        return;
    const Mat4& muzzle = gun->getProjectileOrigin();
    const Vec3 from = {muzzle.m[12], muzzle.m[13], muzzle.m[14]};
    Vec3 dir = {at.x - from.x, at.y + 0.6f - from.y, at.z - from.z};
    const float away = std::max(0.1f, std::sqrt(dir.x * dir.x + dir.y * dir.y + dir.z * dir.z)), flies = away / std::max(10.0f, gun->getExitVelocity());
    dir.y += 4.9f * gun->getGravityModifier() * flies * flies;
    const float length = std::sqrt(dir.x * dir.x + dir.y * dir.y + dir.z * dir.z);
    dir.x /= length;
    dir.y /= length;
    dir.z /= length;
    float pitch = 0.0f, yaw = 0.0f;
    mouseControlLookAtDirection(bot, dir, muzzle, pitch, ride->pitchError, yaw, ride->yawError, 0.0043633231f, controls, input, 0.0f, 0.0f, 0.0f);
    ride->pitchError = pitch;
    ride->yawError = yaw;
    const float allowed = std::atan(0.8f / away);
    const bool ready = std::fabs(pitch) < allowed && std::fabs(yaw) < allowed && gun->isReadyToFire() && away > 9.0f;
    input->setInput(static_cast<io::PlayerInputMap>(gun->getWeaponFire()), ready ? 1.0f : 0.0f);
    if (ready && now() - ride->shotAt > 0.5)
    {
        ++ride->shots;
        ride->shotAt = now();
        say(LogBot, "bot %u: fires at what stops the way up, %.0f m away, shot %d", bot->getBotId(), away, ride->shots);
    }
}

bool hasSeat(Bot* bot) { return riders.count(bot->getBotId()) != 0; }
bool answersCalls(Bot* bot) { return crewsServe() && hasSeat(bot); }

// Aircraft have their own rules still (docs/helicopters.md): their crew sits in them, or jumps, by the original's.
static float stillStays(const Ride* ride, float below)
{
    return ride && ride->armour && !ride->noWay && !ride->given && tuning().Crew_stays > 0.0f && !(desk() && desk()->burns(ride->object)) ? std::min(below, tuning().Crew_stays) : below;
}

float bailsOutBelow(unsigned int bot, Information* seat, int side)
{
    Information* const primary = !seat ? 0 : seat->isPrimary() ? seat : infoOf(seat->getPrimaryObject(side));
    if (!primary || primary->isOfType(ITAir) || (lineOf(seat) < 0.0f && lineOf(primary) < 0.0f))
        return -1.0f;
    return stillStays(crewsServe() ? rideOf(bot) : 0, shareOf(bot, seat, primary, seat == primary));
}

bool bailsOut(Bot* bot)
{
    Information* const seat = infoOf(bot->getCurrentEquipment());
    if (!seat || seat->isOfType(ITSoldier))
        return false;
    if (isPosted(bot))                      // the commander is nobody's crew
    {
        Information* const all = seat->isPrimary() ? seat : infoOf(seat->getPrimaryObject(bot->getSide()));
        return all && !(all->isOfType(ITAir) && seat == all);
    }
    const float below = bailsOutBelow(bot->getBotId(), seat, bot->getSide());
    Information* const primary = below < 0.0f ? 0 : seat->isPrimary() ? seat : infoOf(seat->getPrimaryObject(bot->getSide()));
    if (!primary || !primary->getPhysical() || !(healthOf(primary) < below))
        return false;
    if (sayDue(0xBA110000u | bot->getBotId(), 10.0))
        say(LogBot, "bot %u: gets out of %s, it has %.0f %% of its health left, his limit is %.0f %%", bot->getBotId(), primary->getName().c_str(),
            healthOf(primary) * 100.0f, below * 100.0f);
    return true;
}

// Nobody gets out of a type the mod has no setVehicleBehaviour line for Change for, whatever its health: this says so.
void watchesHealth(Bot* bot)
{
    static std::map<unsigned int, double> since;
    const unsigned int id = bot->getBotId();
    Information* const seat = infoOf(bot->getCurrentEquipment());
    const float below = !seat || seat->isOfType(ITSoldier) ? -1.0f : bailsOutBelow(id, seat, bot->getSide());
    Information* const primary = below < 0.0f ? 0 : seat->isPrimary() ? seat : infoOf(seat->getPrimaryObject(bot->getSide()));
    if (!primary || !primary->getPhysical() || !(healthOf(primary) < below))
    {
        if (!since.empty())
            since.erase(id);
        return;
    }
    const double time = now();
    double& first = since.insert(std::make_pair(id, time)).first->second;
    first = std::min(first, time);
    if (time - first > 6.0 && sayDue(0xBA120000u | id, 60.0))
        say(LogBot, "bot %u: still sits in %s with %.0f %% of its health left, his limit is %.0f %%: is there a setVehicleBehaviour line for Change for its type?",
            id, primary->getName().c_str(), healthOf(primary) * 100.0f, below * 100.0f);
}

float boardsAbove(Information* seat, int side)
{
    Information* const primary = seat->isPrimary() ? seat : infoOf(seat->getPrimaryObject(side));
    const bool counts = primary && !primary->isOfType(ITAir);
    return getsInAbove(counts ? lineOf(seat) : -1.0f, counts ? lineOf(primary) : -1.0f, bail());
}

float armourComing(int side, const Vec3& place)
{
    float soonest = -1.0f;
    for (std::map<unsigned int, Ride>::const_iterator it = rides.begin(); crewsServe() && it != rides.end(); ++it)
    {
        const Ride& ride = it->second;
        if (ride.side != side || !ride.armour || !ride.hasGoal || !ride.seats[0].taken || flat(ride.goal, place) > 25.0f)
            continue;
        const float left = ride.mind.phase == RidePost ? 0.0f : ride.mind.phase == RideRoll && !ride.way.empty() ? ride.length - ride.along : -1.0f;
        if (left >= 0.0f && left < 200.0f && (soonest < 0.0f || left / 7.0f < soonest))
            soonest = left / 7.0f;
    }
    return soonest;
}

bool seatTask(BotMain* bot, Task& task)
{
    Ride* const ride = rideOf(bot->getBotId());
    const Seat* const seat = ride ? seatOf(*ride, bot->getBotId()) : 0;
    if (!seat || seat->taken || seat->leaves)
        return false;
    task = Task();
    task.id = -ride->number;                // never one of the squad's
    task.kind = TaskBoard;
    task.place = task.look = ride->at;
    task.object = seat->handle;
    task.since = seat->since;
    task.until = seat->since + 60.0;
    return true;
}

bool boatsNear(const Vec3& at)
{
    for (std::size_t i = 0; i < berths.size(); ++i)
        if (flat(berths[i], at) < tuning().Cross_reach)
            return true;
    return false;
}

bool seatsNear(int side, const Vec3& at, float metres)
{
    const std::vector<Chance> free = unused(side, now());
    for (std::size_t i = 0; i < free.size(); ++i)
        if (!free[i].boat && flat(free[i].primary->getPosition(), at) < metres)
            return true;
    return false;
}

unsigned int wornRide(int side, const Vec3& at, float within)
{
    unsigned int best = 0;
    for (std::map<unsigned int, Ride>::const_iterator it = rides.begin(); it != rides.end(); ++it)
    {
        const Ride& ride = it->second;
        const float away = flat(ride.at, at);
        if (ride.side != side || !ride.mends || away >= within || flat(ride.at, ride.refuge) > 25.0f)
            continue;
        within = away;
        best = ride.object;
    }
    return best;
}

bool wornState(unsigned int object, Vec3& at, float& health)
{
    const std::map<unsigned int, Ride>::const_iterator known = rides.find(object);
    Information* const primary = known == rides.end() || !known->second.mends ? 0 : infoOf(known->second.vehicle);
    if (!primary || primary->getObjectId() != object || !(healthOf(primary) > 0.0f))
        return false;
    at = primary->getPosition();
    health = healthOf(primary);
    return true;
}

// A gun that stands there. With nobody in its field the original finds the seat worth nothing, gets out at the next decision, and back
// in at the one after: on foot it counts what the gun could do.
bool keepsGun(Bot* bot)
{
    struct Sentry
    {
        unsigned int object = kNobody;
        double since = 0.0, asked = 0.0, seen = -1.0;
    };
    static std::map<unsigned int, Sentry> sentries;         // by bot
    Information* const seat = crewsServe() && leads(bot) ? infoOf(bot->getCurrentEquipment()) : 0;
    Information* const whole = !seat || seat->isOfType(ITSoldier) || seat->isPrimary() ? seat : infoOf(seat->getPrimaryObject(bot->getSide()));
    if (!whole || whole->isOfType(ITSoldier) || whole->getMobile() || !seat->hasArmament()
        || !(healthOf(whole) > boardsAbove(whole, bot->getSide())))
        return false;
    const double time = now();
    Sentry& his = sentries[bot->getBotId()];
    if (his.object != whole->getObjectId() || time < his.asked || time - his.asked > 5.0)
    {
        his = Sentry();
        his.object = whole->getObjectId();
        his.since = time;
    }
    his.asked = time;
    if (seesAnEnemy(bot))
        his.seen = time;
    const double unseen = his.seen < 0.0 ? -1.0 : time - his.seen;
    const float fire = bot->getIncommingFire()->empty() || (unseen >= 0.0 && unseen < 2.0) ? 0.0f : 1.0f;      // shot at, and by whom?
    return staysAtGun(time - his.since, unseen, tuning().Fight_gunStay, fire);
}

// Whoever swims past a boat of ours gets in, whether a bot or a player steers it, or nobody: the shore can be far away.
// A seat of it, from the `first` one on, that is free and that no other bot is on his way to. `promised`: nor one that its ride keeps for another.
static bool freeSeat(BotMain* bot, Information* whole, std::size_t first, bool promised, unsigned int& seat, Vec3& at)
{
    const std::vector<unsigned int> seats = seatsOf(whole, bot->getSide());
    const std::map<unsigned int, Ride>::const_iterator ride = promised ? rides.find(whole->getObjectId()) : rides.end();
    for (std::size_t i = first; i < seats.size(); ++i)
    {
        Information* const one = infoOf(seats[i]);
        if (!one || !one->getUnit() || one->getUnit()->isOccupied())
            continue;
        bool meant = false;
        for (std::map<unsigned int, Wish>::const_iterator it = wishes.begin(); it != wishes.end() && !meant; ++it)
            meant = it->first != bot->getBotId() && it->second.first == seats[i] && now() < it->second.second;
        for (std::size_t k = 0; ride != rides.end() && k < ride->second.seats.size() && !meant; ++k)
            meant = ride->second.seats[k].handle == seats[i] && ride->second.seats[k].bot != kNobody && ride->second.seats[k].bot != bot->getBotId();
        if (meant)
            continue;
        seat = seats[i];
        at = whole->getPosition();
        return true;
    }
    return false;
}

bool boatFor(BotMain* bot, unsigned int& seat, Vec3& at)
{
    const int side = bot->getSide();
    const Vec3 his = standsAt(selfOf(bot));
    const std::map<unsigned int, Landing>::const_iterator ashore = landed.find(bot->getBotId());
    if (ashore != landed.end() && justLanded(now() - ashore->second.time, flat(ashore->second.at, his)))
        return false;                       // it has brought him here
    std::vector<unsigned int> handles;
    static_cast<IAIInformationEnvironment*>(AISingletonServer::m_iaiInformationEnvironment)->getAllInformation(handles, side, true, 0, 0);
    float least = 60.0f;
    bool found = false;
    for (std::size_t i = 0; i < handles.size(); ++i)
    {
        Information* const boat = infoOf(handles[i]);
        if (!boat || !boat->isPrimary() || !water::isBoat(boat) || !boat->getUnit() || !boat->getMobile() || !boat->getAIObject() || !boat->getAIObject()->getIsAllowedByBots()
            || !boat->getUnit()->isTeamLocked(side) || isOthers(boat, side, false) || !(healthOf(boat) > 0.3f) || boat->getMobile()->getSpeedMagnitude() > 6.0f)
            continue;
        const float away = flat(boat->getPosition(), his);
        if (away >= least)
            continue;
        if (freeSeat(bot, boat, 1, false, seat, at) || freeSeat(bot, boat, 0, false, seat, at))         // the wheel last
        {
            least = away;
            found = true;
        }
    }
    // The seat he was promised is in a boat on the other shore: he does not swim past this one to it.
    Ride* const ride = found ? rideOf(bot->getBotId()) : 0;
    Seat* const his_ = ride ? seatOf(*ride, bot->getBotId()) : 0;
    if (his_)
    {
        Information* const beside = infoOf(seat);
        const unsigned int whole = !beside ? kNobody : beside->isPrimary() ? beside->getHandle() : beside->getPrimaryObject(side);
        if (his_->taken || whole == ride->vehicle || !takesNearer(least, flat(ride->at, his)))
            return false;                   // to his own
        release(*ride, *his_, "takes the boat beside him in the water", now());
    }
    return found;
}

unsigned int wantedSeat(unsigned int bot)
{
    const std::map<unsigned int, Wish>::const_iterator wish = wishes.find(bot);
    return wish == wishes.end() || now() >= wish->second.second ? kNobody : wish->second.first;
}

bool seatBeside(BotMain* bot, Information* his, unsigned int& seat, Vec3& at)
{
    const int side = bot->getSide();
    Information* whole = his->isOfType(ITSoldier) ? 0 : his->isPrimary() ? his : infoOf(his->getPrimaryObject(side));
    if (!whole)
    {
        float least = 60.0f;
        const std::vector<Chance> free = unused(side, now());
        for (std::size_t i = 0; i < free.size(); ++i)
            if (free[i].seats > 1 && flat(free[i].primary->getPosition(), his->getPosition()) < least)
            {
                least = flat(free[i].primary->getPosition(), his->getPosition());
                whole = free[i].primary;
            }
    }
    if (!whole || flat(whole->getPosition(), standsAt(selfOf(bot))) > 90.0f)
        return false;
    // The wheel is for the leader, who is not in it yet.
    return freeSeat(bot, whole, 1, false, seat, at);
}

unsigned int emptyRide(int side, const Vec3& at, float metres, Vec3& where, int& seats)
{
    if (!crewsServe())
        return kNobody;
    std::vector<unsigned int> handles;
    static_cast<IAIInformationEnvironment*>(AISingletonServer::m_iaiInformationEnvironment)->getAllInformation(handles, side, true, 0, 0);
    Information* best = 0;
    for (std::size_t i = 0; i < handles.size(); ++i)
    {
        Information* const one = infoOf(handles[i]);
        if (!one || !one->isPrimary() || one->isOfType(ITSoldier) || !one->getUnit() || !one->getMobile() || !one->getAIObject()
            || !one->getAIObject()->getIsAllowedByBots() || !one->getUnit()->isTeamLocked(side) || flat(one->getPosition(), at) >= metres || isUpset(one)
            || !(healthOf(one) > 0.3f) || one->getMobile()->getSpeedMagnitude() > 2.0f)
            continue;
        bool taken = false;
        const std::vector<unsigned int> all = seatsOf(one, side);
        for (std::size_t s = 0; s < all.size() && !taken; ++s)
            taken = infoOf(all[s]) && infoOf(all[s])->getUnit() && infoOf(all[s])->getUnit()->isOccupied();
        if (taken || (best && flat(best->getPosition(), at) <= flat(one->getPosition(), at)))
            continue;
        best = one;
        seats = static_cast<int>(all.size());
    }
    if (!best)
        return kNobody;
    where = best->getPosition();
    kept[best->getObjectId()] = now() + 10.0;
    const std::map<unsigned int, Ride>::iterator others = rides.find(best->getObjectId());
    if (others != rides.end())
        end(others->second, "a leader has it for his squad", now());
    return best->getHandle();
}

bool seatIn(BotMain* bot, unsigned int vehicle, unsigned int& seat, Vec3& at)
{
    Information* const whole = infoOf(vehicle);
    if (!whole || isGone(whole) || !freeSeat(bot, whole, 0, true, seat, at))
        return false;
    kept[whole->getObjectId()] = now() + 10.0;
    return true;
}

void freesFrom(BotMain* bot, const char* why)
{
    Ride* const ride = rideOf(bot->getBotId());
    Seat* const seat = ride ? seatOf(*ride, bot->getBotId()) : 0;
    if (seat && !seat->taken)
        release(*ride, *seat, why, now());
}

void missesSeat(BotMain* bot, const char* why)
{
    Ride* const ride = rideOf(bot->getBotId());
    Seat* const seat = ride ? seatOf(*ride, bot->getBotId()) : 0;
    if (!seat || seat->taken)
        return;
    lefts[bot->getBotId()] = Left(objectOf(ride->vehicle), now());
    if (seat->offer.wheel)
        shun(ride->object, now());
    release(*ride, *seat, why, now());
}

} // namespace brain
} // namespace ai
} // namespace hfe
} // namespace dice
