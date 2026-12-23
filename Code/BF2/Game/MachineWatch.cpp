// [CHOSEN, not recovered] See MachineWatch.h.
#include "../Core/BuildConfig.h"

#if !DEDICATED && defined(_WIN32)

#include "MachineWatch.h"

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <pdh.h>
#include <pdhmsg.h>
#include <psapi.h>

#include <algorithm>
#include <mutex>
#include <thread>
#include <vector>

namespace dice {
namespace hfe {
namespace machinewatch {

namespace {

std::mutex s_lock;
Load       s_load;
ULONGLONG  s_asked = 0;                     // when somebody wanted to know last
bool       s_looks = false;                 // the thread is there

std::string processorName()
{
    char name[128] = "";
    DWORD size = sizeof(name) - 1;
    HKEY key = 0;
    if (RegOpenKeyExA(HKEY_LOCAL_MACHINE, "HARDWARE\\DESCRIPTION\\System\\CentralProcessor\\0", 0, KEY_READ, &key) == ERROR_SUCCESS)
    {
        if (RegQueryValueExA(key, "ProcessorNameString", 0, 0, reinterpret_cast<BYTE*>(name), &size) != ERROR_SUCCESS)
            name[0] = 0;
        RegCloseKey(key);
    }
    std::string told(name);
    told.erase(0, (std::min)(told.size(), told.find_first_not_of(' ')));
    told.erase(told.find_last_not_of(' ') + 1);
    return told;
}

unsigned long long wide(const FILETIME& time) { return static_cast<unsigned long long>(time.dwHighDateTime) << 32 | time.dwLowDateTime; }

// Windows' own counters of the graphics card, the ones of its Task Manager. The library is loaded by hand: the client needs it for nothing else.
class Card
{
public:
    Card()
    {
        const HMODULE library = LoadLibraryA("pdh.dll");
        const auto open = reinterpret_cast<PDH_STATUS (WINAPI*)(LPCSTR, DWORD_PTR, PDH_HQUERY*)>(library ? GetProcAddress(library, "PdhOpenQueryA") : 0);
        const auto add = reinterpret_cast<PDH_STATUS (WINAPI*)(PDH_HQUERY, LPCSTR, DWORD_PTR, PDH_HCOUNTER*)>(library ? GetProcAddress(library, "PdhAddEnglishCounterA") : 0);
        m_collect = reinterpret_cast<Collect>(library ? GetProcAddress(library, "PdhCollectQueryData") : 0);
        m_values = reinterpret_cast<Values>(library ? GetProcAddress(library, "PdhGetFormattedCounterArrayA") : 0);
        m_close = reinterpret_cast<Close>(library ? GetProcAddress(library, "PdhCloseQuery") : 0);
        if (!open || !add || !m_collect || !m_values || !m_close || open(0, 0, &m_query) != ERROR_SUCCESS)
            m_query = 0;
        else if (add(m_query, "\\GPU Engine(*engtype_3D)\\Utilization Percentage", 0, &m_counter) != ERROR_SUCCESS)      // before Windows 10 1709
        {
            m_close(m_query);
            m_query = 0;
        }
        if (m_query)
            m_collect(m_query);             // a rate needs two looks
    }
    ~Card()
    {
        if (m_query)
            m_close(m_query);
    }

    int use()
    {
        if (!m_query || m_collect(m_query) != ERROR_SUCCESS)
            return -1;
        DWORD size = 0, count = 0;
        if (m_values(m_counter, PDH_FMT_DOUBLE, &size, &count, 0) != static_cast<PDH_STATUS>(PDH_MORE_DATA))
            return -1;
        std::vector<char> data(size);
        PDH_FMT_COUNTERVALUE_ITEM_A* const items = reinterpret_cast<PDH_FMT_COUNTERVALUE_ITEM_A*>(data.data());
        if (m_values(m_counter, PDH_FMT_DOUBLE, &size, &count, items) != ERROR_SUCCESS)
            return -1;
        double sum = 0.0;
        for (DWORD i = 0; i < count; ++i)
            sum += items[i].FmtValue.CStatus == ERROR_SUCCESS ? items[i].FmtValue.doubleValue : 0.0;
        return static_cast<int>((std::min)(100.0, sum) + 0.5);
    }

private:
    typedef PDH_STATUS (WINAPI* Collect)(PDH_HQUERY);
    typedef PDH_STATUS (WINAPI* Values)(PDH_HCOUNTER, DWORD, LPDWORD, LPDWORD, PPDH_FMT_COUNTERVALUE_ITEM_A);
    typedef PDH_STATUS (WINAPI* Close)(PDH_HQUERY);

    PDH_HQUERY   m_query = 0;
    PDH_HCOUNTER m_counter = 0;
    Collect      m_collect = 0;
    Values       m_values = 0;
    Close        m_close = 0;
};

void look()
{
    SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_LOWEST);
    Load load;
    load.processor = processorName();
    SYSTEM_INFO system;
    GetSystemInfo(&system);
    load.threads = system.dwNumberOfProcessors;
    Card card;
    unsigned long long idleWas = 0, allWas = 0;
    for (;;)
    {
        FILETIME idle, kernel, user;
        if (GetSystemTimes(&idle, &kernel, &user))
        {
            const unsigned long long all = wide(kernel) + wide(user), rests = wide(idle);       // the kernel's time has the idle one in it
            if (allWas && all > allWas)
                load.processorUse = static_cast<int>(100.0 * (1.0 - static_cast<double>(rests - idleWas) / static_cast<double>(all - allWas)) + 0.5);
            allWas = all;
            idleWas = rests;
        }
        MEMORYSTATUSEX memory;
        memory.dwLength = sizeof(memory);
        if (GlobalMemoryStatusEx(&memory))
        {
            load.memory = static_cast<unsigned int>(memory.ullTotalPhys >> 20);
            load.memoryUsed = static_cast<unsigned int>((memory.ullTotalPhys - memory.ullAvailPhys) >> 20);
        }
        PROCESS_MEMORY_COUNTERS_EX own;
        if (K32GetProcessMemoryInfo(GetCurrentProcess(), reinterpret_cast<PROCESS_MEMORY_COUNTERS*>(&own), sizeof(own)))
            load.memoryOfGame = static_cast<unsigned int>(own.PrivateUsage >> 20);
        load.cardUse = allWas ? card.use() : -1;
        {
            const std::lock_guard<std::mutex> hold(s_lock);
            s_load = load;
            if (GetTickCount64() - s_asked > 3000)
            {
                s_looks = false;
                return;
            }
        }
        Sleep(1000);
    }
}

} // anonymous namespace

Load now()
{
    const std::lock_guard<std::mutex> hold(s_lock);
    s_asked = GetTickCount64();
    if (!s_looks)
    {
        s_looks = true;
        std::thread(look).detach();
    }
    return s_load;
}

} // namespace machinewatch
} // namespace hfe
} // namespace dice

#endif // !DEDICATED && _WIN32
