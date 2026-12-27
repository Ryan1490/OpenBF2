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
    static bool enabled();
    static bool requested();
    static void select(IAnimationSystem* source, IAnimationSystem* target,
                       unsigned pose, int mode, bool weapon);
};
}}
