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
    static const std::vector<std::string> all = { "loop", "far", "battle", "none" };
    return all;
}

std::string Book::say(const std::vector<std::string>& words)
{
    const std::string what = words.empty() ? std::string() : words[0];
    Sound sound;
    float percent = 0.0f;
    if (what == "loop" || what == "far")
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
    if (m_ofLevel && !m_said)
        m_now = Ambience();
    m_said = m_said || m_ofLevel;
    if (what == "none")
        m_now = Ambience();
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

double pause(const Sound& sound, double lot) { return sound.least + (sound.most - sound.least) * (std::max)(0.0, (std::min)(1.0, lot)); }

} // namespace ambience
} // namespace hfe
} // namespace dice
