// [CHOSEN, not recovered] docs/music.md, "While he waits": what a mod and its levels can say of it, and who has the last word.
#include "../BF2/Game/Music/AmbienceBook.h"

#include <cmath>
#include <cstdio>

using namespace dice::hfe::ambience;

namespace {

int s_failed = 0;

void check(bool holds, const char* what)
{
    if (holds)
        return;
    ++s_failed;
    std::printf("FAILED: %s\n", what);
}

void lines()
{
    Book book;
    check(!book.now().there(), "nobody has said anything: it is as it was");
    check(book.say({ "loop", "sound/harbour.ogg", "0.6" }).empty() && book.say({ "loop", "sound\\wind.ogg" }).empty() && book.now().there(), "two that go on");
    check(book.now().loops.size() == 2 && book.now().loops[0].volume == 0.6f && book.now().loops[1].files == "sound/wind.ogg" && book.now().loops[1].volume == 1.0f, "their files and how loud");
    check(book.say({ "far", "sound/a.ogg, sound/b.ogg,", "0.4", "5", "14" }).empty() && book.now().far_.size() == 1 && book.now().far_[0].files == "sound/a.ogg,sound/b.ogg"
          && book.now().far_[0].least == 5.0f && book.now().far_[0].most == 14.0f, "several of which one comes now and then");
    check(book.say({ "far", "sound/c.ogg", "0.4", "20" }).empty() && book.now().far_[1].least == 20.0f && book.now().far_[1].most == 40.0f, "at least so many seconds, at most twice that");
    check(book.now().battle < 0.0f && book.say({ "battle", "30" }).empty() && std::fabs(book.now().battle - 0.3f) < 1e-6f, "how much of the battle is left");
    check(book.say({ "none" }).empty() && !book.now().there() && book.now().battle < 0.0f, "and none at all");
    check(book.now().comes == 1.5f && book.now().goes == 0.8f && book.say({ "fade", "4", "0" }).empty() && book.now().comes == 4.0f && book.now().goes == 0.0f, "in how many seconds it comes and goes");
}

void music()
{
    Book book;
    book.begins();
    check(!book.now().music.there(), "no music without a line");
    check(book.say({ "music", "sound/a.ogg, sound\\b.ogg", "0.7" }).empty() && book.now().music.files.size() == 2 && book.now().music.files[0] == "sound/a.ogg"
          && book.now().music.files[1] == "sound/b.ogg" && book.now().music.volume == 0.7f, "its files and how loud it is");
    check(!book.now().there(), "music alone is no ambience: the battle is heard as the player has it");
    check(book.say({ "musicFade", "5", "3", "8" }).empty() && book.now().music.comes == 5.0f && book.now().music.goes == 3.0f && book.now().music.crosses == 8.0f, "three times: it comes, it goes, one into the next");
    check(book.say({ "musicFade", "1", "2" }).empty() && book.now().music.comes == 1.0f && book.now().music.goes == 2.0f && book.now().music.crosses == 8.0f, "or the first two of them");
    check(book.say({ "musicDelay", "1.5" }).empty() && book.now().music.delay == 1.5f, "how long he waits for it");
    check(book.say({ "musicResume", "0" }).empty() && !book.now().music.resumes && book.say({ "musicResume", "1" }).empty() && book.now().music.resumes, "whether it goes on where it was");
    check(book.say({ "musicOrder", "random" }).empty() && book.now().music.byChance && book.say({ "musicOrder", "list" }).empty() && !book.now().music.byChance, "in which order");
    for (const std::vector<std::string>& bad : std::vector<std::vector<std::string>>{ { "music" }, { "music", "," }, { "music", "a.ogg", "3" }, { "music", "a.ogg", "1", "1" }, { "musicFade" }, { "musicFade", "1" },
                                                                                      { "musicFade", "1", "40" }, { "musicFade", "1", "2", "3", "4" }, { "musicDelay" }, { "musicDelay", "-1" }, { "musicResume", "yes" },
                                                                                      { "musicOrder", "best" }, { "fade", "1" }, { "fade", "1", "x" } })
        check(!book.say(bad).empty(), "what makes no sense is told");
    check(book.now().music.files.size() == 2 && book.now().music.comes == 1.0f && book.now().music.delay == 1.5f, "and changes nothing");
    check(book.say({ "music", "sound/c.ogg" }).empty() && book.now().music.files.size() == 1 && book.now().music.volume == 1.0f && book.now().music.comes == 1.0f, "another line for it takes the place of the first");
    book.levelSpeaks();
    check(book.say({ "musicDelay", "2" }).empty() && book.now().music.there(), "a level that only says how it is played has the piece of the mod");
    check(book.say({ "music", "sound/level.ogg" }).empty() && book.now().music.files.size() == 1 && book.now().music.files[0] == "sound/level.ogg" && book.now().music.comes == 1.0f && book.now().music.delay == 2.0f,
          "one with a piece of its own keeps how the mod wants them played");
    check(book.say({ "none" }).empty() && !book.now().music.there(), "and a level may have none");
    std::string nine = "1.ogg";
    for (int i = 2; i < 10; ++i)
        nine += "," + std::to_string(i) + ".ogg";
    check(!book.say({ "music", nine }).empty() && !book.now().music.there(), "no more than eight");
}

void battles()
{
    Ambience all;
    check(all.battleLeft(true, true) == 1.0f, "without anything the battle is as the player has it");
    all.music.files = { "a.ogg" };
    check(all.battleLeft(true, true) == 1.0f, "so it is under music");
    all.loops.resize(1);
    check(all.battleLeft(true, true) == 0.0f, "sounds of the map take its place");
    check(all.battleLeft(false, true) == 1.0f && all.battleLeft(false, false) == 1.0f, "unless he does not want to hear them");
    all.battle = 0.3f;
    check(all.battleLeft(true, true) == 0.3f && all.battleLeft(false, true) == 0.3f && all.battleLeft(false, false) == 1.0f, "what the map says holds while anything of it is heard");
}

void mistakes()
{
    Book book;
    for (const std::vector<std::string>& bad : std::vector<std::vector<std::string>>{ {}, { "loop" }, { "loop", " , " }, { "loop", "a.ogg", "2" }, { "loop", "a.ogg", "loud" }, { "loop", "my", "sound.ogg", "1" },
                                                                                       { "far", "a.ogg", "1", "0" }, { "far", "a.ogg", "1", "5", "9", "1" }, { "battle" }, { "battle", "200" }, { "wind", "a.ogg" } })
        check(!book.say(bad).empty(), "what makes no sense is told");
    check(!book.now().there(), "and changes nothing");
    for (int i = 0; i < 4; ++i)
        check(book.say({ "loop", "a.ogg" }).empty(), "four at once");
    check(!book.say({ "loop", "a.ogg" }).empty() && book.now().loops.size() == 4, "and no more");
}

void levels()
{
    Book book;
    book.begins();
    book.say({ "loop", "sound/of_the_mod.ogg" });
    book.say({ "far", "sound/far.ogg" });
    book.levelSpeaks();
    check(book.now().loops.size() == 1 && book.now().far_.size() == 1, "a level that says nothing has what the mod has for all of them");
    check(!book.say({ "loop" }).empty() && book.now().loops.size() == 1, "a mistake in it is not something that it says");
    check(book.say({ "loop", "sound/of_the_level.ogg" }).empty() && book.now().loops.size() == 1 && book.now().loops[0].files == "sound/of_the_level.ogg" && book.now().far_.empty(),
          "what a level says takes the place of all that the mod has said");
    check(book.say({ "far", "sound/gulls.ogg" }).empty() && book.now().loops.size() == 1 && book.now().far_.size() == 1, "and goes together with what it says next");
    book.begins();
    book.say({ "loop", "sound/of_the_mod.ogg" });
    book.levelSpeaks();
    check(book.say({ "none" }).empty() && !book.now().there(), "a level without any");
    book.begins();
    check(!book.now().there(), "the next level begins with nothing");
}

void pauses()
{
    Sound sound;
    sound.least = 5.0f;
    sound.most = 14.0f;
    check(pause(sound, 0.0) == 5.0 && pause(sound, 1.0) == 14.0 && pause(sound, 0.5) == 9.5 && pause(sound, 7.0) == 14.0, "between the two");
}

} // anonymous namespace

int main()
{
    lines();
    mistakes();
    levels();
    pauses();
    music();
    battles();
    std::printf(s_failed ? "ambience book: %d check(s) failed\n" : "ambience book: all checks passed\n", s_failed);
    return s_failed ? 1 : 0;
}
