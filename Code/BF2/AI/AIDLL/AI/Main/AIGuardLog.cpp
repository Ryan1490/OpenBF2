// [CHOSEN, not recovered] The "[guard]" report line and its caller stack (AIGuardLog.h).
// Kept out of the header so windows.h stays out of the AI translation units.

#include "AIGuardLog.h"

#include "../../../../Math/Vec3.h"

#if defined(_WIN32)
#include <windows.h>
#include <dbghelp.h>
#if defined(_MSC_VER)
#pragma comment(lib, "dbghelp.lib")
#endif
#endif

// Both functions below must keep their own stack frames: callers() skips them by count.
#if defined(_MSC_VER)
#define BF2_GUARD_NOINLINE __declspec(noinline)
#else
#define BF2_GUARD_NOINLINE
#endif

namespace dice {
namespace hfe {
namespace ai {
namespace guardlog {
namespace {

// Up to 8 return addresses above the guard function.
BF2_GUARD_NOINLINE std::string callers()
{
#if defined(_WIN32)
    static bool symbols = false;
    if (!symbols)
    {
        symbols = true;
        SymSetOptions(SymGetOptions() | SYMOPT_UNDNAME | SYMOPT_DEFERRED_LOADS);
        SymInitialize(GetCurrentProcess(), 0, TRUE);   // fails harmlessly when the crash handler did it
    }
    void* frames[8] = {};
    // Skips callers, report and the guard function. If the compiler inlined the guard function,
    // the first frame left out is its caller; the site name still identifies the guard.
    const USHORT n = CaptureStackBackTrace(3, 8, frames, 0);
    std::string out;
    char buffer[sizeof(SYMBOL_INFO) + 256];
    for (USHORT i = 0; i < n; ++i)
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

} // namespace

BF2_GUARD_NOINLINE void report(const char* site, const char* what, Bot* bot, long long value,
                               unsigned int hits, const ::dice::hfe::Math::Vec3* position)
{
    const std::string from = callers();
    char who[128] = "";
    if (bot)
        std::snprintf(who, sizeof(who), " bot=%s id=%u", bot->getName().c_str(), bot->getBotId());
    char where[96] = "";
    if (position)
        std::snprintf(where, sizeof(where), " pos=%.2f/%.2f/%.2f", position->x, position->y, position->z);
    std::fprintf(stderr, "[guard] %s: %s (value %lld)%s%s hit=%u from=%s\n", site, what, value, who, where,
                 hits, from.c_str());
    std::fflush(stderr);
}

} // namespace guardlog
} // namespace ai
} // namespace hfe
} // namespace dice
