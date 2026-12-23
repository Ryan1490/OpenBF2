#pragma once

#include <cstdarg>
#include <cstdio>
#include <cstdlib>

namespace dice { namespace hfe {

// [CHOSEN, not recovered] Retail fix "Empty provider no longer silences later starts".
// Extend BF2_AUDIO_TRACE across the client/DLL boundary without changing that ABI.
// Initialization only. Never pass a device name, a file path or other user data.
inline void audioStartupTrace(const char* format, ...)
{
    const char* trace = std::getenv("BF2_AUDIO_TRACE");
    if (!trace || trace[0] != '1')
        return;
    std::va_list args;
    va_start(args, format);
    std::vfprintf(stderr, format, args);
    va_end(args);
    std::fflush(stderr);
}

} }
