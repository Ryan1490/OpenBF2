#ifndef BF2_GAME_OBJECTS_GAME_AUTOCONTROLLER_H
#define BF2_GAME_OBJECTS_GAME_AUTOCONTROLLER_H

// [CHOSEN, not recovered] AIX build: BF2142's autoController templates (engine side). See
// AutoController.cpp and AI/AIInterface/AutoControllerTemplate.h.

#include <string>

#include "../../../AI/AIInterface/AutoControllerTemplate.h"

namespace dice {
namespace hfe {
namespace world {

// Case-insensitive lookup; null when no template has that name.
const AutoControllerTemplate* findAutoControllerTemplate(const std::string& name);

// AIX diagnostics, written to AutoController.log.
void autoControllerLog(const char* format, ...);

} // namespace world
} // namespace hfe
} // namespace dice

#endif
