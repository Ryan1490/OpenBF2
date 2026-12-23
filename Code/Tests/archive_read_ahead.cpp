// [TEMP] Checks IO/File/ArchiveReadAhead against plain minizip reads. Without arguments it writes a
// small archive of its own; with arguments it reads the given archives, checks every entry and
// prints how long both ways take. No engine state is modelled.
#include "../BF2/IO/File/ArchiveReadAhead.h"

#include "zip.h"

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <thread>

using dice::hfe::io::ArchiveReadAhead;
namespace {
unsigned checks = 0, failures = 0;
void check(bool condition, const char* message)
{
    ++checks;
    if (!condition) { ++failures; std::printf("FAIL: %s\n", message); }
}

const char* const kArchive = "archive_read_ahead.zip";
typedef std::vector<ArchiveReadAhead::Entry> Entries;

double seconds()
{
    return std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count();
}

// Every third entry is stored, the others are deflated; sizes run from 1 byte to 300 KB.
void writeArchive()
{
    zipFile zip = zipOpen(kArchive, APPEND_STATUS_CREATE);
    for (int i = 0; i < 200; ++i)
    {
        std::vector<char> contents(i < 4 ? i + 1 : (i * 7919) % 300000 + 1);
        for (std::size_t n = 0; n < contents.size(); ++n)
            contents[n] = static_cast<char>((n / 16 * (i + 3)) ^ (n % 13));
        char name[32];
        std::sprintf(name, "entry%03d", i);
        zip_fileinfo info = zip_fileinfo();
        zipOpenNewFileInZip(zip, name, &info, 0, 0, 0, 0, 0, i % 3 ? Z_DEFLATED : 0, 6);
        zipWriteInFileInZip(zip, &contents[0], static_cast<unsigned>(contents.size()));
        zipCloseFileInZip(zip);
    }
    zipClose(zip, 0);
}

// Lists the entries of an archive; `keys` gives each one an address that stays.
Entries listEntries(const char* archive, std::vector<char>& keys)
{
    Entries entries;
    unzFile zip = unzOpen(archive);
    if (!zip)
        return entries;
    unz_global_info global;
    unzGetGlobalInfo(zip, &global);
    keys.resize(global.number_entry);
    for (uLong i = 0; i < global.number_entry; ++i, unzGoToNextFile(zip))
    {
        unz_file_info info;
        unzGetCurrentFileInfo(zip, &info, 0, 0, 0, 0, 0, 0);
        ArchiveReadAhead::Entry entry;
        entry.key     = &keys[i];
        entry.archive = archive;
        entry.size    = info.uncompressed_size;
        unzGetFilePos(zip, &entry.position);
        if (entry.size)
            entries.push_back(entry);
    }
    unzClose(zip);
    return entries;
}

std::vector<char> readPlain(unzFile zip, const ArchiveReadAhead::Entry& entry)
{
    std::vector<char> contents(entry.size);
    unz_file_pos position = entry.position;
    unzGoToFilePos(zip, &position);
    unzOpenCurrentFile(zip);
    const int got = unzReadCurrentFile(zip, &contents[0], entry.size);
    unzCloseCurrentFile(zip);
    contents.resize(got < 0 ? 0 : got);
    return contents;
}

struct Outcome { unsigned taken, direct, wrong; };

// Asks for the entries in the order of `order`, as the main thread does.
Outcome takeAll(ArchiveReadAhead& ahead, const Entries& order)
{
    Outcome outcome = { 0, 0, 0 };
    std::vector<std::pair<std::string, unzFile> > open;
    for (std::size_t i = 0; i < order.size(); ++i)
    {
        char* const contents = ahead.take(order[i].key);
        ++(contents ? outcome.taken : outcome.direct);
        std::size_t n = 0;
        while (n < open.size() && open[n].first != order[i].archive) ++n;
        if (n == open.size())
            open.push_back(std::make_pair(order[i].archive, unzOpen(order[i].archive.c_str())));
        if (!open[n].second)
            continue;
        const std::vector<char> plain = readPlain(open[n].second, order[i]);
        if (contents && (plain.size() != order[i].size
                         || std::memcmp(contents, &plain[0], plain.size()) != 0))
            ++outcome.wrong;
        std::free(contents);
    }
    for (std::size_t n = 0; n < open.size(); ++n)
        if (open[n].second)
            unzClose(open[n].second);
    return outcome;
}

void damage(long offset)
{
    std::FILE* const file = std::fopen(kArchive, "r+b");
    std::fseek(file, offset, SEEK_SET);
    const int was = std::fgetc(file);
    std::fseek(file, offset, SEEK_SET);
    std::fputc(was ^ 0x55, file);
    std::fclose(file);
}

void checkOwnArchive()
{
    writeArchive();
    std::vector<char> keys;
    const Entries entries = listEntries(kArchive, keys);
    check(entries.size() == 200, "the archive lists its entries");

    {
        ArchiveReadAhead ahead(entries);
        check(ArchiveReadAhead::current() == &ahead, "the running batch is the current one");
        const Outcome outcome = takeAll(ahead, entries);
        check(outcome.wrong == 0, "in order: the bytes are those of a plain read");
        check(outcome.taken + outcome.direct == 200 && outcome.taken > 0, "in order: each entry is answered");
        check(ahead.take(entries[0].key) == 0, "an entry is handed over once");
        check(ahead.take(&failures) == 0, "an entry outside the batch is not answered");
    }
    check(ArchiveReadAhead::current() == 0, "no batch is current after its end");
    {
        Entries shuffled(entries);
        for (std::size_t i = 0; i < shuffled.size(); ++i)
            std::swap(shuffled[i], shuffled[i * 7 % shuffled.size()]);
        ArchiveReadAhead ahead(entries);
        const Outcome outcome = takeAll(ahead, shuffled);
        check(outcome.wrong == 0 && outcome.taken + outcome.direct == 200, "another order gives the same bytes");
    }
    {
        ArchiveReadAhead ahead(entries, 1, 1);
        const Outcome outcome = takeAll(ahead, entries);
        check(outcome.wrong == 0 && outcome.taken + outcome.direct == 200, "one thread and no room still end");
    }
    for (int i = 0; i < 50; ++i)
    {
        ArchiveReadAhead ahead(entries, 8);
        for (int n = 0; n < i; ++n)
            std::free(ahead.take(entries[n].key));
    }
    check(true, "fifty batches stopped half-way");
    {
        ArchiveReadAhead ahead((Entries()));
        check(ahead.take(entries[0].key) == 0, "an empty batch");
    }
    {
        Entries missing(entries);
        for (std::size_t i = 0; i < missing.size(); ++i)
            missing[i].archive = "archive_that_is_not_there.zip";
        ArchiveReadAhead ahead(missing);
        check(takeAll(ahead, missing).taken == 0, "an archive that is gone leaves every entry to the caller");
    }
    {
        const unsigned long offset = entries[100].position.pos_in_zip_directory;
        check(offset > 0, "an entry has a place in the directory");
        damage(2000);                              // inside the data of the first entries
        // A quick caller has them all before a thread has opened the archive, and that proves nothing: once more, and a little later.
        unsigned refused = 200;
        for (int wait = 0; wait < 40 && refused == 200; ++wait)
        {
            ArchiveReadAhead ahead(entries);
            std::this_thread::sleep_for(std::chrono::milliseconds(10 * wait));
            refused = 0;
            for (std::size_t i = 0; i < entries.size(); ++i)
            {
                char* const contents = ahead.take(entries[i].key);
                if (!contents) ++refused;
                std::free(contents);
            }
        }
        check(refused > 0 && refused < 200, "a damaged entry is left to the caller, the others are not");
    }
    std::remove(kArchive);
}

// Reads archives given on the command line.
void checkArchives(int count, char** names)
{
    std::vector<std::vector<char> > keys(count);
    Entries entries;
    for (int i = 0; i < count; ++i)
    {
        const Entries more = listEntries(names[i], keys[i]);
        entries.insert(entries.end(), more.begin(), more.end());
    }
    double bytes = 0;
    for (std::size_t i = 0; i < entries.size(); ++i)
        bytes += entries[i].size;
    std::printf("%u entries, %.0f MB\n", static_cast<unsigned>(entries.size()), bytes / 1048576.0);

    {
        ArchiveReadAhead ahead(entries);
        const Outcome outcome = takeAll(ahead, entries);
        std::printf("compared: %u read ahead, %u left to the caller\n", outcome.taken, outcome.direct);
        check(outcome.wrong == 0, "every entry read ahead is the same as a plain read");
    }
    for (unsigned threads = 1; threads <= 8; threads *= 2)
    {
        const double start = seconds();
        unsigned left = 0;
        {
            ArchiveReadAhead ahead(entries, threads);
            unzFile zip = 0;
            std::string open;
            for (std::size_t i = 0; i < entries.size(); ++i)
            {
                char* const contents = ahead.take(entries[i].key);
                if (!contents)
                {
                    if (open != entries[i].archive)
                    {
                        if (zip) unzClose(zip);
                        zip = unzOpen(entries[i].archive.c_str());
                        open = entries[i].archive;
                    }
                    readPlain(zip, entries[i]);
                    ++left;
                }
                std::free(contents);
            }
            if (zip) unzClose(zip);
        }
        std::printf("%u threads: %.2f s, %u left to the caller\n", threads, seconds() - start, left);
    }
    const double start = seconds();
    unzFile zip = 0;
    std::string open;
    for (std::size_t i = 0; i < entries.size(); ++i)
    {
        if (open != entries[i].archive)
        {
            if (zip) unzClose(zip);
            zip = unzOpen(entries[i].archive.c_str());
            open = entries[i].archive;
        }
        readPlain(zip, entries[i]);
    }
    if (zip) unzClose(zip);
    std::printf("plain: %.2f s\n", seconds() - start);
}
}

int main(int argc, char** argv)
{
    if (argc > 1)
        checkArchives(argc - 1, argv + 1);
    else
        checkOwnArchive();
    std::printf("%u checks, %u failures\n", checks, failures);
    return failures ? 1 : 0;
}
