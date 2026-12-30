// [CHOSEN, not recovered] docs/mod-functions.md. See ModLog.h.
#include "ModLog.h"

#include "../../Core/ConsoleObjects.h"
#include "../../Core/GameLogs.h"
#include "../../Core/NearWord.h"
#include "../../Core/SettingsRepostitory.h"
#include "../../IO/Console/Console.h"
#include "../GraphicsSettings.h"
#include "../Main/Game.h"

#include <algorithm>
#include <cstdarg>
#include <cstdio>
#include <cstring>
#include <ctime>
#include <mutex>
#include <set>
#include <sstream>
#include <vector>

#if defined(_WIN32)
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <shlobj.h>
#endif

namespace dice {
namespace hfe {
namespace modlog {

namespace {

const std::size_t kMost = 2000;             // different lines; a mod that has more to put right begins with these

std::mutex s_lock;
std::FILE* s_file = 0;
bool       s_tried = false, s_silent = false;
std::set<std::string> s_told;

std::FILE* file()
{
    if (s_tried)
        return s_file;
    s_tried = true;
    if (!writesGameLogs())
        return 0;
    const std::string name = isDedicated() ? "OpenBF2_server.log" : "OpenBF2.log";
    s_file = std::fopen(name.c_str(), "w");
#if defined(_WIN32)
    wchar_t documents[MAX_PATH] = L"";
    if (!s_file && SUCCEEDED(SHGetFolderPathW(0, CSIDL_PERSONAL, 0, 0, documents)))
        s_file = _wfopen((std::wstring(documents) + L"\\Battlefield 2\\" + std::wstring(name.begin(), name.end())).c_str(), L"w");
#endif
    if (!s_file)
        return 0;
    char when[32] = "";
    const std::time_t now = std::time(0);
    std::strftime(when, sizeof(when), "%Y-%m-%d %H:%M", std::localtime(&now));
    std::fprintf(s_file, "OpenBF2, %s. What the mod has said to it; after \"!\" stands what could not be used and has changed nothing.\n", when);
    return s_file;
}

void write(const std::string& line)
{
    if (std::FILE* const into = file())
    {
        std::fprintf(into, "%s\n", line.c_str());
        std::fflush(into);
    }
}

// What the console has under this name, or nearly: "openbf2.combat.damageNumbers" for "openbf2.combat.damageNumber". Empty: nothing like it. `any`: it has
// something of this object; there are no aiSettings in a game that has no bots of its own.
std::string nearest(const std::string& word, bool& any)
{
    any = false;
    const std::string::size_type dot = word.find('.');
    if (!mainConsoleObjects || dot == std::string::npos)
        return std::string();
    const std::string object = word.substr(0, dot), wanted = word.substr(dot + 1);
    std::vector<std::string> names;
    for (ConsoleObject* const one : mainConsoleObjects->getConsoleObjects())
        if (one && lowerWord(one->getObjectName()) == object)
            names.push_back(std::string(one->getObjectName()) + "." + one->getFunctionName());
    any = !names.empty();
    return nearWord(word, names, (std::max)(1, static_cast<int>(wanted.size()) / 5));      // one letter in five, more is another word
}

// "openbf2.con(12)": without the folder of the mod in front of it, which the server of a match writes and the game itself does not.
std::string place()
{
    const std::string there = io::mainConsole->getWorkingFileAndLine(), folder = lowerWord(settings->stringGet("GSModDirectory", "mods/bf2")) + "/";
    return lowerWord(there.substr(0, folder.size())) == folder ? there.substr(folder.size()) : there;
}

// aiSettings is an object of the original game, with these lines of ours in it. What a mod says to the others is as it has always been.
bool ofOurBots(const std::string& word)
{
    static const char* const kLines[] = { "botdifficulty", "botsystem", "command", "commandersystem", "flightsystem", "navigationsystem", "preparenavmeshes", "reloadbrain", "setbrain",
                                          "sethelicruiseheight", "setheliretreathealth", "setnavmesh", "setvehiclespawnweight", "shownavmesh", "spawnwaves", "squadsystem", "vehiclesystem" };
    for (const char* const line : kLines)
        if (word == std::string("aisettings.") + line)
            return true;
    return false;
}

// Of the console: every line of a script, after it has been carried out.
void heard(const std::string& line, bool refused, const std::string& why)
{
    static const char* const kOurs[] = { "openbf2.", "pagebuilder.", "objecttemplate.asset.", "objecttemplate.fx.", "objecttemplate.armor.regen", "objecttemplate.radar", "objecttemplate.ability.radar", "objecttemplate.camerashake.", "objecttemplate.vehicleshake.", "objecttemplate.explosionstun.", "objecttemplate.downstate.", "objecttemplate.hitreaction.",
                                         "objecttemplate.suppression.", "objecttemplate.suppressionmeter.", "objecttemplate.cameraresponse.", "aisettings.",
                                         "gamelogic.setdropvehicle", "gamelogic.adddropvehicle", "gamelogic.regen", "hudbuilder." };
    std::string::size_type begin = line.find_first_not_of(" \t"), end = line.find_first_of(" \t\r", begin == std::string::npos ? 0 : begin);
    if (s_silent || begin == std::string::npos || line.find('.', begin) == std::string::npos || !std::strchr("oOpPaAgGhH", line[begin]))
        return;
    const std::string word = lowerWord(line.substr(begin, end == std::string::npos ? std::string::npos : end - begin));
    bool ours = false;
    for (const char* const one : kOurs)
        ours = ours || word.compare(0, std::strlen(one), one) == 0;
    if (!ours)
        return;
    if (!refused)
    {
        // The systems of the bots know two words. Theirs is a program of its own, with logs of its own.
        if (word.compare(0, 11, "aisettings.") != 0 || word.size() < 17 || word.compare(word.size() - 6, 6, "system") != 0 || end == std::string::npos)
            return;
        std::istringstream words(line.substr(end));
        std::string value;
        words >> value;
        const std::string low = lowerWord(value);
        if (!low.empty() && low != "legacy" && low != "advanced" && low != "0" && low != "1")
            wrong("Scripts: %s: %s: Legacy or Advanced, not %s", place().c_str(), line.substr(begin, end - begin).c_str(), value.c_str());
        return;
    }
    if (isDedicated())                              // an option of the players: a server does not have it
    {
        bool ofPlayers = word.compare(0, 16, "openbf2.options.") == 0 || word == "openbf2.feel.workshop" || word.compare(0, 16, "openbf2.feel.try") == 0;
        for (int i = 0; !ofPlayers && i < graphics::settingCount(); ++i)
            ofPlayers = lowerWord(graphics::setting(i).target) == word;
        if (ofPlayers)
            return;
    }
#if !DEDICATED
    if (word == "openbf2.addmoddll")                // for a server alone
        return;
#endif
    const bool unknown = why.compare(0, 7, "Unknown") == 0;
    bool any = true;
    const std::string meant = unknown ? nearest(word, any) : std::string();
    if (!any || (unknown && lowerWord(meant) == word && word.compare(0, 15, "objecttemplate.") != 0))
        return;                                     // it is there and only not now: a line for a server, at one of its players
    if (word.compare(0, 11, "aisettings.") == 0 && !ofOurBots(unknown ? lowerWord(meant) : word))
        return;
    const std::string told = !unknown ? why : !meant.empty() && lowerWord(meant) == word
                           ? std::string("the template that is active here is of another kind, or is not there yet")
                           : meant.empty() ? std::string("there is no such line") : "there is no such line; did you mean " + meant + "?";
    wrong("Scripts: %s: %s: %s", place().c_str(),
          line.substr(begin, end == std::string::npos ? std::string::npos : end - begin).c_str(), told.c_str());
}

} // anonymous namespace

void wrong(const char* format, ...)
{
    char text[1024];
    va_list with;
    va_start(with, format);
    std::vsnprintf(text, sizeof(text), format, with);
    va_end(with);
    std::string line(text);
    while (!line.empty() && line.back() == '\n')
        line.erase(line.size() - 1);
    std::fprintf(stderr, "%s\n", line.c_str());
    std::fflush(stderr);
    std::lock_guard<std::mutex> alone(s_lock);
    if (s_told.size() < kMost && s_told.insert(line).second)
        write("! " + line);
}

std::string where() { return io::mainConsole ? place() : std::string(); }

void chapter(const std::string& title)
{
    std::lock_guard<std::mutex> alone(s_lock);
    write("\n== " + title);
}

void note(const std::string& lines)
{
    std::lock_guard<std::mutex> alone(s_lock);
    std::istringstream all(lines);
    for (std::string line; std::getline(all, line);)
        write(line);
}

void listen() { io::scriptLineHeard = &heard; }

void silent(bool now) { s_silent = now; }

} // namespace modlog
} // namespace hfe
} // namespace dice
