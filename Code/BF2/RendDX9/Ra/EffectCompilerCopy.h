// [CHOSEN, not recovered] An effect compiler for one thread. D3DX compiles under one lock for each loaded
// library, so threads that share d3dx9_24.dll take turns. Windows loads a file once, but a copy of it is
// another library with its own lock. docs/loading.md.

#ifndef RENDDX9_RA_EFFECTCOMPILERCOPY_H
#define RENDDX9_RA_EFFECTCOMPILERCOPY_H

#include <windows.h>
#include <string>

namespace dice {
namespace hfe {
namespace dx9rend {
namespace Ra {

class EffectCompilerCopy
{
public:
    // Copies a loaded library to the temporary folder and loads the copy.
    explicit EffectCompilerCopy(HMODULE original)
        : m_path(path(std::to_wstring(::GetCurrentThreadId()))), m_module(0)
    {
        wchar_t source[MAX_PATH];
        const DWORD length = ::GetModuleFileNameW(original, source, MAX_PATH);
        if (length == 0 || length >= MAX_PATH || !::CopyFileW(source, m_path.c_str(), FALSE))
            return;
        ::SetFileAttributesW(m_path.c_str(), FILE_ATTRIBUTE_TEMPORARY);
        m_module = ::LoadLibraryW(m_path.c_str());
    }

    ~EffectCompilerCopy()
    {
        if (m_module)
            ::FreeLibrary(m_module);
        ::DeleteFileW(m_path.c_str());
    }

    // Returns null when there is no copy or no such function in it.
    FARPROC function(const char* name) const
    {
        return m_module ? ::GetProcAddress(m_module, name) : 0;
    }

    // Deletes the copies that stayed because the game was ended while it compiled. One in use stays.
    static void deleteLeftovers()
    {
        WIN32_FIND_DATAW found;
        const HANDLE search = ::FindFirstFileW(path(L"*").c_str(), &found);
        if (search == INVALID_HANDLE_VALUE)
            return;
        do
            ::DeleteFileW((folder() + found.cFileName).c_str());
        while (::FindNextFileW(search, &found));
        ::FindClose(search);
    }

    // False for a game that was started as administrator by a user whose other programs are not: they can
    // change what is in the temporary folder.
    static bool isSafe()
    {
        HANDLE token = 0;
        if (!::OpenProcessToken(::GetCurrentProcess(), TOKEN_QUERY, &token))
            return false;
        TOKEN_ELEVATION_TYPE type = TokenElevationTypeDefault;
        DWORD size = 0;
        ::GetTokenInformation(token, TokenElevationType, &type, sizeof(type), &size);
        ::CloseHandle(token);
        return type != TokenElevationTypeFull;
    }

private:
    EffectCompilerCopy(const EffectCompilerCopy&);
    EffectCompilerCopy& operator=(const EffectCompilerCopy&);

    static std::wstring folder()
    {
        wchar_t name[MAX_PATH + 1];
        const DWORD length = ::GetTempPathW(MAX_PATH + 1, name);
        return length <= MAX_PATH ? std::wstring(name, length) : std::wstring();
    }
    static std::wstring path(const std::wstring& thread)
    {
        const std::wstring in = folder();
        return in.empty() ? in : in + L"OpenBF2-effects-" + thread + L".dll";
    }

    const std::wstring m_path;
    HMODULE            m_module;
};

} // namespace Ra
} // namespace dx9rend
} // namespace hfe
} // namespace dice

#endif // RENDDX9_RA_EFFECTCOMPILERCOPY_H
