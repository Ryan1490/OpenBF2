// [CHOSEN, not recovered] Caller stacks for the "[guard]" report lines (AIGuardLog.h).
// Kept out of the header so windows.h stays out of the AI translation units.

#include "AIGuardLog.h"

#if defined(_WIN32)
#include <windows.h>
#include <dbghelp.h>
#if defined(_MSC_VER)
#pragma comment(lib, "dbghelp.lib")
#endif
#endif

namespace dice {
namespace hfe {
namespace ai {
namespace guardlog {

std::string callers()
{
#if defined(_WIN32)
    static bool symbols = false;
    if (!symbols)
    {
        symbols = true;
        SymSetOptions(SymGetOptions() | SYMOPT_UNDNAME | SYMOPT_DEFERRED_LOADS);
        SymInitialize(GetCurrentProcess(), 0, TRUE);   // fails harmlessly when the crash handler did it
    }
    void* frames[6] = {};
    const USHORT n = CaptureStackBackTrace(2, 6, frames, 0);
    std::string out;
    char buffer[sizeof(SYMBOL_INFO) + 256];
    for (USHORT i = 0; i < n && i < 4; ++i)
    {
        const DWORD64 address = reinterpret_cast<DWORD64>(frames[i]);
        SYMBOL_INFO* const symbol = reinterpret_cast<SYMBOL_INFO*>(buffer);
        std::memset(buffer, 0, sizeof(buffer));
        symbol->SizeOfStruct = sizeof(SYMBOL_INFO);
        symbol->MaxNameLen = 255;
        DWORD64 displacement = 0;
        char line[320];
        if (SymFromAddr(GetCurrentProcess(), address, &displacement, symbol))
            std::snprintf(line, sizeof(line), "%s+0x%llx", symbol->Name, static_cast<unsigned long long>(displacement));
        else
        {
            HMODULE module = 0;
            char name[MAX_PATH] = "?";
            if (GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                                   reinterpret_cast<LPCSTR>(frames[i]), &module))
                GetModuleFileNameA(module, name, MAX_PATH);
            const char* const base = std::strrchr(name, '\\');
            std::snprintf(line, sizeof(line), "%s+0x%llx", base ? base + 1 : name,
                          static_cast<unsigned long long>(address - reinterpret_cast<DWORD64>(module)));
        }
        out += (out.empty() ? "" : " < ") + std::string(line);
    }
    return out;
#else
    return std::string();
#endif
}

} // namespace guardlog
} // namespace ai
} // namespace hfe
} // namespace dice
