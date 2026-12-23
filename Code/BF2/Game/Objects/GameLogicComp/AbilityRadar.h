// [CHOSEN, not recovered] Ryan1490/OpenBF2#13. No additions to retail instance layouts.
#pragma once

#include <string>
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
void attach(AbilityGLComp*, AbilityGLCompTemplate*, IObject*);
void detach(AbilityGLComp*);
bool configured(IObject*);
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

bool holdLoop(IObject*, IProjectileSoundComp*, bool predicted);
void replicatedLaunch(IObject*);
constexpr unsigned blockId = 0x52414432; // RAD2, private DataBlockEvent (#14)
struct Block { unsigned char bytes[441]; unsigned size = 0; };
bool outgoing(int player, Block&);
void confirm(int player, const unsigned char*, unsigned size);
bool receive(const unsigned char*, unsigned size, Block& reply);
void resetView();
}
}}}
