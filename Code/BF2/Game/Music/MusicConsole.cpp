// [CHOSEN, not recovered] Console commands openbf2.music.* (docs/music.md). Not a recovered Battlefield 2 1.50 command.
#include "../../Core/BuildConfig.h"
#include "../../Core/ConsoleObjectMacro.h"

#if !DEDICATED

#include "MusicEngine.h"

namespace dice {
namespace hfe {
namespace music {

namespace { const char* const kTag = "openbf2.music.console"; }

BF2_CONSOLE_OBJECT("openbf2", 1, 0)

// openbf2.music.state: what of the music of the mod is played now, and how much of its file has been understood.
BF2_CONSOLE_PROPERTY_READONLY(music.state, std::string, true, state(), kTag)

// Handed to the console registry by ModuleBF2::init (Core/ModuleRegistry.cpp).
ConsoleObjectList& consoleObjects() { return consoleBindingList(kTag); }

} // namespace music
} // namespace hfe
} // namespace dice

#endif // !DEDICATED
