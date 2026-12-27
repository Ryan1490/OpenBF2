#pragma once
// [CHOSEN, not recovered] Ryan1490/OpenBF2#19. One local model-space
// skeleton. Two bind poses and FOVs still require two skinning palettes.
#include "UnifiedArms.h"

namespace dice { namespace hfe { namespace unified {
struct FullPose {
    // First 70 retain the weapon author's numbering. Share the thirty
    // arm joints, preserve the extra 3P wrist roll and all 1P fingers.
    Mat4 joints[120];
    Mat4 bodySkin[80];
    int diagnostic=0;
    float distance=0;

    static bool requested() {
        static const char* const flag=std::getenv("BF2_ANIM_FULLBODY");
        static const bool on=flag && !std::strcmp(flag,"1");
        return on;
    }
    static int bodySlot(int bone) {
        if (bone<14) return 70+bone;
        if (bone==19) return 84;
        return bone<45 ? armSlot(bone) : bone+40;
    }
    static int parentSlot(int slot) {
        if (slot==70) return -1;
        if (slot>=70) {
            const int bone=slot<84 ? slot-70 : slot==84 ? 19 : slot-40;
            return bodySlot(geom::body::parent(bone));
        }
        if (slot==1) return bodySlot(13);
        if (!slot || slot>=54 || slot==28) return 1;
        if (slot==7) return bodySlot(19);
        return slot<28 ? armParent(slot) : armParent(slot-26)+26;
    }
    template<class Bone>
    static bool compatibleWith(const Bone* arms,int na,const Bone* body,int nb) {
        if (!matches(arms,na,body,nb)) return false;
        for (int i=54;i<70;++i) if (arms[i].m_parentIndex!=1) return false;
        return true;
    }

    // Only publish on success. A gesture overrides a single chain of the
    // common pose. Both skins see this snapshot even if native IK advances.
    bool compose(Mat4* body,const Mat4* live,const Mat4* ref,const SupportPose* gesture) {
        if (!body || !live || !ref || body==live || body==ref) return false;
        std::memcpy(joints,live,70*sizeof(Mat4));
        if (gesture) std::memcpy(joints+2,gesture->bones,sizeof(gesture->bones));
        diagnostic=0;
        distance=0;
        for (int i=0;i<70;++i) {
            if (rigid(joints[i])) continue;
            diagnostic=i+1;
            distance=length(pos(joints[i]));
            // mesh1..16 are opaque controls. Mod authors can move a hidden
            // piece out of view. Never use these as IK inputs or modify them.
            if (i<54) return false;
            for (float x:joints[i].m) if (!(std::fabs(x)<65536.f)) return false;
        }
        for (int i=0;i<80;++i) if ((i<14 || i>44) && !rigid(body[i])) {
            diagnostic=-1-i;
            distance=length(pos(body[i]));
            return false;
        }
        // join projects the common joints into the body's bind axes. It
        // also derives the attached equipment from the new firing hand.
        if (!join(body,joints,ref,nullptr)) return false;
        for (int i=0;i<80;++i) {
            const int slot=bodySlot(i);
            if (slot>=70) joints[slot]=body[i];
            // Only the thirty shared bones need the alternate bind axes.
            bodySkin[i]=slot<70 ? body[i] : joints[slot];
        }
        return true;
    }
};
}}}
