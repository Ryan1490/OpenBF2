// [CHOSEN, not recovered] #15 #16 #21. No engine, network or game files.
#include "../BF2/Sound/SoundPolicy.h"
#include "../BF2/Game/Functions/FunctionBook.h"
#include <cstdio>

using namespace dice::hfe;
using namespace functions;
#define CHECK(x) do { ++checks; if (!(x)) { std::printf("FAIL line %d: %s\n", __LINE__, #x); return 1; } } while (0)
int main() {
    unsigned checks = 0;
    Book book;
    std::string why;
    soundpolicy::Session s;
    auto sync = [&](bool guest, bool welcome, bool level = false) {
        return s.update(book.has(AudioMix), book.on(AudioMix), guest, welcome, level);
    };
    CHECK(sync(false, false) && !s.active);
    CHECK(!sync(true, true) && !s.active);
    CHECK(!book.say(OfMod, "audio.mix", "nan", "test", why) && !book.has(AudioMix));
    s.request = 1;
    CHECK(sync(false, false) && s.active);
    CHECK(sync(true, false) && !s.active);
    CHECK(!sync(true, false) && !s.active);
    CHECK(sync(true, true) && s.active);
    const unsigned before = s.revision;
    CHECK(!sync(true, true) && s.revision == before);
    CHECK(sync(true, true, true) && s.revision == before + 1);
    CHECK(book.say(OfMod, "audio.mix", "0", "test", why));
    CHECK(sync(true, true) && !s.active);
    CHECK(book.say(OfMod, "audio.mix", "1", "test", why));
    s.request = 0;
    CHECK(!sync(false, false) && !s.active);
    s.request = -1;
    CHECK(sync(false, false) && s.active);
    CHECK(sync(true, false) && !s.active);
    CHECK(sync(true, true) && s.active);
    CHECK(sync(true, false, true) && !s.active);
    std::printf("sound policy: %u checks OK\n", checks);
    return 0;
}
