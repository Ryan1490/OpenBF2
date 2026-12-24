// [CHOSEN, not recovered] Client console properties openbf2.maps.* (Game/MapPictures.h). Not recovered Battlefield 2 1.50
// commands. Client images only; the dedicated server does not register them. docs/maps.md

#include "../../Core/ConsoleObjectMacro.h"

#if !DEDICATED

#include "../MapPictures.h"

namespace dice {
namespace hfe {

namespace {
const char* const kMapsConsoleTag = "openbf2.maps.console";
bool s_pictures = true, s_automatic = false, s_minimap = false;
std::string s_cards;
}

namespace mappictures {
bool wanted() { return s_pictures; }
void want(bool on) { s_pictures = on; }
bool automatic() { return s_automatic; }
void setAutomatic(bool on) { s_automatic = on; }
bool minimapAutomatic() { return s_minimap; }
void setMinimapAutomatic(bool on) { s_minimap = on; }
std::string cardsFolder() { return s_cards; }
void askForCards(const std::string& folder) { s_cards = folder == "0" ? std::string() : folder; }
}

// Access 1, so the typed in-game console can use them.
BF2_CONSOLE_OBJECT("openbf2", 1, 0)

// openbf2.maps.loadingPictures 0/1: the pictures of a map on the loading page (1, the default), or a drawn ground.
BF2_CONSOLE_PROPERTY_FN_NAMED("maps.loadingPictures", bool, true, mappictures::wanted(), mappictures::want, kMapsConsoleTag)

// openbf2.maps.autoPictures 0/1: a level without pictures gets four, taken by the game when a match on this computer begins
// (1), into Levels/<level>/Info. Never one that somebody else made. 0, the default: no file is written.
BF2_CONSOLE_PROPERTY_FN_NAMED("maps.autoPictures", bool, true, mappictures::automatic(), mappictures::setAutomatic, kMapsConsoleTag)

// openbf2.maps.autoMinimap 0/1: the same for its minimap, seen from straight above: Levels/<level>/Info/ingameMap.dds.
BF2_CONSOLE_PROPERTY_FN_NAMED("maps.autoMinimap", bool, true, mappictures::minimapAutomatic(), mappictures::setMinimapAutomatic, kMapsConsoleTag)

// openbf2.maps.exportCards 1, or a folder: the map card of every mode and size of every level as a picture, one after the other,
// as soon as the main menu is there. 1 is Documents/Battlefield 2/Infomaps/<mod>. It answers with the folder until it is done.
BF2_CONSOLE_PROPERTY_FN_NAMED("maps.exportCards", std::string, true, mappictures::cardsFolder(), mappictures::askForCards, kMapsConsoleTag)

// Handed to the console registry by ModuleBF2::init (Core/ModuleRegistry.cpp).
ConsoleObjectList& openBf2MapsConsoleObjects()
{
    return consoleBindingList(kMapsConsoleTag);
}

} // namespace hfe
} // namespace dice

#endif // !DEDICATED
