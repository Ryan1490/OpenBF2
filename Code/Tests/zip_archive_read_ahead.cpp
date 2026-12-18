// [TEMP] Checks that ZipArchive answers the same with and without a read-ahead batch: two archives
// over one file take the same calls, and only one of them has its entries read ahead. The archive is
// written here; no game file is used.
#include "../BF2/IO/File/ZipArchive.h"

#include "../BF2/Core/ClassManager.h"
#include "../BF2/Core/Ids.h"
#include "../BF2/IO/Stream/MemStream.h"
#include "zip.h"

#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

namespace dice { namespace hfe {
ClassManager* classManager = 0;
// Defined beside the platform's file system, which an archive does not need.
namespace io {
void IFileSystem::init() {}
bool IFileSystem::isLastFileOpenedFromArchive() const { return false; }
}
} }

using namespace dice::hfe;
using namespace dice::hfe::io;

namespace {
unsigned checks = 0, failures = 0;
void check(bool condition, const char* message, unsigned value = 0)
{
    ++checks;
    if (!condition) { ++failures; std::printf("FAIL: %s (%u)\n", message, value); }
}

const char* const kArchive = "zip_archive_read_ahead.zip";
const FileAccess kReadAccess = static_cast<FileAccess>(0);
// Up to 0xFFFF bytes an entry opens as a MemStream, above as a ZipReadStream.
const unsigned kSizes[] = { 1, 700, 0xFFFE, 0xFFFF, 0x10000, 0x10001, 0x20000, 300000, 1234567 };
const unsigned kCount = sizeof(kSizes) / sizeof(kSizes[0]);

// Registers the one class that an archive creates.
class MemStreamServer : public IClassServer
{
public:
    virtual void  addRef() {}
    virtual int   getRef() { return 1; }
    virtual int   release() { return 1; }
    virtual void* queryInterface(unsigned int) const { return const_cast<MemStreamServer*>(this); }
    virtual void  getClassList(std::vector<ClassRegInfo>& out)
    { out.push_back(ClassRegInfo{ CID_MemStream, "dice.hfe.io.Stream.Memory", &MemStream::create }); }
    virtual void  getSingletonList(std::vector<SingletonRegInfo>&) {}
};

std::string entryName(unsigned i)
{
    char name[32];
    std::sprintf(name, "Dir/Entry%u.bin", i);
    return name;
}

void writeArchive()
{
    zipFile zip = zipOpen(kArchive, APPEND_STATUS_CREATE);
    for (unsigned i = 0; i < kCount; ++i)
    {
        std::vector<char> contents(kSizes[i]);
        for (std::size_t n = 0; n < contents.size(); ++n)
            contents[n] = static_cast<char>((n / 16 * (i + 3)) ^ (n % 251) ^ (n >> 13));
        zip_fileinfo info = zip_fileinfo();
        zipOpenNewFileInZip(zip, entryName(i).c_str(), &info, 0, 0, 0, 0, 0, i % 3 ? Z_DEFLATED : 0, 6);
        zipWriteInFileInZip(zip, &contents[0], kSizes[i]);
        zipCloseFileInZip(zip);
    }
    zipClose(zip, 0);
}

// A batch with every entry of `archive`, whole before it returns.
class Batch
{
public:
    explicit Batch(ZipArchive& archive)
    {
        std::vector<ArchiveReadAhead::Entry> entries;
        for (unsigned i = 0; i < kCount; ++i)
        {
            ArchiveReadAhead::Entry entry;
            check(archive.describeEntry("mount/" + entryName(i), entry) && entry.size == kSizes[i],
                  "an entry is described", i);
            entries.push_back(entry);
        }
        m_batch = new ArchiveReadAhead(entries);
        // The report counts what take() found; let the workers get to the end first.
        std::this_thread::sleep_for(std::chrono::milliseconds(200));
    }
    ~Batch() { delete m_batch; }
    std::string report() const { return m_batch->report(); }

private:
    ArchiveReadAhead* m_batch;
};

unsigned s_random = 1;
unsigned random(unsigned below)
{
    s_random = s_random * 1103515245u + 12345u;
    return (s_random >> 8) % below;
}

INonlinearStream* nonlinear(IStream* stream)
{
    return static_cast<INonlinearStream*>(stream->queryInterface(IID_INonlinearStream));
}

// The same calls on both streams.
void compareStreams(IStream* plainStream, IStream* aheadStream, unsigned entry, unsigned calls)
{
    INonlinearStream* const plain = nonlinear(plainStream);
    INonlinearStream* const ahead = nonlinear(aheadStream);
    check(plain && ahead, "both streams are nonlinear", entry);
    if (!plain || !ahead)
        return;
    const unsigned size = kSizes[entry];
    check(plain->getSize() == static_cast<int>(size) && ahead->getSize() == plain->getSize(), "size", entry);
    std::vector<char> a(size + 70000), b(size + 70000);
    for (unsigned call = 0; call < calls; ++call)
    {
        const unsigned kind = random(10);
        int wanted = 0, got = 0;
        // Short reads, reads around the 64 KB stage, and reads past the end.
        const unsigned n = random(3) ? random(300) : random(2) ? 0xFFF0 + random(32) : random(size + 70000);
        std::memset(&a[0], 0x11, a.size());
        std::memset(&b[0], 0x11, b.size());
        if (kind < 6)
        {
            wanted = plain->read(&a[0], n);
            got = ahead->read(&b[0], n);
        }
        else if (kind == 6)
        {
            wanted = plain->skip(n);
            got = ahead->skip(n);
        }
        else if (kind == 7)
        {
            wanted = plain->seek(SEEKORIGIN_CURRENT, static_cast<int>(n));
            got = ahead->seek(SEEKORIGIN_CURRENT, static_cast<int>(n));
        }
        else if (kind == 8 && !random(4))
        {
            wanted = plain->seek(SEEKORIGIN_END, 0);
            got = ahead->seek(SEEKORIGIN_END, 0);
        }
        else
        {
            const int target = static_cast<int>(random(size + 1));
            wanted = plain->seek(SEEKORIGIN_BEGIN, target);
            got = ahead->seek(SEEKORIGIN_BEGIN, target);
        }
        if (wanted != got || a != b || plain->getPosition() != ahead->getPosition()
            || plain->getAvailableBytes() != ahead->getAvailableBytes())
        {
            check(false, "a call answers the same", kind);
            std::printf("  entry %u, call %u, n %u: %d and %d, position %d and %d\n", entry, call, n,
                        wanted, got, plain->getPosition(), ahead->getPosition());
            return;
        }
    }
    check(true, "the calls answer the same");
}

void compareArchives(ZipArchive& plain, ZipArchive& ahead, const char* ready)
{
    Batch batch(ahead);
    for (unsigned i = 0; i < kCount; ++i)
    {
        const std::string name = "Mount/" + entryName(i);
        IStream* const a = plain.open(name, FILEMODE_READ, kReadAccess, 0);
        IStream* const b = ahead.open(name, FILEMODE_READ, kReadAccess, 0);
        check(a && b, "both archives open the entry", i);
        if (a && b)
        {
            compareStreams(a, b, i, 400);
            if (kSizes[i] > 0xFFFF)
            {
                // A copy starts at the beginning and outlives the stream that it came from.
                IStream* const copyA = a->clone();
                IStream* const copyB = b->clone();
                a->release();
                b->release();
                compareStreams(copyA, copyB, i, 100);
                copyA->release();
                copyB->release();
                continue;
            }
        }
        if (a) a->release();
        if (b) b->release();
    }
    const std::string report = batch.report();
    check(report.find(ready) != std::string::npos, report.c_str());
}

void compareReadFile(ZipArchive& plain, ZipArchive& ahead)
{
    Batch batch(ahead);
    for (unsigned i = 0; i < kCount; ++i)
    {
        const std::string name = "mount/" + entryName(i);
        std::vector<char> a(kSizes[i] + 8, 0x22), b(kSizes[i] + 8, 0x22);
        unsigned readA = 0, readB = 0;
        check(!plain.readFile(name, &a[0], kSizes[i] - 1, readA) && !ahead.readFile(name, &b[0], kSizes[i] - 1, readB),
              "a short buffer is refused", i);
        const bool okA = plain.readFile(name, &a[0], kSizes[i] + 8, readA);
        const bool okB = ahead.readFile(name, &b[0], kSizes[i] + 8, readB);
        check(okA && okB && readA == kSizes[i] && readB == readA && a == b, "readFile gives the same bytes", i);
    }
    const std::string report = batch.report();
    check(report.find("9 ready") != std::string::npos, report.c_str());
}
}

int main()
{
    writeArchive();
    classManager = new ClassManager;
    static MemStreamServer server;
    classManager->registerServer(&server);

    static ZipArchiveHandler handler;
    {
        ZipArchive* const plain = new ZipArchive(handler);
        ZipArchive* const ahead = new ZipArchive(handler);
        plain->setPath("mount/");
        ahead->setPath("mount/");
        check(plain->open(kArchive, 0, false) && ahead->open(kArchive, 0, false),
              "the archive opens twice");

        ArchiveReadAhead::Entry none;
        check(!ahead->describeEntry("mount/dir/absent.bin", none), "a file that is not there is not described");
        check(!ahead->describeEntry("other/dir/entry0.bin", none), "nor one of another mount");

        compareArchives(*plain, *ahead, "9 ready");
        compareArchives(*plain, *ahead, "9 ready");      // a second batch over the same entries
        compareReadFile(*plain, *ahead);
        check(ArchiveReadAhead::current() == 0, "no batch is left");
        IStream* const after = ahead->open("mount/" + entryName(7), FILEMODE_READ, kReadAccess, 0);
        IStream* const same = plain->open("mount/" + entryName(7), FILEMODE_READ, kReadAccess, 0);
        compareStreams(same, after, 7, 100);             // without a batch both take the plain way
        after->release();
        same->release();
        plain->release();
        ahead->release();
    }
    check(std::remove(kArchive) == 0, "every archive handle is closed");
    std::printf("%u checks, %u failures\n", checks, failures);
    return failures ? 1 : 0;
}
