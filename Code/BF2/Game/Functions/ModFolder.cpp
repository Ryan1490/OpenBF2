// [CHOSEN, not recovered] See ModFolder.h.
#include "ModFolder.h"

#include "../Main/Game.h"
#include "../../Core/SettingsRepostitory.h"
#include "../../IO/Console/Console.h"
#include "../../IO/File/FileManager.h"

#include <cstdio>
#include <fstream>
#include <sstream>

namespace dice {
namespace hfe {
namespace modfolder {

namespace {

const char kFolder[] = "OpenBF2/";
const char* const kNames[kScripts] = { "OpenBF2/openbf2.con", "OpenBF2/GameLogic.con", "OpenBF2/Bots.ai", "OpenBF2/Sound.con" };

std::string ofMod() { return (settings ? settings->stringGet("GSModDirectory", "mods/bf2") : std::string("mods/bf2")) + "/"; }

// In the folder of this mod: what bf2 has is not for another one, which falls back on the files of bf2 otherwise.
bool isThere(const std::string& path)
{
    std::FILE* const file = std::fopen(path.c_str(), "rb");
    if (file)
        std::fclose(file);
    return file != 0;
}

} // anonymous namespace

const char* nameOf(Script script) { return kNames[script]; }

std::string pathOf(Script script)
{
    const std::string path = ofMod() + kNames[script];
    return isThere(path) ? path : std::string();
}

std::string olderFunctions()
{
    const std::string path = ofMod() + "openbf2.con";
    return isThere(path) ? path : std::string();
}

void run(Script script)
{
    if (!io::mainConsole)
        return;
    const bool relative = io::mainConsole->getUseRelativePaths();
    io::mainConsole->setUseRelativePaths(false);
    for (const std::string& path : { pathOf(script), script == Functions ? olderFunctions() : std::string() })
        if (!path.empty())
        {
            std::string out;
            io::mainConsole->runFullAccess(path, "", "", "", "", "", "", "", "", out);
        }
    io::mainConsole->setUseRelativePaths(relative);
}

std::string textOf(Script script)
{
    std::ifstream      file((ofMod() + kNames[script]).c_str(), std::ios::binary);
    std::ostringstream text;
    text << file.rdbuf();
    return text.str();
}

void mountArchives()
{
    io::FileManager* const files = static_cast<io::FileManager*>(io::fileManager);
    static const char* const kWhere[] = { "Objects", "Menu", "Common", "Fonts" };
    for (const char* const where : kWhere)
        for (const char* const side : { "_server.zip", "_client.zip" })
        {
            const std::string path = ofMod() + kFolder + where + side;
            if ((side[1] == 'c' && isDedicated()) || !isThere(path))
                continue;
            if (!files->mountArchiveFile(path, where, false))
                std::fprintf(stderr, "OpenBF2: %s is not an archive\n", path.c_str());
        }
}

} // namespace modfolder
} // namespace hfe
} // namespace dice
