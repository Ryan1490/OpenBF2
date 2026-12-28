// [CHOSEN, not recovered] docs/retail-fixes.md, "A client reads the list of maps within its block": whole blocks, blocks cut short at every
// byte, and lengths that go past the end. Behind each block there is something that nobody may read.
#include "../BF2/Game/BlockReader.h"

#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

using dice::hfe::BlockReader;

namespace {

int s_failed = 0;

void check(bool holds, const char* what, int size)
{
    if (holds)
        return;
    ++s_failed;
    std::printf("FAILED: %s, %d bytes\n", what, size);
}

void put(std::vector<unsigned char>& block, unsigned short value)
{
    unsigned char bytes[2];
    std::memcpy(bytes, &value, 2);
    block.insert(block.end(), bytes, bytes + 2);
}

void put(std::vector<unsigned char>& block, const char* text)
{
    put(block, static_cast<unsigned short>(std::strlen(text)));
    block.insert(block.end(), text, text + std::strlen(text));
}

} // namespace

int main()
{
    std::vector<unsigned char> whole;
    put(whole, "strike_at_karkand");
    put(whole, "gpm_cq");
    put(whole, 64);
    const int size = static_cast<int>(whole.size());

    for (int cut = 0; cut <= size; ++cut)
    {
        std::vector<unsigned char> memory(whole.begin(), whole.begin() + cut);
        memory.insert(memory.end(), 70000, 'S');                    // longer than any length of 16 bits
        BlockReader block(memory.data(), static_cast<unsigned int>(cut));
        std::string name = "-", mode = "-";
        unsigned short players = 7;
        const bool named = block.read(name), played = named && block.read(mode), sized = played && block.read(players);
        check(named == (cut >= 19) && played == (cut >= 27) && sized == (cut == size), "what is whole is read, and nothing else", cut);
        check(name == (named ? "strike_at_karkand" : "-") && mode == (played ? "gpm_cq" : "-") && players == (sized ? 64 : 7),
              "a value stays as it was when there is no more", cut);
        if (sized)
            check(!block.read(players) && !block.read(name), "the end", cut);
    }

    std::vector<unsigned char> liar;
    put(liar, static_cast<unsigned short>(0xffff));
    liar.insert(liar.end(), 70000, 'S');
    BlockReader block(liar.data(), 40);
    std::string text = "-";
    check(!block.read(text) && text == "-", "a length that goes past the end", 40);

    BlockReader nothing(0, 12);
    check(!nothing.read(text), "no block at all", 12);

    if (s_failed)
        std::printf("%d FAILED\n", s_failed);
    else
        std::printf("map list block: all checks passed\n");
    return s_failed ? 1 : 0;
}
