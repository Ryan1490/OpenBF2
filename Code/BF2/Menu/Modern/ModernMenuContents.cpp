// [CHOSEN, not recovered] docs/pages.md. What the pages list and count with: contents.con as it comes with them, beside the program, and over it what
// the mod says in Menu/Pages/*.con. The tool that draws the pages without the game has its own: Code/Tests/ModernMenu/page_picture.cpp
#include "../../Game/Functions/ModLog.h"
#include "../../Game/MapPlan.h"
#include "../../Game/Pages/PageContents.h"
#include "../../Game/Pages/PagesEngine.h"

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>

#include <cstdio>
#include <string>
#include <vector>

namespace dice {
namespace hfe {
namespace pages {

namespace {

std::string shippedContents()
{
    char program[MAX_PATH] = "";
    GetModuleFileNameA(0, program, MAX_PATH);
    std::string path(program), text;
    path.erase(path.find_last_of("\\/") == std::string::npos ? 0 : path.find_last_of("\\/"));
    std::FILE* const file = std::fopen((path + "/ModernMenu/contents.con").c_str(), "rb");
    if (!file)
    {
        modlog::wrong("Pages: contents.con is not beside the pages: they have nothing to list");
        return text;
    }
    char piece[16384];
    for (std::size_t got; (got = std::fread(piece, 1, sizeof(piece), file)) != 0;)
        text.append(piece, got);
    std::fclose(file);
    return text;
}

} // anonymous namespace

const Contents& contents()
{
    static Contents s_contents;
    static bool s_made = false;
    static unsigned s_of = 0;
    const unsigned now = said();
    if (s_made && now == s_of)
        return s_contents;
    s_made = true;
    s_of = now;
    std::vector<std::string> complaints;
    s_contents.take(shippedContents(), book().lines(), complaints);
    mapinfo::callThem(s_contents.list("vehicles.named"), s_contents.list("level.armyScripts"), s_contents.list("level.rangeScripts"));
    for (const std::string& one : complaints)
        modlog::wrong("Pages: %s", one.c_str());
    return s_contents;
}

} // namespace pages
} // namespace hfe
} // namespace dice
