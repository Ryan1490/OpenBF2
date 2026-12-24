// [CHOSEN, not recovered] The parameters of a Ra shader, written straight into the constants of its pass.
//
// Retail gives each parameter to the D3DX effect, once per draw, and the pre-draw commit finds out where it goes. The Direct3D 11/12 layer can say that once
// (Platform/Gfx11/DirectPass.h). From then on the numbers of a draw are copied from the parameter blocks of its entry to their places by one flat list, and
// the effect is only asked for what depends on it: a state it computes, a preshader, a type it converts. With Direct3D 9 nothing here runs.
//
// The idea of a list per technique is that of AndreasLauvhjell/OpenBF2CE (RendDX9/Ra/RaDirect.cpp, GPL-3.0), which writes to the registers of Direct3D 9.

#ifndef BF2_RENDDX9_RA_RADIRECT_H
#define BF2_RENDDX9_RA_RADIRECT_H

namespace dice {
namespace hfe {
namespace dx9rend {

struct RenderQueueEntry;

namespace Ra {

class RaShader;

// What a parameter holder keeps behind its binder table, and with which setter of the effect that table gives it.
enum RaHolderKind
{
    RaHolderOther,              // left to the effect
    RaHolderIsVec4, RaHolderIsFloatSplat, RaHolderIsFloat, RaHolderIsVec3, RaHolderIsVec2, RaHolderIsInt, RaHolderIsBool,
    RaHolderIsMat4, RaHolderIsMat4Array, RaHolderIsVec4Array, RaHolderIsMatrixPointers, RaHolderIsBytes, RaHolderIsLightPointer,
    RaHolderIsTexture, RaHolderIsEngineTexture
};
RaHolderKind raHolderKind(const void* table);               // RaShader.cpp, for the tables of that file
RaHolderKind raConstantsHolderKind(const void* table);      // RenderQueues.cpp, for those of the process-wide block

struct RaDirect;

// After BeginPass: the lists of the open pass, or null when its parameters go through the effect.
RaDirect* raDirectOpen(RaShader* shader);
// The template or the instance parameters of `entry`, in place of RaShader::applyParameterSet.
void raDirectApply(RaDirect* direct, RaShader* shader, RenderQueueEntry* entry, bool instance);
// The pre-draw apply of a draw, and before it the render states that are a parameter: the effect sends them there, after the queue's own (transparentPass).
void raDirectPreDraw(RaDirect* direct, RaShader* shader, RenderQueueEntry* entry);

} // namespace Ra
} // namespace dx9rend
} // namespace hfe
} // namespace dice

#endif // BF2_RENDDX9_RA_RADIRECT_H
