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
