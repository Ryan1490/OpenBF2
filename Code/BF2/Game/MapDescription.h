// [CHOSEN, not recovered] Info/map.con: the few things about a level that its own files do not tell. Retail has them in an
// XML file (.desc) that must also repeat the modes, sizes and bots of the level. docs/maps.md
//
// Plain text in and out, no engine: Code/Tests/map_description.cpp

#ifndef GAME_MAPDESCRIPTION_H
#define GAME_MAPDESCRIPTION_H

#include <map>
#include <string>
#include <vector>

namespace dice {
namespace hfe {
namespace mapinfo {

struct Hidden
{
    std::string mode;
    int         size;                       // 0: every size
};

struct Description
{
    Description() : night(false), nightTold(false) {}

    std::string name, text, music;          // UTF-8; empty when the file does not say
    std::map<std::string, std::string> goals;   // by mode, in lower case
    bool        night, nightTold;
    std::vector<Hidden> hides;
    std::map<std::string, std::vector<std::string> > routes;    // by mode: the flags in the order in which they are taken
    std::vector<std::string> noVehicles;    // that the map card leaves out, in lower case
};

// Takes the text of a map.con. Lines that cannot be used are left out and named in `complaints`.
void read(const std::string& text, Description& map, std::vector<std::string>& complaints);
bool hidden(const Description& map, const std::string& mode, int size);

// Localization/maps.<language>.txt of a mod: every text of all its levels in one language, "dalian_plant.text | ...".
typedef std::map<std::string, std::string> Texts;
void readTexts(const std::string& text, Texts& texts, std::vector<std::string>& complaints);
void translate(const std::string& level, const Texts& texts, Description& map);
std::string missingTexts(const std::string& level, const Description& map, const Texts& texts);     // lines to be filled

// What the names of the files in a level's archive tell.
struct Layout
{
    std::string mode;                       // in lower case
    int         size;
    bool        bots;                       // it has strategic areas: the game ends while it loads bots without them
};
std::vector<Layout> layoutsOf(const std::vector<std::string>& names);       // by mode, then by size
std::string titleOf(const std::string& level);

// The .desc of a level, for Battlefield 2 as it is sold: it does not show a level without one.
struct DescSize
{
    std::string mode;
    int         size;
    bool        bots;
    std::string kind, locId, text;          // "headon"; the name of the goal's text; the text where there is no name
};
struct Desc
{
    int         gameSpyId;                  // -1: none
    std::string name, briefing, briefingLocId, music;   // UTF-8
    bool        night;
    std::vector<DescSize> sizes;            // those of a mode next to each other
};
std::string descFileOf(const Desc& desc);   // UTF-8

std::string lower(std::string text);        // of ASCII letters
std::string utf8Of(const std::string& text);    // of UTF-8 or Windows-1252

} // namespace mapinfo
} // namespace hfe
} // namespace dice

#endif // GAME_MAPDESCRIPTION_H
