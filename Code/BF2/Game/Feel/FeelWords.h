// [CHOSEN, not recovered] docs/camera-shake.md. How the words behind a line of a component of this folder are read: numbers within bounds, and what is said about one that is not.
#ifndef GAME_FEEL_FEELWORDS_H
#define GAME_FEEL_FEELWORDS_H

#include <cmath>
#include <cstdlib>
#include <sstream>
#include <string>
#include <vector>

namespace dice {
namespace hfe {
namespace feel {

typedef std::vector<std::string> Words;

namespace said {

inline float within(float value, float least, float most) { return value < least ? least : value > most ? most : value; }

inline bool numbers(const Words& words, std::size_t count, float least, float most, float* out, std::string& complaint)
{
    if (words.size() != count)
        return complaint = count == 1 ? "it takes one number" : "it takes " + std::to_string(count) + " numbers", false;
    for (std::size_t i = 0; i < count; ++i)
    {
        char*        end = 0;
        const double value = std::strtod(words[i].c_str(), &end);
        if (words[i].empty() || *end || !std::isfinite(value))
            return complaint = "'" + words[i] + "' is no number", false;
        if (value < least || value > most)
        {
            std::ostringstream text;
            text << words[i] << " is not within " << least << " and " << most;
            return complaint = text.str(), false;
        }
        out[i] = static_cast<float>(value);
    }
    return true;
}

inline bool one(const Words& words, float least, float most, float& value, std::string& complaint)
{
    float read = 0.0f;
    if (!numbers(words, 1, least, most, &read, complaint))
        return false;
    value = read;
    return true;
}

inline bool rising(const Words& words, float most, float& first, float& second, const char* what, std::string& complaint)
{
    float read[2];
    if (!numbers(words, 2, 0.0f, most, read, complaint))
        return false;
    if (read[0] > read[1])
        return complaint = what, false;
    first = read[0];
    second = read[1];
    return true;
}

inline bool onOff(const Words& words, bool& value, std::string& complaint)
{
    float read = 0.0f;
    if (!numbers(words, 1, 0.0f, 1.0f, &read, complaint))
        return false;
    value = read != 0.0f;
    return true;
}

const char* const kRadius = "the first radius is the one of all its power, and no greater than the second";
const char* const kUnknown = "there is no such line";

} // namespace said
} // namespace feel
} // namespace hfe
} // namespace dice

#endif // GAME_FEEL_FEELWORDS_H
