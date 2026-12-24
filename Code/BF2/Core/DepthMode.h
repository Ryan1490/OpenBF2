// [CHOSEN, not recovered] The depth of the world, reversed: docs/direct3d-12.md, "Depth". Direct3D 11 and 12 only.
// Taken from BF2CE (Andreas Lauvhjell, f218fb06e, GPL-3.0) and changed.
//
// Direct3D 9 keeps a depth of 0 at the eye and 1 far away in whole numbers of 24 bits: from some hundred metres on two surfaces a hand apart get the same
// one and flicker. Reversed, in 32 bits of floating point, the numbers are as fine a kilometre away as at the muzzle. The projection is made that way
// (RenderView), for the small numbers must never have been large ones. Everything else goes on giving the depths of Direct3D 9, and the layer turns them
// round: what is cleared and compared, the bias, the range of the viewport, the z of a corner given on the screen, the depth a pixel shader writes. What
// reads the depth buffer finds it reversed. Shadow maps are not: they have a format of their own.
#ifndef BF2_CORE_DEPTHMODE_H
#define BF2_CORE_DEPTHMODE_H

#include <atomic>

namespace bf2depth {

inline std::atomic<bool>& reversedFlag() { static std::atomic<bool> flag{ false }; return flag; }
/// Set once, before there is any surface or projection.
inline void setReversed(bool on) { reversedFlag().store(on, std::memory_order_relaxed); }
inline bool reversed() { return reversedFlag().load(std::memory_order_relaxed); }

inline std::atomic<bool>& biasFlag() { static std::atomic<bool> flag{ false }; return flag; }
/// The shaders of the mod write a depth of their own with Direct3D 9, which no bias moves. Reversed they write none (ShaderManager.cpp), and its roads and
/// marks must not start to come forward.
inline void setBiasMeansNothing(bool on) { biasFlag().store(on, std::memory_order_relaxed); }
inline bool biasMeansNothing() { return biasFlag().load(std::memory_order_relaxed); }

} // namespace bf2depth

#endif // BF2_CORE_DEPTHMODE_H
