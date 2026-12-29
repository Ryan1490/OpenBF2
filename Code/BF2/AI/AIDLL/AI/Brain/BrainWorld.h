#pragma once
// [CHOSEN, not recovered] docs/bot-brain.md: what the brain knows of the world, and how it asks the engine.
//
// An enemy is known here only because a bot of the squad (or one within voice range) saw him, or because his fire
// came close; his place is where he was last seen, not where he is.

#include <vector>

#include "BrainContracts.h"
#include "MeshNavigator.h"

namespace dice {
namespace hfe {
namespace ai {

class Bot;
class BotMain;
class IAIObject;
class Information;
class IPIMobile;
class SquadCoordinator;

namespace brain {

double now();
Information* selfOf(Bot* bot);
bool isOnFoot(Information* info);           // a soldier, alive, not swimming
bool swims(Information* info);
bool isWet(const Vec3& at, float deep);     // one stands deeper than that in water there
const float kWades = 0.6f;                  // and deeper than that nobody stays
bool isLand(const Vec3& at);                // the ground there is out of the water, whatever lies on it or over it
bool isFree(BotMain* bot, Information* own);        // the brain may move him
SquadCoordinator* squadOf(Bot* bot);
int squadKey(Bot* bot);                     // the same for all the bots of a squad
bool ledByPlayer(Bot* bot);                 // his squad is led by a human, who has not been gone for long

inline Vec3 above(Vec3 point, float metres)
{
    point.y += metres;
    return point;
}

// What the engine calls a soldier's position is 1 m above the ground, whatever his posture (measured). The brain
// counts every height from the ground.
const float kOrigin = 1.0f;
Vec3 standsAt(Information* info);           // on the ground

// Metres above the ground: the eyes, standing, crouched and lying (measured 1.47, 0.96 and 0.37); the top of the
// head, which has to be behind something for him to be hidden; the gun of a vehicle.
const float kEyes = 1.47f, kKneeEyes = 0.96f, kFlatEyes = 0.37f;
const float kHead = 1.65f, kKneeHead = 1.12f, kFlatHead = 0.5f;
const float kTurret = 2.3f;

// Whether nothing a bot cannot see through stands between two points.
bool clearLine(const Vec3& from, const Vec3& to, IAIObject* ignore = 0, IAIObject* alsoIgnore = 0);
bool isShelter(const Vec3& at);             // in a house: a roof, and walls on five sides of eight

// ---- enemies

struct Contact
{
    unsigned int handle = kNobody;          // kNobody = only his fire was noticed
    Vec3 place = {0.0f, 0.0f, 0.0f};        // where he was then, on the ground
    double time = -1000.0;
    bool soldier = true;
    bool armoured = false;                  // a tank or an armoured carrier with a gun: rifles do nothing to it
    bool sure = true;                       // seen, not guessed from his fire
    bool fell = false;                      // he was killed there
};

inline Vec3 eyesOf(const Contact& contact) { return above(contact.place, contact.soldier ? kEyes : kTurret); }
IAIObject* objectOf(const Contact& contact);
// What any squad of that side knows, each enemy once; and what the commander tells a squad (squadKey): there is somebody.
void teamContacts(int side, double age, std::vector<Contact>& out);
void tellSquad(int key, const Vec3& at, bool soldier);
// He has looked there, and nobody is: what his side knew from before `before` is forgotten.
void nobodyThere(Bot* bot, const Vec3& place, float within, double before);

void noteSeen(Bot* bot);                    // what he sees goes to his squad
void noteFire(Bot* bot, const Vec3& from, bool heard = true);  // rounds came in from there; not heard: no shot was to be heard
// The enemies that count for him, the most pressing first.
void contactsOf(Bot* bot, const Vec3& place, std::vector<Contact>& out, double age, float range, std::size_t most);
// Whether the gun of a vehicle points his way, as anyone who sees it can tell; true when it cannot be told.
bool aimsAt(Information* vehicle, const Vec3& at, float degrees);
// Dead, down or blown up. What a side knows of an enemy stays as it was when someone last looked at him: a wreck would be
// feared, shot at and mined for as long as it lies there. And when it goes, its weapons go before the record of them.
bool isGone(Information* info);
// The strength of the best weapon he could use now against a strength type (1 light, 2 heavy); charges left out.
float answerTo(Information* own, int strengthType);
float reachOfAnswer(Information* own, int strengthType);       // how far the strongest of them goes, metres
bool gunPoints(Information* vehicle, Vec2& way);        // where its first gun points; false: it has none
// Whether he sees this one himself now.
bool seesNow(Bot* bot, unsigned int handle, double within = 1.2);
// The nearest enemy soldier he sees himself; < 0 without one.
float nearestSeen(Bot* bot, const Vec3& place, unsigned int& handle);
bool seesAnEnemy(Bot* bot);                 // now: a soldier, or something with somebody in it

void forgetWorld();                         // a new map
// A search nobody asks for any more (he died, he got into a vehicle) would keep one of the few that all bots share, and
// a bridge that falls is not taken off the mesh before every search has ended.
void tidyWorld();

// ---- navigation (INavigator for soldiers): over the shipped mesh, or over the engine's own when there is one (docs/navmesh.md)

class FootNavigator : public INavigator
{
public:
    explicit FootNavigator(Information* own);
    virtual bool route(int who, const Vec3& from, const Vec3& to, std::vector<Vec3>& way, bool& failed);
    virtual bool straight(const Vec3& from, const Vec3& to, Vec3& end);
    virtual bool stands(const Vec3& at);
    virtual bool reaches(const Vec3& from, const Vec3& to);
    virtual bool settle(const Vec3& from, Vec3& at);
    virtual float ground(float x, float z, float near);

private:
    bool locate(const Vec3& at, unsigned int& polygon, unsigned int& island, Vec3& on);

    IPIMobile* m_mobile;
    int m_map, m_unit;
    bool m_ours;
    MeshNavigator m_mesh;
};

// Metres to a place; with the engine's own mesh also those up or down to another floor.
float metresTo(const Vec3& a, const Vec3& b);

} // namespace brain
} // namespace ai
} // namespace hfe
} // namespace dice
