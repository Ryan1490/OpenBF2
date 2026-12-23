// [CHOSEN, not recovered] See HitSound.h.
#include "../../Core/BuildConfig.h"

#if !DEDICATED

#include "HitSound.h"
#include "CombatLog.h"

#include "../GraphicsSettingsEngine.h"
#include "../../Sound/BfSound.h"

#include <cstdio>
#include <cstdlib>
#include <set>
#include <string>

namespace dice {
namespace hfe {
namespace combat {
namespace hitsound {

namespace {

int s_flags = -1;                               // one sound for each picture, of the hit that says most
std::set<std::string>& ofHud()
{
    static std::set<std::string> s_names;
    return s_names;
}
bool has(const char* name) { return g_bfSound && g_bfSound->getSoundId(name) != -1 && !ofHud().count(name); }

} // anonymous namespace

void play(int flags)
{
    if (s_flags < 0 || worth(flags) > worth(s_flags))
        s_flags = flags;
}

void hudCommand(const std::string& command)
{
    const std::string name = soundOf(command);
    if (!name.empty())
        ofHud().insert(name);
}

void step()
{
    if (s_flags < 0)
        return;
    const int flags = s_flags;
    s_flags = -1;
    const std::string wanted = graphics::value(graphics::settingNamed("hit.sound"));
    if (wanted == "never" || (wanted == "head" && !(flags & (Head | Kills))))
        return;
    const std::string name = soundFor(flags, has);
    static const bool s_tells = std::getenv("OPENBF2_MENU_TRACE") != 0;
    if (s_tells)
        std::fprintf(stderr, "Combat: sound of the hit: %s\n", name.empty() ? "none of ours" : name.c_str());
    if (!name.empty())
        g_bfSound->playSound(name);
}

} // namespace hitsound
} // namespace combat
} // namespace hfe
} // namespace dice

#endif // !DEDICATED
