// [CHOSEN, not recovered] docs/retail-fixes.md, "A name from elsewhere is no command": whatever a name holds, between quotes it stays one word
// of one line, short enough for the console to read; an honest name stays as it is.
#include "../BF2/Core/ScriptText.h"

#include <cstdio>
#include <string>

using dice::hfe::isPlainWord;
using dice::hfe::scriptText;

namespace {

int s_failed = 0;

void check(bool holds, const char* what, const std::string& name)
{
    if (holds)
        return;
    ++s_failed;
    std::printf("FAILED: %s, for a name of %u bytes\n", what, static_cast<unsigned int>(name.size()));
}

} // namespace

int main()
{
    const char* const honest[] = { "", "24/7 Karkand | no arty", "=[ABC]= <<< Dalian >>> 'fun' & co", "C:\\path\\x", "\xe9t\xe9 \xfc\xff" };
    for (const char* const name : honest)
        check(scriptText(name) == name, "an honest name stays as it is", name);

    std::string all;
    for (int i = 0; i < 256; ++i)
        all += static_cast<char>(i);
    const std::string hostile[] = { "\"", "x\"\nquit", "x\r\nquit\r\n", std::string("a\0b\nquit", 8), all, std::string(5000, '"'), std::string(5000, '\n') };
    for (const std::string& name : hostile)
    {
        const std::string line = scriptText(name);
        bool one = true;
        for (const char c : line)
            one = one && c != '"' && c != 0x7f && static_cast<unsigned char>(c) >= 0x20;
        check(one, "one word of one line", name);
        check(line.size() <= 255 && line.size() == (name.size() < 255 ? name.size() : 255), "no longer than 255 bytes", name);
    }
    check(scriptText(std::string(300, 'a'), 64).size() == 64, "or than its place allows", std::string(300, 'a'));

    // The key of a player: a server that is not on the internet knows none, and one that it is told is his own word.
    check(isPlainWord("0123456789abcdefABCDEF0123456789") && isPlainWord("x"), "a key is a key", "0123456789abcdefABCDEF0123456789");
    for (const char* const key : { "", " ", "a b", "x\nadmin.clearBanList\n", "a\"b", "a>b", "\xe9" })
        check(!isPlainWord(key), "and this is none", key);

    if (!s_failed)
        std::printf("script text: OK\n");
    return s_failed ? 1 : 0;
}
