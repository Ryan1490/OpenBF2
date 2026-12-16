// [CHOSEN, not recovered] AIX build: BF2142's autoController manager (AIDLL.dll vtable
// 0x10114630). See AutoControllersManager.cpp and docs in the AIX workshop (openbf2.md).

#ifndef AI_AIDLL_MAIN_AUTOCONTROLLERSMANAGER_H
#define AI_AIDLL_MAIN_AUTOCONTROLLERSMANAGER_H

#include "../../../AIInterface/IAIAutoControllersManager.h"

#include <map>
#include <vector>
#include <string>

namespace dice {
namespace hfe {
namespace world { struct AutoControllerTemplate; }
namespace ai {

class AIMain;
class Bot;

class AutoControllersManager : public IAIAutoControllersManager
{
public:
    explicit AutoControllersManager(AIMain* main);
    virtual ~AutoControllersManager();

    virtual void registerAutoController(const std::string& templateName, unsigned int seatId);
    virtual void unregisterAutoController(unsigned int seatId);   // [CHOSEN] AIX round restart

    // BF2142 0x1004D8E0 for every entry, once per AI tick.
    void update();
    // aiSettings.setMaxNAutoControllers (BF2142 AISettings +0x2B4).
    static void setMaxNAutoControllers(int n);
    // [CHOSEN, not recovered] AIX: AIMain::reset deletes every bot (level end); the entries and the
    // pool hold bot ids and must go with them.
    void clear();

private:
    struct Entry
    {
        std::string templateName;
        int  playerId;       // -1 until the seat-only player exists
        bool seated;         // the player sits in the seat
        int  side;           // the side the bot fights for, 0 while waiting for a team
        int  waitLogged;     // [CHOSEN] AIX diagnostics: last waiting reason logged (0 none)
        Entry() : playerId(-1), seated(false), side(0), waitLogged(0) {}
    };

    bool activate(unsigned int seatId, Entry& entry);
    void log(const char* format, ...);

    AIMain* m_main;
    std::map<unsigned int, Entry> m_entries;   // by seat object id
    // [CHOSEN, not recovered] AIX: players (and their sleeping bots) of destroyed seats, reused by
    // the next seat instead of a new player each respawn.
    std::vector<int> m_free;
    int m_count;                               // players created (BF2142 PlayerManager +0xC4)
    static int s_max;
};

} // namespace ai
} // namespace hfe
} // namespace dice

#endif
