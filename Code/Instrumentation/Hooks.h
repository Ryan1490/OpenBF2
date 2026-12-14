// [CHOSEN, not recovered] https://github.com/Ryan1490/OpenBF2/issues/1
#pragma once
#ifdef OPENBF2_INSTRUMENTATION
namespace obf2diag {
void emit(unsigned kind, float value = 0, unsigned flags = 0) noexcept;
}
#define OBF2_FRAME(ok) do { if (ok) ::obf2diag::emit(1); } while (0)
#define OBF2_HEALTH(h,b,k) ::obf2diag::emit(2,h,unsigned(b) | (unsigned(k)<<1))
#define OBF2_HIT(s) ::obf2diag::emit(3,0,unsigned(s))
#define OBF2_SPAWN() ::obf2diag::emit(4)
#define OBF2_DEATH() ::obf2diag::emit(5)
#else
#define OBF2_FRAME(ok) ((void)0)
#define OBF2_HEALTH(h,b,k) ((void)0)
#define OBF2_HIT(s) ((void)0)
#define OBF2_SPAWN() ((void)0)
#define OBF2_DEATH() ((void)0)
#endif
