// [CHOSEN, not recovered] docs/retail-fixes.md, "A flag without a text is called by its key". The word for a flag, for the pages and for the HUD. No engine.
#ifndef GAME_FLAGWORDS_H
#define GAME_FLAGWORDS_H

#include <functional>
#include <string>

namespace dice {
namespace hfe {
namespace mapinfo {

// Whether it is the key of a flag, "CPNAME_DP_SP32_crane", or could be.
bool isFlagKey(const std::string& key);
// text: the text for a key, or the second word where there is none.
std::string flagName(const std::string& flag, const std::function<std::string(const std::string& key, const std::string& otherwise)>& text);

} // namespace mapinfo
} // namespace hfe
} // namespace dice

#endif // GAME_FLAGWORDS_H
