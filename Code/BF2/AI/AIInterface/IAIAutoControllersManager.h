// [CHOSEN, not recovered] AIX build: BF2142's IAIAutoControllersManager (AIDLL.dll vtable
// 0x10114630, global 0x101394AC; BF2142.exe reaches it through ds:0xB4BBF4). BF2 1.50 has no
// such interface. The engine registers every seat whose template names an autoController; the
// AI image owns the entries, the templates and the bots. Shared by both images, so keep the
// virtual order: append only.

#ifndef AI_AIINTERFACE_IAIAUTOCONTROLLERSMANAGER_H
#define AI_AIINTERFACE_IAIAUTOCONTROLLERSMANAGER_H

#include <string>

namespace dice {
namespace hfe {
namespace ai {

class IAIAutoControllersManager
{
public:
    virtual ~IAIAutoControllersManager() {}
    // BF2142 +0x8 (0x1004DBA0): (template name, seat). BF2142 passes the seat's
    // IPlayerControlObject and keys its map by object; here the engine passes the seat's object
    // id and keeps the object itself (AutoControllerSeats.cpp), so a destroyed seat is seen as
    // gone instead of dangling.
    virtual void registerAutoController(const std::string& templateName, unsigned int seatId) = 0;
    // [CHOSEN, not recovered] AIX, appended: the seat is forgotten now, as when it is found gone
    // (its bot sleeps with its inputs released, its player goes to the pool). Round restart.
    virtual void unregisterAutoController(unsigned int seatId) = 0;
};

// The simple-singleton name both images use.
inline const char* autoControllersManagerName() { return "IAIAutoControllersManager"; }

} // namespace ai
} // namespace hfe
} // namespace dice

#endif // AI_AIINTERFACE_IAIAUTOCONTROLLERSMANAGER_H
