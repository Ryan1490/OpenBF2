// [CHOSEN, not recovered] Reads archive entries on worker threads, ahead of the main thread that
// opens them. docs/loading.md.

#ifndef IO_FILE_ARCHIVEREADAHEAD_H
#define IO_FILE_ARCHIVEREADAHEAD_H

#include <condition_variable>
#include <cstddef>
#include <mutex>
#include <string>
#include <thread>
#include <unordered_map>
#include <vector>

#include "unzip.h"

namespace dice {
namespace hfe {
namespace io {

// One batch of entries, read in the order given. The workers have their own archive handles and
// buffers and touch nothing of the engine. All members are for the thread that made the batch.
class ArchiveReadAhead
{
public:
    struct Entry
    {
        const void*   key;        // names the entry in take(); never dereferenced
        std::string   archive;    // the file on disk
        unz_file_pos  position;
        unsigned int  size;       // uncompressed, not 0
    };

    // Starts reading. `threads` 0 takes the processor's threads less two, up to eight. At most `room`
    // bytes wait to be taken, or one entry when it is larger.
    explicit ArchiveReadAhead(const std::vector<Entry>& entries, unsigned int threads = 0,
                              std::size_t room = sizeof(void*) == 8 ? 256u << 20 : 64u << 20);

    // Stops, waits for the entries being read, and frees what was not taken.
    ~ArchiveReadAhead();

    // Returns the contents of an entry, to be freed with std::free, and waits for one that is being
    // read. Returns null when the caller has to read it: the entry is not in the batch, was taken
    // before, has not been reached yet, or did not match its size and checksum.
    char* take(const void* key);

    // One line on how the batch went, for a log.
    std::string report() const;

    // The running batch, or null. There is one at a time.
    static ArchiveReadAhead* current() { return s_current; }

private:
    enum State { Waiting, Reading, Ready, Gone };
    struct Item
    {
        Entry entry;
        State state;
        char* contents;
    };

    ArchiveReadAhead(const ArchiveReadAhead&);
    ArchiveReadAhead& operator=(const ArchiveReadAhead&);

    void work();
    bool hasNext();
    bool hasRoom() const;

    static ArchiveReadAhead* s_current;

    std::vector<Item>                            m_items;
    std::unordered_map<const void*, std::size_t> m_index;     // key -> m_items; the owner's alone
    std::vector<std::thread>                     m_threads;

    std::mutex                                   m_mutex;     // guards everything below and the states
    std::condition_variable                      m_wake;      // a worker may go on
    std::condition_variable                      m_done;      // an entry is no longer Reading
    std::size_t                                  m_next;      // no entry before this one is Waiting
    std::size_t                                  m_held;      // bytes Reading or Ready
    const std::size_t                            m_room;
    bool                                         m_stop;

    unsigned int                                 m_ready, m_waited, m_unread;
    double                                       m_waitSeconds;
};

} // namespace io
} // namespace hfe
} // namespace dice

#endif // IO_FILE_ARCHIVEREADAHEAD_H
