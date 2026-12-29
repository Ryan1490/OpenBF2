// [CHOSEN, not recovered] docs/retail-fixes.md, "An animation is asked for the frames that it has". No engine: Code/Tests/animation_frames_inside.cpp.
#ifndef ANIMATION_BONEANIMATION_FRAMESINSIDE_H
#define ANIMATION_BONEANIMATION_FRAMESINSIDE_H

namespace dice {
namespace anim {

// The two frames between which an animation is, and how far it is from the first to the second one. What it has stays as it is; a frame before the first one or behind the last one is that one.
inline void keepFramesInside(int frameCount, int& frameA, float& fraction, int& frameB)
{
    const int last = frameCount > 0 ? frameCount - 1 : 0;
    frameA = frameA < 0 ? 0 : frameA > last ? last : frameA;
    frameB = frameB < 0 ? 0 : frameB > last ? last : frameB;
    if (!(fraction >= 0.0f && fraction <= 1.0f))        // of a time that is no number
        fraction = 0.0f;
}

} // namespace anim
} // namespace dice

#endif // ANIMATION_BONEANIMATION_FRAMESINSIDE_H
