// [CHOSEN, not recovered] docs/music.md: what a mod can write in Menu/Music.con, and which piece is played.
#include "../BF2/Game/Music/MusicBook.h"

#include <cstdio>

using namespace dice::hfe::music;

namespace {

int g_failures = 0;

void check(bool good, const char* what)
{
    if (!good)
    {
        ++g_failures;
        std::printf("FAILED: %s\n", what);
    }
}

void lines()
{
    std::vector<std::string> wrong;
    const std::vector<Piece> book = readBook("rem our music\r\n"
                                             "Music.play menu \"sound/one.ogg\",sound/two.ogg 0.8\r\n"
                                             "music.PLAY spawn sound/wait.ogg\n"
                                             "Music.play spawn.US sound/us.ogg 3\n"
                                             "Music.play spawn@Dalian_Plant sound/dalian.ogg\n"
                                             "Music.play spawn.us@dalian_plant sound/both.ogg\n"
                                             "Music.none load\n"
                                             "Combat.loss 1 0 0\n\n", &wrong);
    check(book.size() == 6 && wrong.empty(), "six lines, and what is not about music is somebody else's");
    const Piece* const menu = pieceFor(book, InMenu, "", "");
    check(menu && menu->files.size() == 2 && menu->files[0] == "sound/one.ogg" && menu->files[1] == "sound/two.ogg" && menu->volume == 0.8f, "two files and a volume");
    check(pieceFor(book, OnSpawn, "ch", "wake") && pieceFor(book, OnSpawn, "ch", "wake")->files[0] == "sound/wait.ogg", "for everybody, everywhere");
    check(pieceFor(book, OnSpawn, "us", "wake")->files[0] == "sound/us.ogg" && pieceFor(book, OnSpawn, "US", "wake")->volume == 1.0f, "for an army, and no louder than loud");
    check(pieceFor(book, OnSpawn, "ch", "DALIAN_plant")->files[0] == "sound/dalian.ogg", "for a level");
    check(pieceFor(book, OnSpawn, "us", "dalian_plant")->files[0] == "sound/both.ogg", "for both, which is before each of them");
    check(pieceFor(book, OnLoading, "us", "wake") && pieceFor(book, OnLoading, "us", "wake")->files.empty(), "silence is something that is said");
    check(!pieceFor(book, OnLeaving, "us", "wake") && !pieceFor(std::vector<Piece>(), InMenu, "", ""), "of what is not said the game knows best");
}

void mistakes()
{
    std::vector<std::string> wrong;
    const std::vector<Piece> book = readBook("Music.play\nMusic.play dance a.ogg\nMusic.play menu\nMusic.play menu ,,\nMusic.play menu. a.ogg\nMusic.play menu@ a.ogg\nMusic.stop menu\n"
                                             "Music.play menu a.ogg\nMusic.play menu b.ogg\n", &wrong);
    check(wrong.size() == 7 && wrong[0].compare(0, 3, "1: ") == 0 && wrong[6].compare(0, 3, "7: ") == 0, "each mistake is told with its line, and nothing stops");
    check(book.size() == 1 && book[0].files[0] == "b.ogg", "the last line counts");
    check(readBook("").empty() && readBook("Music.play x y").empty(), "no file, no music, and nobody has to listen to what is wrong");
}

void lots()
{
    Piece piece;
    check(fileOf(piece, 5, "").empty(), "silence has no file");
    piece.files.push_back("a");
    check(fileOf(piece, 5, "a") == "a", "a single one is played again");
    piece.files.push_back("b");
    piece.files.push_back("c");
    check(fileOf(piece, 0, "") == "a" && fileOf(piece, 1, "") == "b" && fileOf(piece, 5, "") == "c", "any of them");
    bool twice = false;
    for (unsigned int i = 0; i < 9; ++i)
        for (const char* const last : { "a", "b", "c" })
            twice = twice || fileOf(piece, i, last) == last;
    check(!twice, "but never the same one twice");
}

} // anonymous namespace

int main()
{
    lines();
    mistakes();
    lots();
    std::printf(g_failures ? "music_book: %d check(s) failed\n" : "music_book: all well\n", g_failures);
    return g_failures != 0;
}
