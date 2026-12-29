// [CHOSEN, not recovered] See AmbienceBook.h.
#include "AmbienceBook.h"

#include <algorithm>
#include <cstdlib>

namespace dice {
namespace hfe {
namespace ambience {

namespace {

bool number(const std::string& text, float least, float most, float& value)
{
    char* end = 0;
    const double read = text.empty() ? -1.0 : std::strtod(text.c_str(), &end);
    if (text.empty() || !end || *end || !(read >= least) || !(read <= most))
        return false;
    value = static_cast<float>(read);
    return true;
}

// Without spaces around the commas, and without empty ones.
std::string filesOf(const std::string& text)
{
    std::string all, one;
    for (std::size_t i = 0; i <= text.size(); ++i)
        if (i < text.size() && text[i] != ',')
            one += text[i] == '\\' ? '/' : text[i];
        else
        {
            const std::size_t from = one.find_first_not_of(" \t\""), to = one.find_last_not_of(" \t\"");
            if (from != std::string::npos)
                all += (all.empty() ? "" : ",") + one.substr(from, to - from + 1);
            one.clear();
        }
    return all;
}

} // anonymous namespace

void Book::begins()
{
    m_now = Ambience();
    m_ofLevel = m_said = false;
}

void Book::levelSpeaks()
{
    m_ofLevel = true;
    m_said = false;
}

const std::vector<std::string>& Book::lines()
{
    static const std::vector<std::string> all = { "loop", "far", "fade", "battle", "none", "music", "musicFade", "musicDelay", "musicResume", "musicOrder" };
    return all;
}

std::string Book::say(const std::vector<std::string>& words)
{
    const std::string what = words.empty() ? std::string() : words[0];
    Sound sound;
    float percent = 0.0f, comes = 0.0f, goes = 0.0f, crosses = m_now.music.crosses;
    // How it is played: that takes nothing away from what is played.
    if (what == "fade" || what == "musicFade")
    {
        const bool music = what == "musicFade";
        if (words.size() < 3 || words.size() > (music ? 4u : 3u) || !number(words[1], 0.0f, 30.0f, comes) || !number(words[2], 0.0f, 30.0f, goes) || (words.size() > 3 && !number(words[3], 0.0f, 30.0f, crosses)))
            return music ? "seconds, 0 to 30: it comes, it goes, and one goes into the next, as in: openbf2.deployAmbience.musicFade 3 2 4" : "seconds, 0 to 30: they come, they go, as in: openbf2.deployAmbience.fade 1.5 0.8";
        (music ? m_now.music.comes : m_now.comes) = comes;
        (music ? m_now.music.goes : m_now.goes) = goes;
        m_now.music.crosses = crosses;
        return std::string();
    }
    if (what == "musicDelay")
        return words.size() == 2 && number(words[1], 0.0f, 60.0f, m_now.music.delay) ? std::string() : std::string("seconds, 0 to 60");
    if (what == "musicResume" || what == "musicOrder")
    {
        const bool order = what == "musicOrder";
        const std::string how = words.size() == 2 ? words[1] : std::string();
        if (how != (order ? "list" : "0") && how != (order ? "random" : "1"))
            return order ? "list or random" : "1: the next time it goes on where it was; 0: from the top";
        (order ? m_now.music.byChance : m_now.music.resumes) = how == (order ? "random" : "1");
        return std::string();
    }
    Music pieces = m_now.music;
    if (what == "music")
    {
        pieces.files.clear();
        pieces.volume = 1.0f;
        const std::string files = words.size() > 1 ? filesOf(words[1]) : std::string();
        for (std::size_t from = 0; from < files.size();)
        {
            const std::size_t to = (std::min)(files.find(',', from), files.size());
            pieces.files.push_back(files.substr(from, to - from));
            from = to + 1;
        }
        if (pieces.files.empty() || (words.size() > 2 && !number(words[2], 0.0f, 1.0f, pieces.volume)))
            return "a file of the mod, or several with commas, and how loud, 0 to 1, as in: openbf2.deployAmbience.music sound/waiting.ogg 0.7";
        if (words.size() > 3)
            return "too many words; a file with a space in its name stands between quotes";
        if (pieces.files.size() > kMostPieces)
            return "no more than " + std::to_string(kMostPieces);
    }
    else if (what == "loop" || what == "far")
    {
        const bool loops = what == "loop";
        sound.files = words.size() > 1 ? filesOf(words[1]) : std::string();
        if (sound.files.empty() || (words.size() > 2 && !number(words[2], 0.0f, 1.0f, sound.volume)))
            return "a file of the mod, or several with commas, and how loud, 0 to 1, as in: openbf2.deployAmbience." + what + " sound/harbour.ogg 0.5";
        if (!loops && ((words.size() > 3 && !number(words[3], 0.5f, 600.0f, sound.least)) || (words.size() > 4 && !number(words[4], 0.5f, 600.0f, sound.most))))
            return "seconds until the next one, from and to, 0.5 to 600, as in: openbf2.deployAmbience.far sound/shot1.ogg,sound/shot2.ogg 0.4 5 14";
        if (words.size() > (loops ? 3u : 5u))
            return "too many words; a file with a space in its name stands between quotes";
        sound.most = (std::max)(words.size() == 4 ? 2.0f * sound.least : sound.most, sound.least);
    }
    else if (what == "battle")
    {
        if (words.size() != 2 || !number(words[1], 0.0f, 100.0f, percent))
            return "percent, 0 to 100";
    }
    else if (what != "none")
        return "there is no such line";
    if ((m_ofLevel && !m_said) || what == "none")
    {
        m_now.loops.clear();
        m_now.far_.clear();
        m_now.music.files.clear();
        m_now.battle = -1.0f;
    }
    m_said = m_said || m_ofLevel;
    if (what == "none")
        return std::string();
    if (what == "music")
        m_now.music = pieces;
    else if (what == "battle")
        m_now.battle = 0.01f * percent;
    else
    {
        std::vector<Sound>& all = what == "loop" ? m_now.loops : m_now.far_;
        if (all.size() >= (what == "loop" ? kMostLoops : kMostFar))
            return "no more than " + std::to_string(what == "loop" ? kMostLoops : kMostFar);
        all.push_back(sound);
    }
    return std::string();
}

float Ambience::battleLeft(bool sounds, bool pieces) const
{
    const bool heard = sounds && there();
    if (!heard && !(pieces && music.there()))
        return 1.0f;
    return battle >= 0.0f ? battle : heard ? 0.0f : 1.0f;
}

double pause(const Sound& sound, double lot) { return sound.least + (sound.most - sound.least) * (std::max)(0.0, (std::min)(1.0, lot)); }

} // namespace ambience
} // namespace hfe
} // namespace dice
