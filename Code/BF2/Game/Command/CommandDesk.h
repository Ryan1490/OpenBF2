#pragma once
// [CHOSEN, not recovered] docs/bot-commander.md: what the commander of the AI asks the server for, and what the server has
// for him. The desk is in the game (CommandServer.cpp), its user in aidll (Brain/CommanderBrain.cpp); IBFCommander::desk().
//
// The server alone judges: whether a side has an asset now and why not, who may order whom, who holds the post. Under
// commanderSystem Legacy nobody asks, and nothing here does anything.

#include <string>
#include <vector>

#include "AssetBook.h"
#include "CommandLink.h"
#include "../../Math/Vec3.h"

namespace dice {
namespace hfe {
namespace command {

// What stands on the map for a commander: his guns, his satellite trailer, his UAV trailer.
struct Installation
{
    int post = PostGuns, side = 0;
    unsigned int object = 0;                // the same for the whole life of the level
    Vec3 at = {0.0f, 0.0f, 0.0f};
    float health = 1.0f;                    // 0..1
    bool destroyed = false;
};

// An enemy as the drone or the scan of a side shows him at this moment, to those who may see it. The one place where
// that is read: a radar that measures may take the place of the original's circle here (docs/openbf2 radar).
struct Sighting
{
    int player = -1;
    Vec3 at = {0.0f, 0.0f, 0.0f};
    bool soldier = true;
    bool wide = false;                      // from the scan: only the commander sees it
};

// A missile has just found one of a side: what he hears in there anyway. squad: 0 for none.
struct Threat { int squad = 0; Vec3 at = {0.0f, 0.0f, 0.0f}; float speed = 0.0f; double time = 0.0; };

// A vehicle that can fall for a side (DropVehicles.h).
struct Ride
{
    std::string vehicle, kind;              // kind: "tank", "apc", "jeep", ... of mapinfo::kindOf; empty: none of those
    bool ready = false;
    int  remain = -1;                       // how many there still are in this round, this one with them; -1: no end
};

// What a member of a squad has pointed at. kind 1: danger.
struct Pointed { int team = 0, squad = 0; Vec3 at = {0.0f, 0.0f, 0.0f}; int kind = 0; };

// What a drop of a mod brings.
enum DropKind { DropOther, DropSupplies, DropRide, DropWeapon };

// The orders that lie with a squad on the server, whoever gave them.
struct SquadOrders
{
    bool byCommander = false, byLeader = false;
    bool commanderTaken = false;            // the leader has said yes to it
    int commanderOrder = 0, leaderOrder = 0;        // SquadOrder::orderId
    Vec3 commanderPlace = {0.0f, 0.0f, 0.0f}, leaderPlace = {0.0f, 0.0f, 0.0f};
};

// What a player asked for, after the server has checked that he may.
struct PlayerOrder
{
    int player = -1;                        // -1: the console
    int team = 0, squad = 0;                // his squad, or the one the order is for
    bool commands = false;                  // as the commander, else as the leader of `squad`
    Order order;
    const char* refused = 0;                // why, when the server has already said no: for the log
};

// What goes out to the players of a side; each gets the part that is his business.
struct TeamState
{
    int assist = 2;
    std::vector<SquadState> squads;
    std::vector<BotState> bots;
    std::vector<AdviceState> advice;
    std::vector<RepairState> repairs;
};

class IDesk
{
public:
    virtual ~IDesk() {}
    // Once a frame while commanderSystem is Advanced; false: it no longer is.
    virtual void serve(bool on) = 0;

    // What there is: the five of the game, then those of the mod (docs/command-assets.md). Their place there is the number of an asset.
    virtual const std::vector<AssetSheet>& assets() = 0;
    virtual void assetOf(int team, int asset, AssetAnswer& answer) = 0;
    // 0 when it is on its way, else why not. No message to the server: the original's is refused without a sender. `notches`: of its dials. `squad`: it goes along
    // with that one, if it can (AssetSheet::follow); 0: it stays there. `way`: it flies along that one, if it can (canRoute), and the first of its places is `at`.
    // `pick`: of the vehicles that can fall, that one; empty: the first one that is ready.
    virtual const char* useAsset(int team, int asset, const Vec3& at, const std::vector<int>& notches = std::vector<int>(), int squad = 0, int heading = -1,
                                 const std::vector<route::Place>& way = std::vector<route::Place>(), const std::string& pick = std::string()) = 0;
    virtual void rides(int team, std::vector<Ride>& all) = 0;               // what can fall for that side, in the order of the map
    virtual std::string wishOf(int team, int squad) = 0;                    // which one that squad would like to have; empty: it has not said it
    virtual std::vector<int> setOf(int /*team*/, int /*squad*/, int /*asset*/) { return std::vector<int>(); }              // its dials, as that squad would like to have it; empty: it has not said it
    // A bot who leads asks the player who commands, as a player's squad does: it stands on his map until he answers. For what the game has a request for. false: not now.
    virtual bool asks(int /*team*/, int /*squad*/, int /*asset*/, const Vec3& /*at*/) { return false; }
    virtual void installations(std::vector<Installation>& all) = 0;
    virtual void sightings(int team, std::vector<Sighting>& all) = 0;
    virtual float scanSeconds() = 0;        // that a contact of the scan stays on the commander's map
    virtual int  dropKind(int team, int asset) = 0;         // enum DropKind
    virtual int  landingFor(int team, int squad) = 0;       // the spawn group where that squad comes out of the sky now (Landings.h); 0: there is none
    virtual bool shipReaches(int team, int asset, Vec3& over, float& metres) = 0;          // that one flies, and shoots where useAsset() says next (Ships.h); how far out
    virtual void threats(int team, std::vector<Threat>& all) = 0;           // of the last seconds
    virtual bool isJammed(int team) = 0;    // their enemy jams, and they have had the time to find out

    virtual int commanderOf(int team) = 0;  // a player's number, -1 for none
    virtual bool isElecting(int team) = 0;  // a player has applied, and nobody has the post yet
    virtual bool takePost(int team, int player) = 0;
    virtual void leavePost(int team) = 0;
    virtual bool holds(int /*team*/, int /*asset*/) { return false; }           // the player at the post sets it or aims with it at this moment
    virtual float quietFor(int team) = 0;   // seconds since the player at the post last did something

    virtual void ordersOf(int team, int squad, SquadOrders& orders) = 0;
    virtual void clearCommanderOrder(int team, int squad) = 0;
    virtual void clearLeaderOrder(int team, int squad) = 0;
    virtual bool nextOrder(PlayerOrder& order) = 0;
    virtual bool nextPoint(Pointed& pointed) = 0;
    // A line as a client would send it. The console has -1 for `player` and is believed: `team` is the side it speaks for.
    virtual const char* order(int player, int team, const std::string& line) = 0;
    virtual void refuse(int player, const char* what, const char* why) = 0;
    virtual void answered(int team, int squad, int asset) = 0;      // the squad's request for it is off everybody's map
    virtual bool isWanted(int /*team*/, int /*squad*/, int /*asset*/) { return true; }      // that request still stands: the player at the post has not turned it down
    virtual int squadOf(int player) = 0;    // 0 for none
    virtual bool isKept(int player) = 0;    // his leader wants this bot to stay

    virtual void publish(int team, const TeamState& state) = 0;
    virtual float roundLeft() = 0;          // seconds, 0 without a limit
    virtual bool burns(unsigned int object) = 0;            // that vehicle loses what is left of its health by itself (ObjectTemplate.armor.criticalDamage)
};

} // namespace command
} // namespace hfe
} // namespace dice
