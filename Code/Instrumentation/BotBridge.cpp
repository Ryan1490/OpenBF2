// [CHOSEN, not recovered] Ryan1490/OpenBF2#1. Only linked into the opt-in x64 AI DLL.
#include <windows.h>
namespace obf2diag {
bool wantsBehaviour() noexcept
{
    using Query=bool (*)();
    static auto query=reinterpret_cast<Query>(GetProcAddress(GetModuleHandleW(nullptr),"OpenBF2MonitorWantsBehaviour"));
    static const bool active=query && query();
    return active;
}
void observeBehaviour(int player,int index) noexcept
{
    using Sink=void (*)(int,int);
    static auto sink=reinterpret_cast<Sink>(GetProcAddress(GetModuleHandleW(nullptr),"OpenBF2MonitorBehaviour"));
    if (sink) sink(player,index);
}
}
