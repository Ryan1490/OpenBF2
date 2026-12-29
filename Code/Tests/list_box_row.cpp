// [TEMP] [CHOSEN, not recovered] Content-free checks of the characters of a long list box row
// (Menu/ListBoxCharacterBuffer.h). No list, font or renderer.
#include "../BF2/Menu/ListBoxCharacterBuffer.h"

#include <cstdio>

using dice::meme::ListBoxCharacterBuffer;

namespace {
unsigned checks = 0, failures = 0;
void check(bool condition, const char* message)
{
    ++checks;
    if (!condition) { ++failures; std::printf("FAIL: %s\n", message); }
}
}

int main()
{
    // As the painter writes a row of letters: each entry and the one after it, then two ends.
    ListBoxCharacterBuffer row;
    const int letters = 1000;
    for (int i = 0; i < letters; ++i) { row[i] = i + 1; row[i + 1] = i + 2; }
    row[letters] = 0;
    row[letters + 1] = 0;
    bool same = true;
    int read = 0;
    for (; row[read]; ++read) same = same && row[read] == read + 1;
    check(same && read == letters, "a row of any length is read as it was written");

    // A row of colour codes alone: six entries each, of which the painter writes two.
    ListBoxCharacterBuffer codes;
    int at = 0;
    for (int i = 0; i < 60; ++i, at += 6) { codes[at] = 0xA7; codes[at + 1] = 'C'; }
    codes[at] = 0;
    codes[at + 1] = 0;
    int seen = 0;
    for (int i = 0; codes[i]; i += 6) seen += codes[i] == 0xA7 && codes[i + 1] == 'C';
    check(at == 360 && seen == 60, "sixty colour codes stay in the row");

    // The first use may be far out; what was not written there ends the row.
    ListBoxCharacterBuffer late;
    late[700] = 5;
    check(late[700] == 5 && late[699] == 0 && late[256] == 0 && late[764] == 0, "entries on the heap start as ends");
    std::printf("%u checks, %u failures\n", checks, failures);
    return failures ? 1 : 0;
}
