// [CHOSEN, not recovered] See AmbienceEngine.h. With its lines for a .con: openbf2.deployAmbience.* Not recovered Battlefield 2 1.50 commands. Both images.
#include "../../Core/ConsoleObjectMacro.h"

#include "AmbienceEngine.h"
#include "MusicEngine.h"

#include "../Functions/ModLog.h"

#if !DEDICATED
#include "../GraphicsSettingsEngine.h"
#include "../../Core/System.h"
#include "../../IO/File/FileManager.h"
#include "../../Menu/Modern/ModernMenuHeard.h"
#include "../../Sound/BfSound.h"
#endif

#include <algorithm>
#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <map>
#include <memory>
#include <sstream>

namespace dice {
namespace hfe {
namespace ambience {

namespace {

Book s_book;
bool s_listens = false;

#if !DEDICATED
// How loud one of them is. It is made for a sound once and stays, as that sound does: the engine asks it for each piece that it plays.
struct Loud
{
    ScaleEvaluator scale;
    float          asked = 0.0f;
};

struct One
{
    std::string name;                       // how the engine calls it; empty: it is not there
    double      share = 0.0;                // 0 to 1: so loud while he waits
    double      next = 0.0;                 // of one from afar: when it comes again
};

struct State
{
    Ambience         played;                // as it was when it began
    std::vector<One> loops, far_;
    bool             on = false;
    double           level = 0.0;
} s;

// A piece of the music. It is there twice, for one that is alone goes into itself.
struct Piece
{
    std::string names[2];                   // how the engine calls it in each hand; empty: it cannot be played
    double      seconds = 0.0;
    bool        read = false;
};

struct Playing
{
    bool               dealt = false;       // the deck has what this level wants
    Deck               deck;
    std::vector<Piece> pieces;
    std::string        heard[2];            // what each hand has
    double             next = 0.0;          // when another file is read
} m;
double s_at = 0.0;
int    s_volume = 100;

double now() { return g_system ? g_system->getWallClockTime() : 0.0; }
double lot() { return std::rand() / static_cast<double>(RAND_MAX); }

ISound* loud(const std::string& name, double level)
{
    static std::map<std::string, std::unique_ptr<Loud> > s_all;
    ISound* const sound = name.empty() || !g_bfSound ? 0 : g_bfSound->getSound(name);
    if (!sound)
        return 0;
    std::unique_ptr<Loud>& one = s_all[name];
    if (!one)
        one.reset(new Loud);
    one->scale.m_scale = static_cast<float>(level);
    if (one->scale.m_sound != sound)
    {
        one->scale.m_sound = sound;
        sound->setVolumeEvaluator(&one->scale, &one->asked);
    }
    return sound;
}

void trace(const char* format, ...)
{
    static const bool s_told = std::getenv("OPENBF2_MENU_TRACE") != 0;
    if (!s_told)
        return;
    va_list all;
    va_start(all, format);
    std::vfprintf(stderr, format, all);
    va_end(all);
}

// From its file: some megabytes, which stay as they are and are decoded as they are heard. The engine lets them go between two levels.
void readPiece(std::size_t which)
{
    Piece& piece = m.pieces[which];
    const std::string& file = s_book.now().music.files[which];
    piece.read = true;
    for (int hand = 0; hand < 2; ++hand)
    {
        const std::string name = "openbf2.music" + std::to_string(hand) + ":" + file;
        if (!g_bfSound->getSound(name))
        {
            if (!io::fileManager || !io::fileManager->fileExists(file))         // it was told as the line was read
                return;
            g_bfSound->addMenuSound(name, file, 1.0f, false);
            if (ISound* const made = g_bfSound->getSound(name))
                made->getTemplate()->setVolumeGroup(1);                         // the music of the player, and not the effects of his menus
        }
        ISound* const sound = g_bfSound->getSound(name);
        if (!sound || !sound->getTemplate()->checkSampleAvailable(0))
        {
            // SoundFile::loadOgg: the original takes the files of one encoder alone, and says so nowhere.
            modlog::wrong("openbf2.deployAmbience.music: %s cannot be played. The game takes a .wav of 16 bits, or an .ogg of the encoder \"Xiph.Org libVorbis I 20030909\" (oggenc 1.0.1), and no other", file.c_str());
            return;
        }
        piece.names[hand] = name;
        const float* const parts = static_cast<const float*>(sound->getSampleInfo(0));      // before its loop, the loop, after it
        piece.seconds = parts ? parts[0] + parts[1] + parts[2] : 0.0;
    }
    trace("Ambience: %s is %.1f s long\n", file.c_str(), piece.seconds);
}

void hush()
{
    for (const std::string& name : m.heard)
        if (!name.empty() && g_bfSound)
            g_bfSound->stopSound(name);
    m = Playing();
}

// `waits`: he does, and wants to hear it.
void musicFrame(double time, double step, bool waits)
{
    const Music& music = s_book.now().music;
    if (!m.dealt)
    {
        m.dealt = true;
        m.deck.begin(music);
        m.pieces.resize(music.files.size());
    }
    if (!music.there() || !g_bfSound)
        return;
    const float mine = hfe::music::ofPages();
    // The first one as he begins to wait and the others a second apart, so that no picture stands still for all of them.
    for (std::size_t i = 0; waits && time >= m.next && i < m.pieces.size(); ++i)
        if (!m.pieces[i].read)
        {
            readPiece(i);
            m.next = time + 1.0;
        }
    std::vector<double> lengths;
    for (const Piece& piece : m.pieces)
        lengths.push_back(piece.seconds);
    bool over[2];
    for (int i = 0; i < 2; ++i)
    {
        ISound* const sound = m.heard[i].empty() ? 0 : g_bfSound->getSound(m.heard[i]);
        over[i] = m.deck.hand(i).piece >= 0 && !(sound && sound->isPlaying());
    }
    m.deck.frame(step, waits && mine > 0.0f, lengths, over, lot());
    for (int i = 0; i < 2; ++i)
    {
        const Deck::Hand& hand = m.deck.hand(i);
        if ((hand.stops || hand.starts) && !m.heard[i].empty())
        {
            g_bfSound->stopSound(m.heard[i]);
            m.heard[i].clear();
        }
        if (hand.starts)
        {
            Piece& piece = m.pieces[hand.piece];
            if (!piece.read)
                readPiece(hand.piece);
            m.heard[i] = piece.names[i];
            if (ISound* const sound = loud(m.heard[i], mine * hand.loud))
                sound->playFrom(static_cast<float>(hand.at));
            trace("Ambience: %s from %.1f s in hand %d\n", music.files[hand.piece].c_str(), hand.at, i);
        }
        else
            loud(m.heard[i], mine * hand.loud);
    }
}

void silence()
{
    for (const One& one : s.loops)
        if (!one.name.empty() && g_bfSound)
            g_bfSound->stopSound(one.name);
    s = State();
}

void begin()
{
    s = State();
    s.played = s_book.now();
    s.on = true;
    for (const Sound& sound : s.played.loops)
    {
        One one;
        one.name = modern::heard::known(sound.files, 1.0, true);
        one.share = sound.volume;
        if (loud(one.name, 0.0))
            g_bfSound->playSound(one.name);
        s.loops.push_back(one);
    }
    for (const Sound& sound : s.played.far_)            // none of them at once
    {
        One one;
        one.next = now() + 0.3 * sound.least + pause(sound, lot()) * lot();
        s.far_.push_back(one);
    }
    trace("Ambience: %d that go on, %d from afar, %.0f %% of the battle\n", static_cast<int>(s.loops.size()), static_cast<int>(s.far_.size()), 100.0 * s.played.battle);
}
#endif

class Line : public ConsoleObjectBaseImpl
{
public:
    explicit Line(const std::string& what) : m_what(what), m_name("deployAmbience." + what)
    {
        m_objectName = "openbf2";
        m_functionName = m_name.c_str();
        m_access = 1;
        m_category = 0;
        m_type = 0;
        m_minNoArgs = 0;
        m_maxNoArgs = 6;
        m_returnType = "void";
        m_hasReturnValue = false;
        m_isDynamic = false;
        m_argCount = 0;
        for (int i = 0; i < 10; ++i)
        {
            m_args[i] = 0;
            m_argTypes[i] = "std::string";
            m_argNeedsConversion[i] = 0;
        }
    }
    bool isObjectActive() const override { return true; }
    void executeObjectMethod() override
    {
        std::vector<std::string> words(1, m_what);
        for (int i = 0; i < m_argCount && i < 10; ++i)
            words.push_back(*m_args[i]);
        static const bool s_tests = std::getenv("OPENBF2_CONSOLE_LINES") != 0;         // for trials of the engine itself
        const std::string why = s_listens || s_tests ? s_book.say(words) : std::string("this is for the Init.con of a map, or for OpenBF2/GameLogic.con of a mod");
        const bool named = m_what == "loop" || m_what == "far" || m_what == "music";
        if (!why.empty())
            modlog::wrong("%s: openbf2.%s: %s", modlog::where().c_str(), m_name.c_str(), why.c_str());
#if !DEDICATED
        if (s_tests && !s_listens)
            hush();
        std::istringstream files(why.empty() && words.size() > 1 && named ? words[1] : std::string());
        for (std::string one; std::getline(files, one, ',');)
        {
            const std::size_t from = one.find_first_not_of(" \t"), to = one.find_last_not_of(" \t");
            if (from != std::string::npos && io::fileManager && !io::fileManager->fileExists(one.substr(from, to - from + 1)))
                modlog::wrong("%s: openbf2.%s: there is no %s", modlog::where().c_str(), m_name.c_str(), one.substr(from, to - from + 1).c_str());
        }
#endif
    }
    std::string getReturnValueAsString() const override { return std::string(); }
    BF2_CC_COMMON_HOOKS

private:
    std::string m_what, m_name;
};

} // anonymous namespace

void levelBegins()
{
#if !DEDICATED
    silence();
    hush();
#endif
    s_book.begins();
    s_listens = true;
}

void levelSpeaks() { s_book.levelSpeaks(); }
void levelScriptsRan() { s_listens = false; }

#if !DEDICATED

bool  hasMusic() { return s_book.now().music.there(); }
float battle() { return s_book.now().battleLeft(s_volume > 0, music::ofPages() > 0.0f); }
int   volume() { return s_volume; }
void  setVolume(int percent) { s_volume = (std::max)(0, (std::min)(100, percent)); }

void frame(bool waits)
{
    const double time = now(), step = (std::max)(0.0, (std::min)(0.1, time - s_at));
    s_at = time;
    const bool ready = g_bfSound && !graphics::levelLoading(), on = waits && ready && s_volume > 0 && s_book.now().there();
    if (ready || !m.heard[0].empty() || !m.heard[1].empty())
        musicFrame(time, step, waits && ready);
    const double seconds = on ? s_book.now().comes : s_book.now().goes, moved = seconds > 0.0 ? step / seconds : 1.0;
    s.level = (std::max)(0.0, (std::min)(1.0, s.level + (on ? moved : -moved)));
    if (on && !s.on)
        begin();
    if (!s.on)
        return;
    if (s.level <= 0.0 && !on)
    {
        silence();
        return;
    }
    const double all = 0.01 * s_volume * s.level * s.level * (3.0 - 2.0 * s.level);
    for (const One& one : s.loops)
        loud(one.name, all * one.share);
    for (std::size_t i = 0; i < s.far_.size(); ++i)
    {
        One& one = s.far_[i];
        if (on && time >= one.next)
        {
            const Sound& from = s.played.far_[i];
            one.next = time + pause(from, lot());
            one.name = modern::heard::known(from.files, 1.0);
            one.share = from.volume * (0.7 + 0.3 * lot());
            if (ISound* const sound = loud(one.name, all * one.share))
            {
                sound->setSide(static_cast<float>(1.4 * lot() - 0.7));
                g_bfSound->playSound(one.name);
                trace("Ambience: %s, the next one in %.1f s\n", from.files.c_str(), one.next - time);
            }
        }
        loud(one.name, all * one.share);            // they go with the rest as he comes in
    }
}

#endif

// Handed to the console registry by ModuleBF2::init (Core/ModuleRegistry.cpp).
ConsoleObjectList& consoleObjects()
{
    static ConsoleObjectList list;
    static std::vector<std::unique_ptr<Line> > made;
    if (made.empty())
        for (const std::string& what : Book::lines())
        {
            made.push_back(std::unique_ptr<Line>(new Line(what)));
            list.push_back(made.back().get());
        }
    return list;
}

} // namespace ambience
} // namespace hfe
} // namespace dice
