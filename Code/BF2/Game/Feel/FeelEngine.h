// [CHOSEN, not recovered] docs/stun.md, docs/suppression.md. A bomb that stuns, a hit, a soldier who lies there and rounds that pass close.
// Stunned: a server and the player himself come to it by the same rule, so that nothing is sent. The server has it for who can run and for the bots, his own game for his eyes and his ears.
// Pressed: the server keeps the meter of each player and tells it to him alone; bots go by the same numbers through their own fear (AI/AIDLL/AI/Brain).
#ifndef GAME_FEEL_FEELENGINE_H
#define GAME_FEEL_FEELENGINE_H

#include "../../Core/BuildConfig.h"
#include "../../Math/Vec3.h"

namespace dice {
namespace hfe {
namespace openbf2_channel { struct SuppressionMessage; }
namespace world { class IObject; class IPlayer; }

namespace feel {

struct Presses;

bool exposed(world::IPlayer& player);           // on foot, on a ladder, under a parachute, or in a seat without a roof

// ---- both sides
// A vehicle bursts twice, when it becomes a wreck and when the wreck is gone, and the game names the same object both times. Who lets the wreck burst holds one of these meanwhile.
class WreckBursts
{
public:
    explicit WreckBursts(world::IObject* object);   // a round is no wreck: nothing is said of it
    ~WreckBursts();
    WreckBursts(const WreckBursts&) = delete;
    WreckBursts& operator=(const WreckBursts&) = delete;

private:
    const world::IObject* const m_before;
};
bool burstsAsWreck(const world::IObject* source);

bool mayRun(world::IPlayer& player);            // not while a bomb that says so has stunned him

// ---- server
bool friendlyBlasts();                          // sv.soldierSplashFriendlyFire
bool wholeBlur();                               // openbf2.sv.feel.wholeBlur: no player makes the blur of the screen less for himself
void setWholeBlur(bool on);
void serverBlast(const Vec3& at, float radius, world::IObject* source, world::IPlayer* shooter);
void serverLaunch(world::IObject& round, world::IPlayer* shooter);          // where it stands now
void serverStep(world::IObject& round);
void serverStrikes(world::IObject& round, const Vec3& at);
void serverGone(const world::IObject& round);
void serverTick(float seconds);
void serverReset();
const Presses* pressesBots(world::IObject* round);                          // null: they go by the weapon, as without a mod that says something about it

#if !DEDICATED
// ---- the player of this computer
bool stuns(const Vec3& at, world::IObject* source, world::IPlayer* shooter);    // false: it has no component, or nothing of this counts here, and the original goes on
void hitFrom(world::IPlayer& player, float angle);                              // as Player::getHitFromDirection has it
bool ownDown(world::IPlayer& player);                                           // who lies there has sounds of his own: those of the original stay out
void pressed(const openbf2_channel::SuppressionMessage& message);

struct Moves { float roll = 0.0f, side = 0.0f, rise = 0.0f; };                  // degrees, of the view
Moves frame(world::IPlayer& player, bool looksOut, float seconds);              // once a picture; before the view is turned
void  silence();                                                                // the level ends, he has died, or there is no picture of the game

int  ringing();                                 // of the player, 0 to 100: how loud what rings in his ears is
void setRinging(int percent);
int  blur();                                    // 0 to 100: how much of what goes over the whole screen
void setBlur(int percent);

void attemptStun(const char* source, float distance);   // null: a bomb of its own (openbf2.feel.tryStun)
void attemptHit(const char* source, float lost, float side);
void attemptPressed(const char* source, float level);
#endif

} // namespace feel
} // namespace hfe
} // namespace dice

#endif // GAME_FEEL_FEELENGINE_H
