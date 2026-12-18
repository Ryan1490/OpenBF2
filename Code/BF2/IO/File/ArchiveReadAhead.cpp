// [CHOSEN, not recovered] See ArchiveReadAhead.h.

#include "../../Core/BuildConfig.h"
#if !DEDICATED

#include "ArchiveReadAhead.h"

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <system_error>

namespace dice {
namespace hfe {
namespace io {

namespace {

// The archives a worker has open. A batch moves between a few of them, and opening one reads its
// directory again.
class OpenArchives
{
public:
    OpenArchives() : m_next(0)
    {
        for (int i = 0; i < kCount; ++i)
            m_files[i] = 0;
    }

    ~OpenArchives()
    {
        for (int i = 0; i < kCount; ++i)
            if (m_files[i])
                unzClose(m_files[i]);
    }

    // Returns null when the archive cannot be opened. Keeps a pointer to the name.
    unzFile get(const std::string& name)
    {
        for (int i = 0; i < kCount; ++i)
            if (m_files[i] && *m_names[i] == name)
                return m_files[i];
        const int slot = m_next;
        m_next = (m_next + 1) % kCount;
        if (m_files[slot])
            unzClose(m_files[slot]);
        m_names[slot] = &name;
        m_files[slot] = unzOpen(name.c_str());
        return m_files[slot];
    }

private:
    enum { kCount = 4 };
    const std::string* m_names[kCount];
    unzFile            m_files[kCount];
    int                m_next;
};

// Returns the whole entry, or null when it cannot be read or does not match its checksum.
char* readEntry(unzFile archive, const ArchiveReadAhead::Entry& entry)
{
    unz_file_pos position = entry.position;
    if (!archive || unzGoToFilePos(archive, &position) != UNZ_OK
        || unzOpenCurrentFile(archive) != UNZ_OK)
        return 0;
    char* const contents = static_cast<char*>(std::malloc(entry.size));
    const int got = contents ? unzReadCurrentFile(archive, contents, entry.size) : 0;
    const int closed = unzCloseCurrentFile(archive);      // compares the checksum of a whole entry
    if (contents && got == static_cast<int>(entry.size) && closed == UNZ_OK)
        return contents;
    std::free(contents);
    return 0;
}

} // namespace

ArchiveReadAhead* ArchiveReadAhead::s_current = 0;

ArchiveReadAhead::ArchiveReadAhead(const std::vector<Entry>& entries, unsigned int threads,
                                   std::size_t room)
    : m_next(0), m_held(0), m_room(room), m_stop(false)
    , m_ready(0), m_waited(0), m_unread(0), m_waitSeconds(0.0)
{
    s_current = this;
    m_items.reserve(entries.size());
    m_index.reserve(entries.size());
    for (std::size_t i = 0; i < entries.size(); ++i)
        if (m_index.insert(std::make_pair(entries[i].key, m_items.size())).second)
        {
            const Item item = { entries[i], Waiting, 0 };
            m_items.push_back(item);
        }

    if (!threads)
    {
        const unsigned int processors = std::thread::hardware_concurrency();    // 0 when unknown
        threads = std::min(std::max(processors, 3u) - 2u, 8u);
    }
    threads = static_cast<unsigned int>(std::min<std::size_t>(threads, m_items.size()));
    try
    {
        while (m_threads.size() < threads)
            m_threads.push_back(std::thread(&ArchiveReadAhead::work, this));
    }
    catch (const std::system_error&)
    {
        // The system has no thread left. The ones that started go on, or the caller reads everything.
    }
}

ArchiveReadAhead::~ArchiveReadAhead()
{
    {
        std::lock_guard<std::mutex> lock(m_mutex);
        m_stop = true;
    }
    m_wake.notify_all();
    for (std::size_t i = 0; i < m_threads.size(); ++i)
        m_threads[i].join();
    for (std::size_t i = 0; i < m_items.size(); ++i)
        std::free(m_items[i].contents);
    s_current = 0;
}

char* ArchiveReadAhead::take(const void* key)
{
    const std::unordered_map<const void*, std::size_t>::const_iterator found = m_index.find(key);
    if (found == m_index.end())
        return 0;
    Item& item = m_items[found->second];

    std::unique_lock<std::mutex> lock(m_mutex);
    if (item.state == Reading)
    {
        const std::chrono::steady_clock::time_point start = std::chrono::steady_clock::now();
        while (item.state == Reading)
            m_done.wait(lock);
        m_waitSeconds += std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count();
        ++m_waited;
    }
    else if (item.state == Ready)
        ++m_ready;
    else if (item.state == Waiting)
        ++m_unread;

    char* const contents = item.contents;
    item.contents = 0;
    item.state = Gone;
    if (contents)
    {
        m_held -= item.entry.size;
        m_wake.notify_all();
    }
    return contents;
}

bool ArchiveReadAhead::hasNext()
{
    while (m_next < m_items.size() && m_items[m_next].state != Waiting)
        ++m_next;
    return m_next < m_items.size();
}

bool ArchiveReadAhead::hasRoom() const
{
    return m_held == 0 || m_held + m_items[m_next].entry.size <= m_room;
}

void ArchiveReadAhead::work()
{
    OpenArchives archives;
    std::unique_lock<std::mutex> lock(m_mutex);
    for (;;)
    {
        while (!m_stop && hasNext() && !hasRoom())
            m_wake.wait(lock);
        if (m_stop || !hasNext())
            return;
        Item& item = m_items[m_next];
        item.state = Reading;
        m_held += item.entry.size;

        lock.unlock();
        char* const contents = readEntry(archives.get(item.entry.archive), item.entry);
        lock.lock();

        item.contents = contents;
        item.state = contents ? Ready : Gone;
        if (!contents)
        {
            m_held -= item.entry.size;
            m_wake.notify_all();
        }
        m_done.notify_all();
    }
}

std::string ArchiveReadAhead::report() const
{
    double bytes = 0.0;
    for (std::size_t i = 0; i < m_items.size(); ++i)
        bytes += m_items[i].entry.size;
    char line[200];
    std::snprintf(line, sizeof(line),
                  "Read ahead: %u files, %.0f MB, %u threads; %u ready, %u waited for (%.2f s), "
                  "%u not reached",
                  static_cast<unsigned int>(m_items.size()), bytes / 1048576.0,
                  static_cast<unsigned int>(m_threads.size()), m_ready, m_waited, m_waitSeconds, m_unread);
    return line;
}

} // namespace io
} // namespace hfe
} // namespace dice

#endif // !DEDICATED
