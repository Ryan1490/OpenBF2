// A file put into a zip, or in place of the one of that name: every other entry keeps its bytes (IO/File/ArchivePut.h, docs/navmesh.md).
//   cl /nologo /std:c++14 /EHsc /W4 archive_put.cpp && archive_put.exe
//   g++ -std=c++14 -Wall -Wextra archive_put.cpp -o archive_put && ./archive_put

#include "../BF2/IO/File/ArchivePut.h"

#include <cstdio>

using namespace dice::hfe::io::archiveput;

static int checks = 0, failures = 0;
#define CHECK(condition) (++checks, (condition) ? (void)0 : (void)(++failures, std::printf("archive_put.cpp(%d): %s\n", __LINE__, #condition)))

static File fileOf(const char* name, const char* text)
{
    File file;
    file.name = name;
    for (const char* at = text; *at; ++at)
        file.packed.push_back(static_cast<unsigned char>(*at));
    file.size = static_cast<unsigned int>(file.packed.size());
    file.crc = 0x12345678;
    return file;
}

static Bytes emptyZip(const char* comment)
{
    Bytes zip;
    append(zip, 0x06054b50, 4);
    for (int i = 0; i < 4; ++i)
        append(zip, 0, 4);
    std::string text(comment);
    append(zip, static_cast<unsigned int>(text.size()), 2);
    zip.insert(zip.end(), text.begin(), text.end());
    return zip;
}

static std::string textOf(const Bytes& zip, const Entry& entry)
{
    const std::size_t head = 30 + number(zip, entry.from + 26, 2) + number(zip, entry.from + 28, 2);
    return std::string(zip.begin() + entry.from + head, zip.begin() + entry.from + head + number(zip, entry.record + 20, 4));
}

int main()
{
    std::string error;
    std::vector<Entry> entries;
    std::size_t directory = 0, end = 0;

    const Bytes none = emptyZip("a level");
    CHECK(list(none, entries, directory, end, error) && entries.empty());
    Bytes one, two, three, again;
    CHECK(put(none, fileOf("AI/AI.ai", "rem nothing"), one, error) && put(one, fileOf("StaticObjects.con", "Object.create x"), two, error));
    CHECK(keeps(one, two, "StaticObjects.con", error));
    CHECK(put(two, fileOf("AIPathFinding/Navmesh.bin", "first"), three, error) && keeps(two, three, "AIPathFinding/Navmesh.bin", error));
    CHECK(list(three, entries, directory, end, error) && entries.size() == 3);
    CHECK(entries[0].name == "AI/AI.ai" && textOf(three, entries[0]) == "rem nothing" && textOf(three, entries[2]) == "first");
    CHECK(std::string(three.end() - 7, three.end()) == "a level");                  // its comment is still there

    // In place of the one that is there, whatever the letters and strokes of its name: once, and as the last one.
    CHECK(put(three, fileOf("aipathfinding\\NAVMESH.bin", "the second"), again, error) && keeps(three, again, "AIPathFinding/Navmesh.bin", error));
    CHECK(list(again, entries, directory, end, error) && entries.size() == 3 && textOf(again, entries[2]) == "the second");
    CHECK(textOf(again, entries[1]) == "Object.create x");
    CHECK(again.size() == three.size() + 5);                                        // nothing of the first one is left in it

    // What stands behind an entry's bytes goes with it: a descriptor, as streamed archives have it.
    Bytes streamed = two;
    CHECK(list(streamed, entries, directory, end, error));
    const Entry first = entries[0];
    const unsigned char extra[16] = {'P', 'K', 7, 8, 1, 2, 3, 4, 5, 0, 0, 0, 5, 0, 0, 0};
    streamed.insert(streamed.begin() + first.from + first.size, extra, extra + 16);
    set(streamed, first.from + 6, 8, 2);
    set(streamed, entries[1].record + 16 + 42, static_cast<unsigned int>(entries[1].from + 16), 4);
    set(streamed, end + 16 + 16, static_cast<unsigned int>(directory + 16), 4);
    Bytes kept;
    CHECK(list(streamed, entries, directory, end, error) && entries[0].size == first.size + 16);
    CHECK(put(streamed, fileOf("x", "y"), kept, error) && keeps(streamed, kept, "x", error) && kept.size() > streamed.size());

    // A damaged one is left alone, and what is not the same is found out.
    Bytes cut(three.begin(), three.end() - 30), other = three;
    CHECK(!put(cut, fileOf("x", "y"), again, error) && !error.empty());
    CHECK(!list(Bytes(), entries, directory, end, error) && !list(Bytes(500, 7), entries, directory, end, error));
    other[40] ^= 1;
    CHECK(put(three, fileOf("x", "y"), again, error) && keeps(three, again, "x", error) && !keeps(other, again, "x", error));
    CHECK(!keeps(three, three, "x", error) && !keeps(three, two, "x", error));
    Bytes huge = three;
    CHECK(list(huge, entries, directory, end, error));
    set(huge, entries[1].record + 42, 0x7FFFFFFF, 4);                               // an entry that lies beyond the end
    CHECK(!list(huge, entries, directory, end, error));
    set(huge, end + 16, 0xFFFFFFFFu, 4);                                            // zip64
    CHECK(!list(huge, entries, directory, end, error));

    std::printf("archive_put: %d checks, %d failed\n", checks, failures);
    return failures ? 1 : 0;
}
