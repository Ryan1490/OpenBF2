// [CHOSEN, not recovered] See FlagWords.h.
#include "FlagWords.h"

#include "MapDescription.h"

namespace dice {
namespace hfe {
namespace mapinfo {

namespace {

// "32" and "SP32", the part of a flag's name that says for how many players its layout is.
bool saysSize(const std::string& part)
{
    const std::string rest = lower(part.substr(0, 2)) == "sp" ? part.substr(2) : part;
    return !rest.empty() && rest.find_first_not_of("0123456789") == std::string::npos;
}

// "Porte_Avion" of "CPNAME_BI_32_Porte_Avion", "NorthBase" of "16_WakeIsland_2007_CP_NorthBase": what is before it names the level and the size.
std::string ownPart(const std::string& flag)
{
    const std::size_t mark = lower(flag).find("_cp_");
    if (mark != std::string::npos && mark + 4 < flag.size())
        return flag.substr(mark + 4);
    std::size_t begin = 0, end;
    while ((end = flag.find('_', begin)) != std::string::npos && end + 1 < flag.size())
    {
        const std::string part = lower(flag.substr(begin, end - begin));
        if (part.size() > 3 && part != "cpname" && !saysSize(part))
            break;
        begin = end + 1;
    }
    return flag.substr(begin);
}

} // anonymous namespace

bool isFlagKey(const std::string& key)
{
    const std::string plain = lower(key);
    return plain.find(' ') == std::string::npos && (plain.compare(0, 7, "cpname_") == 0 || plain.find("_cpname_") != std::string::npos || plain.find("_cp_") != std::string::npos);
}

// The word for a flag. The layouts for a match against bots often ask for one that no text has, "CPNAME_DP_SP32_mainentrance". The same flag stands in
// another layout of the level, and the text of that one says it: "CPNAME_DP_32_mainentrance".
std::string flagName(const std::string& flag, const std::function<std::string(const std::string& key, const std::string& otherwise)>& text)
{
    std::string told = text(flag, "");
    for (std::size_t begin = 0, end; told.empty() && (end = flag.find('_', begin)) != std::string::npos; begin = end + 1)
        if (saysSize(flag.substr(begin, end - begin)))
            for (const char* const size : { "64", "32", "16", "SP16", "SP32", "SP64" })
                if (told.empty())
                    told = text(flag.substr(0, begin) + size + flag.substr(end), "");
    if (!told.empty())
        return told;
    told = titleOf(ownPart(flag));
    for (std::size_t i = told.size(); i-- > 1;)             // "NorthBase"
        if (told[i] >= 'A' && told[i] <= 'Z' && told[i - 1] >= 'a' && told[i - 1] <= 'z')
            told.insert(i, 1, ' ');
    return told;
}

} // namespace mapinfo
} // namespace hfe
} // namespace dice
