// [CHOSEN, not recovered] Ryan1490/OpenBF2#1. Only called on the HUD thread.
#pragma once
#ifdef OPENBF2_INSTRUMENTATION
#include <map>
#include <string>
namespace obf2diag {
void watchHud(const void* owner, const std::map<std::string,int>& names,
              const std::map<int,bool*>& booleans, const std::map<int,int*>& integers,
              const std::map<int,float*>& floats, float (*bearing)(void*), void* player) noexcept;
void forgetHud(const void* owner) noexcept;
}
#endif
