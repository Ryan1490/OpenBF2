#pragma once
// [CHOSEN, not recovered] Ryan1490/OpenBF2#19. Local camera selection only.
namespace dice { namespace anim {
class IAnimationSystem;
struct ViewPosture {
    // Don't consume a real stance change still pending in the outgoing view.
    static bool adopt(unsigned visible, unsigned pose, unsigned& hidden) {
        if (pose!=visible || pose>2 || hidden>2 || hidden==pose ||
            (pose!=2 && hidden!=2)) return false;
        hidden=pose;
        return true;
    }
    // [CHOSEN, not recovered] #19. One real update of the newly
    // selected rig only. No animation clock or event is advanced here.
    struct Entry {
        const void* owner=nullptr;
        unsigned stance=0;
        void arm(const void* system,int mode,unsigned visible,unsigned pose) {
            owner=mode==1 && visible==pose && pose<=2 ? system : nullptr;
            stance=pose;
        }
        void forget(const void* system) {
            if (owner==system) owner=nullptr;
        }
        bool take(const void* system,unsigned pose) {
            if (!owner || owner!=system) return false;
            owner=nullptr;
            return stance==pose;
        }
    };
    static bool enabled();
    static bool requested();
    static void select(IAnimationSystem* source, IAnimationSystem* target,
                       unsigned pose, int mode, bool weapon);
};
}}
