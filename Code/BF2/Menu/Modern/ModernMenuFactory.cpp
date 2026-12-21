// [CHOSEN, not recovered] docs/graphics-settings.md. Hands RmlUi's side of the pages to ModernMenuBridge.cpp. Compiled
// into the client alone: the editor links the same engine objects without the library, and has no pages then.
#if defined(BF2_MODERN_MENU_UI)

#include "ModernMenuUi.h"

namespace dice {
namespace hfe {
namespace modern {

extern modernmenu::UiFactory uiFactory;             // ModernMenuBridge.cpp

namespace {
const bool s_given = (uiFactory = &modernmenu::createUi) != 0;
}

} // namespace modern
} // namespace hfe
} // namespace dice

#endif
