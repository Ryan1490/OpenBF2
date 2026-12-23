// [CHOSEN, not recovered] See MusicEngine.h.
#include "../../Core/BuildConfig.h"

#if !DEDICATED

#include "MusicEngine.h"

#include "../GraphicsSettingsEngine.h"
#include "../Main/BF2Engine.h"
#include "../Pages/PagesEngine.h"
#include "../../Core/System.h"
#include "../../IO/File/FileManager.h"
#include "../../Sound/BfSound.h"
#include "../../Sound/BfSound/MusicPlayer.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>

namespace dice {
namespace hfe {

extern BF2Engine* bf2Engine;

namespace music {

namespace {

const char kRules[] = "Menu/Music.con";         // of the mod
const int kGroup = 1;                           // of BfSound: music
const float kAway = 2.5f;                       // seconds in which a piece goes away

struct State
{
    bool               read = false;
    std::vector<Piece> book;
    int                moment = -1;             // of what is played, -1: nothing of ours
    std::string        file, last[MomentCount];
    bool               going = false;           // it is being faded out
    double             goneAt = 0.0;
    bool               menuAfter = false;       // then the menu has its own
    bool               left = false;            // the piece of this way back has been begun
    // The volume of the group belongs to the player. While something of ours is played it is that of the piece as well.
    float              factor = 1.0f, own = -1.0f, given = -1.0f;
} s;

double now() { return g_system ? g_system->getWallClockTime() : 0.0; }

void read()
{
    if (s.read)
        return;
    s.read = true;
    s.book.clear();
    io::IStream* const file = io::fileManager && io::fileManager->fileExists(kRules)
                            ? io::fileManager->open(kRules, io::FILEMODE_READ, static_cast<io::FileAccess>(0), 0) : 0;
    if (!file)
        return;
    std::string text(static_cast<std::size_t>((std::min)(65536, (std::max)(0, static_cast<int>(file->getAvailableBytes())))), '\0');
    if (!text.empty())
        text.resize(file->read(&text[0], static_cast<unsigned int>(text.size())));
    file->release();
    std::vector<std::string> wrong;
    s.book = readBook(text, &wrong);
    for (const std::string& line : wrong)
        std::fprintf(stderr, "Music: %s, line %s\n", kRules, line.c_str());
}

// What the player has chosen for the music of our pages; that of the menu and of the loading page is as loud as he has it in the game.
float ofPages()
{
    static const int s_setting = graphics::settingNamed("music.pages");
    const std::string chosen = graphics::value(s_setting);
    return chosen == "never" ? 0.0f : chosen == "low" ? 0.45f : chosen == "high" ? 1.0f : 0.75f;
}

void loudness()
{
    if (!g_bfSound)
        return;
    const float is = g_bfSound->getVolumeForGroup(kGroup);
    if (s.own < 0.0f || std::fabs(is - s.given) > 0.002f)       // he, or a page of ours, has changed it meanwhile
        s.own = is;
    s.given = s.own * s.factor;
    if (std::fabs(is - s.given) > 0.002f)
        g_bfSound->setVolumeForGroup(kGroup, s.given);
}

void handBack()
{
    if (g_bfSound && s.own >= 0.0f && std::fabs(g_bfSound->getVolumeForGroup(kGroup) - s.given) <= 0.002f)
        g_bfSound->setVolumeForGroup(kGroup, s.own);
    s.own = s.given = -1.0f;
    s.factor = 1.0f;
}

void tell(const char* what)
{
    static const bool s_tells = std::getenv("OPENBF2_MENU_TRACE") != 0;
    if (s_tells)
        std::fprintf(stderr, "Music: %s, %s\n", what, s.file.empty() ? "silence" : s.file.c_str()), std::fflush(stderr);
}

// false: nothing is to be heard, for the mod says so or its file is not there.
bool starts(const Piece& piece, Moment moment, float factor)
{
    handBack();
    s.moment = moment;
    s.going = false;
    s.file = fileOf(piece, static_cast<unsigned int>(std::rand()), s.last[moment]);
    s.last[moment] = s.file;
    if (s.file.empty() || !g_bfSound || !g_bfSound->engine())
    {
        tell(momentName(moment));
        return false;
    }
    if (!io::fileManager || !io::fileManager->fileExists(s.file))
    {
        std::fprintf(stderr, "Music: %s is not there\n", s.file.c_str()), std::fflush(stderr);
        s.file.clear();
        return false;
    }
    s.factor = piece.volume * factor;
    loudness();
    const bool loaded = g_bfSound->loadMusic(s.file);
    if (loaded)
        g_bfSound->engine()->playMusic();
    tell(momentName(moment));
    return loaded;
}

void goes(bool menuAfter)
{
    if (s.moment < 0 || s.going)
        return;
    if (g_bfSound && g_bfSound->engine() && !s.file.empty())
        g_bfSound->engine()->stopMusic(kAway);
    s.going = true;
    s.menuAfter = menuAfter;
    s.goneAt = now() + (s.file.empty() ? 0.0 : kAway);
}

} // anonymous namespace

bool plays(Moment moment, const std::string& level)
{
    if (!pages::feature("music"))
        return false;
    // The menu is there again, and the piece of the way back is still heard: it goes away first (frame).
    if (moment == InMenu && s.moment == OnLeaving)
    {
        goes(true);
        return true;
    }
    read();
    handBack();
    s.moment = -1;
    const Piece* const piece = pieceFor(s.book, moment, std::string(), level);
    if (!piece)
        return false;
    if (g_bfSound && g_bfSound->engine() && piece->files.empty())
        g_bfSound->engine()->stopMusic(0.0f);
    starts(*piece, moment, 1.0f);
    return true;
}

void frame(bool leaves, bool waits, const std::string& army, const std::string& level)
{
    if (!pages::feature("music"))
        return;
    if (s.moment >= 0)
        loudness();
    if (s.going && now() >= s.goneAt)
    {
        const bool menu = s.menuAfter;
        handBack();
        s.moment = -1;
        s.going = s.menuAfter = false;
        s.file.clear();
        if (menu && bf2Engine && bf2Engine->getMusicPlayer())
            bf2Engine->getMusicPlayer()->menuAgain();
    }
    const bool again = leaves && s.left;        // one for each way back: the menu may be there before that page has gone
    s.left = leaves;
    const Moment wanted = again ? MomentCount : leaves ? OnLeaving : waits ? OnSpawn : MomentCount;
    if (wanted == MomentCount)
    {
        if (s.moment == OnSpawn)
            goes(false);
        return;
    }
    if (s.moment == wanted && !s.going)
        return;
    read();
    const float loud = ofPages();
    const Piece* const piece = loud > 0.0f ? pieceFor(s.book, wanted, army, level) : 0;
    if (!piece)
    {
        if (s.moment == OnSpawn)
            goes(false);
        return;
    }
    starts(*piece, wanted, loud);
}

void stopped(float seconds)
{
    if (s.moment < 0)
        return;
    s.going = true;
    s.menuAfter = false;
    s.goneAt = now() + seconds;
}

std::string state()
{
    read();
    return std::to_string(s.book.size()) + " lines in " + kRules + "; " + (s.moment < 0 ? std::string("nothing of ours is played") : std::string(momentName(s.moment)) + ": "
         + (s.file.empty() ? "silence" : s.file) + (s.going ? ", going away" : ""));
}

} // namespace music
} // namespace hfe
} // namespace dice

#endif // !DEDICATED
