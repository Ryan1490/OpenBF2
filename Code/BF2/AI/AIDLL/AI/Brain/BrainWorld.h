#pragma once
// [CHOSEN, not recovered] docs/bot-brain.md: what the brain knows of the world, and how it asks the engine.
//
// An enemy is known here only because a bot of the squad (or one within voice range) saw him, or because his fire
// came close; his place is where he was last seen, not where he is.

#include <vector>

#include "BrainContracts.h"

namespace dice {
namespace hfe {
namespace ai {

class Bot;
class BotMain;
class IAIObject;
class Information;
class SquadCoordinator;

namespace brain {

double now();
Information* selfOf(Bot* bot);
bool isOnFoot(Information* info);           // a soldier, alive, not swimming
bool isFree(BotMain* bot, Information* own);        // the brain may move him
SquadCoordinator* squadOf(Bot* bot);
int squadKey(Bot* bot);                     // the same for all the bots of a squad
bool ledByPlayer(Bot* bot);                 // his squad is led by a human

inline Vec3 above(Vec3 point, float metres)
{
    point.y += metres;
    return point;
}

// Whether nothing a bot cannot see through stands between two points.
bool clearLine(const Vec3& from, const Vec3& to, IAIObject* ignore = 0, IAIObject* alsoIgnore = 0);

// ---- enemies

struct Contact
{
    unsigned int handle = kNobody;          // kNobody = only his fire was noticed
    Vec3 place = {0.0f, 0.0f, 0.0f};        // where he was then
    double time = -1000.0;
    bool soldier = true;
    bool armoured = false;
    bool sure = true;                       // seen, not guessed from his fire
};

const float kEyes = 1.55f, kChest = 1.0f, kFlat = 0.3f;     // metres above the ground
inline Vec3 eyesOf(const Contact& contact) { return above(contact.place, contact.soldier ? kEyes : 2.4f); }
IAIObject* objectOf(const Contact& contact);

void noteSeen(Bot* bot);                    // what he sees goes to his squad
void noteFire(Bot* bot, const Vec3& from);  // rounds came in from there
// The enemies that count for him, the most pressing first.
void contactsOf(Bot* bot, const Vec3& place, std::vector<Contact>& out, double age, float range, std::size_t most);
// Whether he sees this one himself now.
bool seesNow(Bot* bot, unsigned int handle, double within = 1.2);
// The nearest enemy soldier he sees himself; < 0 without one.
float nearestSeen(Bot* bot, const Vec3& place, unsigned int& handle);

void forgetWorld();                         // a new map

// ---- navigation (INavigator for soldiers)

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
    int m_map, m_unit;
};

} // namespace brain
} // namespace ai
} // namespace hfe
} // namespace dice
