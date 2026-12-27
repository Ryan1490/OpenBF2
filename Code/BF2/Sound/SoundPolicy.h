// [CHOSEN, not recovered] Ryan1490/OpenBF2#15, #16, #21.
// Effective client policy shared by the game facade, radio and menu.
#ifndef BF2_SOUND_POLICY_H
#define BF2_SOUND_POLICY_H
namespace dice { namespace hfe { namespace soundpolicy {

struct Session {
    int request = -1; // -1 until Sound.con gives its own switch
    bool active = false;
    unsigned revision = 0;

    // Support the older Sound.con declaration alone. A zero in the
    // function book always wins, even over that file.
    bool update(bool declared, bool on, bool guest, bool welcome, bool newLevel = false) {
        const bool wanted = declared ? on && request != 0 : request == 1;
        const bool enabled = wanted && (!guest || welcome);
        if (!newLevel && enabled == active && revision) return false;
        active = enabled;
        ++revision;
        return true;
    }
};
inline Session& session() { static Session s; return s; }

} } }
#endif
