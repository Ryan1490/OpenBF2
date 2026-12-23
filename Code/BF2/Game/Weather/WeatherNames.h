// [CHOSEN, not recovered] docs/weather.md. Which material of a mod is snow, mud or a puddle. Every mod gives them numbers of its own (its
// snow is 114 in Aix_Extended, 116 in Forgotten Hope 2, 187 in Project Reality), so they are found by their names.

#ifndef GAME_WEATHER_WEATHERNAMES_H
#define GAME_WEATHER_WEATHERNAMES_H

#include <cctype>
#include <string>
#include <vector>

namespace dice {
namespace hfe {
namespace weather {

struct NamedMaterial
{
    std::string name;                       // in small letters
    int  number;
    int  pairs;                             // how many other materials the mod has something for on it
    bool steps;                             // soles are one of them
};

// The first of `said`, the names that the mod itself gives, that there is; else the first of `usual`. Else, of all that have `word` in their
// name and are no thing that drives or flies, the one that the mod has done most for: with steps, then with the most pairs. -1: none.
inline int materialCalled(const std::vector<NamedMaterial>& all, const std::vector<std::string>& said, const std::vector<std::string>& usual,
                          const std::string& word)
{
    for (const std::vector<std::string>* names : { &said, &usual })
        for (std::string name : *names)
        {
            for (char& letter : name)
                letter = static_cast<char>(std::tolower(static_cast<unsigned char>(letter)));
            for (const NamedMaterial& one : all)
                if (one.name == name)
                    return one.number;
        }
    if (word.empty())
        return -1;
    static const char* const things[] = { "mobile", "armor", "armour", "tank", "vehicle", "truck", "plane", "heli", "ball", "bullet", "shell",
                                          "missile", "explo", "blast", "suit", "camo" };
    const NamedMaterial* best = 0;
    for (const NamedMaterial& one : all)
    {
        bool ground = one.name.find(word) != std::string::npos;
        for (const char* thing : things)
            ground = ground && one.name.find(thing) == std::string::npos;
        if (ground && (!best || one.steps > best->steps || (one.steps == best->steps && one.pairs > best->pairs)))
            best = &one;
    }
    return best ? best->number : -1;
}

} // namespace weather
} // namespace hfe
} // namespace dice

#endif // GAME_WEATHER_WEATHERNAMES_H
