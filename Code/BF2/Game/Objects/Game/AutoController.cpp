// [CHOSEN, not recovered] AIX build: BF2142's autoController templates. BF2 1.50 has neither the
// autoControllerTemplate console object nor ObjectTemplate.setAutoControllerTemplateName; the
// names and meanings follow BF2142's AI/AutoControllers.ai. BF2142 keeps the templates in its
// AIDLL (lookup 0x10033A80); this fork keeps them in the engine, where the console bindings of
// the game templates already live, and the AI image reads them through
// IAIGameEffector::getAutoControllerTemplate. The behaviour itself is BF2142's bot, see
// AI/AIDLL/AI/Main/AutoControllersManager.cpp.

#include "AutoController.h"

#include "../../../Core/GameLogs.h"
#include "../../../Core/System.h"
#include "../../../Core/ConsoleObjectMacro.h"

#include <cctype>
#include <cstdarg>
#include <cstdio>
#include <map>
#include <sstream>
#include <string>
#include "../../../IO/Input/Input.h"   // io::PlayerInputMap and its stream reader (sirenInput)

namespace dice {
namespace hfe {
namespace world {

namespace {

std::string lowered(const std::string& text)
{
    std::string out(text);
    for (std::string::size_type i = 0; i < out.size(); ++i)
        out[i] = static_cast<char>(std::tolower(static_cast<unsigned char>(out[i])));
    return out;
}

std::map<std::string, AutoControllerTemplate>& registry()
{
    static std::map<std::string, AutoControllerTemplate> templates;
    return templates;
}

AutoControllerTemplate* g_activeAutoController = 0;

} // namespace

// AIX diagnostics: AutoController.log beside the process working directory.
void autoControllerLog(const char* format, ...)
{
    static std::FILE* file = 0;
    static bool opened = false;
    if (!opened)
    {
        opened = true;
        file = writesGameLogs() ? std::fopen("AutoController.log", "w") : 0;
    }
    if (!file)
        return;
    std::fprintf(file, "[%9.2f] ", WorldPref::getWorldTime());
    va_list args;
    va_start(args, format);
    std::vfprintf(file, format, args);
    va_end(args);
    std::fputc('\n', file);
    std::fflush(file);
}


namespace {

// Console bindings.
void consoleCreate(std::string name)
{
    AutoControllerTemplate& entry = registry()[lowered(name)];
    entry = AutoControllerTemplate();
    entry.name = name;
    g_activeAutoController = &entry;
    autoControllerLog("template created: %s", name.c_str());
}

void consoleActive(std::string name)
{
    std::map<std::string, AutoControllerTemplate>::iterator it = registry().find(lowered(name));
    g_activeAutoController = it == registry().end() ? 0 : &it->second;
}

#define AIX_AC_SETTER(field, T) \
    void consoleSet_##field(T value) { if (g_activeAutoController) g_activeAutoController->field = value; }
AIX_AC_SETTER(operatesAlone, bool)
AIX_AC_SETTER(scanningSpeed, float)
AIX_AC_SETTER(fov, float)
AIX_AC_SETTER(accuracy, float)
AIX_AC_SETTER(viewDistance, float)
AIX_AC_SETTER(reactionTime, float)
AIX_AC_SETTER(targetLostTimeout, float)
AIX_AC_SETTER(maxTrackingInput, float)
AIX_AC_SETTER(scanningInputScale, float)
AIX_AC_SETTER(checkLineOfFire, bool)
AIX_AC_SETTER(allowTakeOver, bool)
AIX_AC_SETTER(simpleFirePlan, bool)
AIX_AC_SETTER(useSiren, bool)
AIX_AC_SETTER(sendFireWarning, bool)
AIX_AC_SETTER(reportEnemiesToTeam, bool)
AIX_AC_SETTER(neverAttackDeployer, bool)
AIX_AC_SETTER(onlyAttackNetworkBattlefieldObjects, bool)
AIX_AC_SETTER(reloadOnTeamChange, bool)
AIX_AC_SETTER(discoverCloakedEnemiesDistance, float)
AIX_AC_SETTER(flipOutAtHealth, float)
AIX_AC_SETTER(scanningSpeedWhenFlippingOut, float)
AIX_AC_SETTER(targetInterestScale, float)   // AIX addition, not in BF2142
AIX_AC_SETTER(sirenTemplate, std::string)   // AIX addition, not in BF2142
AIX_AC_SETTER(targetProjectiles, bool)        // AIX additions, not in BF2142: projectile defence
AIX_AC_SETTER(projectileThreatRadius, float)
AIX_AC_SETTER(projectileEngageRadius, float)
AIX_AC_SETTER(projectileMinTime, float)
AIX_AC_SETTER(protectAlliesRadius, float)
#undef AIX_AC_SETTER
// AIX addition, not in BF2142: an input name (PIFlareFire, PIAction...) or its number.
void consoleSet_sirenInput(std::string name)
{
    if (!g_activeAutoController)
        return;
    std::istringstream stream(name);
    io::PlayerInputMap input = io::PINone;
    stream >> input;
    if (input == io::PINone)
    {
        autoControllerLog("sirenInput: unknown input %s, kept %d", name.c_str(),
                          g_activeAutoController->sirenInput);
        return;
    }
    g_activeAutoController->sirenInput = static_cast<int>(input);
}

// The list GameLogicObjTemplBFModule::init hands to the console (objTemplGameConsoleObjects):
// a tag of our own would never be registered.
const char* const kAutoControllerConsoleTag = "world.objTemplGame";

} // namespace

const AutoControllerTemplate* findAutoControllerTemplate(const std::string& name)
{
    std::map<std::string, AutoControllerTemplate>::const_iterator it = registry().find(lowered(name));
    return it == registry().end() ? 0 : &it->second;
}

} // namespace world

// autoControllerTemplate.create <name>, .active <name>, then one setter per property.
BF2_CONSOLE_OBJECT("autoControllerTemplate", 2, 0)
BF2_CONSOLE_METHOD_1_STATIC_ACTIVE(create, world::consoleCreate, true, std::string, world::kAutoControllerConsoleTag)
BF2_CONSOLE_METHOD_1_STATIC_ACTIVE(active, world::consoleActive, true, std::string, world::kAutoControllerConsoleTag)
#define AIX_AC_BIND(field, T) \
    BF2_CONSOLE_METHOD_1_STATIC_ACTIVE(field, world::consoleSet_##field, world::g_activeAutoController != 0, T, \
        world::kAutoControllerConsoleTag)
AIX_AC_BIND(operatesAlone, bool)
AIX_AC_BIND(scanningSpeed, float)
AIX_AC_BIND(fov, float)
AIX_AC_BIND(accuracy, float)
AIX_AC_BIND(viewDistance, float)
AIX_AC_BIND(reactionTime, float)
AIX_AC_BIND(targetLostTimeout, float)
AIX_AC_BIND(maxTrackingInput, float)
AIX_AC_BIND(scanningInputScale, float)
AIX_AC_BIND(checkLineOfFire, bool)
AIX_AC_BIND(allowTakeOver, bool)
AIX_AC_BIND(simpleFirePlan, bool)
AIX_AC_BIND(useSiren, bool)
AIX_AC_BIND(sendFireWarning, bool)
AIX_AC_BIND(reportEnemiesToTeam, bool)
AIX_AC_BIND(neverAttackDeployer, bool)
AIX_AC_BIND(onlyAttackNetworkBattlefieldObjects, bool)
AIX_AC_BIND(reloadOnTeamChange, bool)
AIX_AC_BIND(discoverCloakedEnemiesDistance, float)
AIX_AC_BIND(flipOutAtHealth, float)
AIX_AC_BIND(scanningSpeedWhenFlippingOut, float)
AIX_AC_BIND(targetInterestScale, float)   // AIX addition, not in BF2142
AIX_AC_BIND(sirenInput, std::string)       // AIX addition, not in BF2142
AIX_AC_BIND(sirenTemplate, std::string)    // AIX addition, not in BF2142
AIX_AC_BIND(targetProjectiles, bool)         // AIX additions, not in BF2142: projectile defence
AIX_AC_BIND(projectileThreatRadius, float)
AIX_AC_BIND(projectileEngageRadius, float)
AIX_AC_BIND(projectileMinTime, float)
AIX_AC_BIND(protectAlliesRadius, float)
#undef AIX_AC_BIND

} // namespace hfe
} // namespace dice
